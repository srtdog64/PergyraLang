#include "type_checker_ownership_call_shared.h"

bool
semantic_call_is_direct_sync_self_ref_reborrow(SemanticContext *ctx,
                                                ASTNode *callee_decl,
                                                ASTNode *arg_expr,
                                                size_t arg_index,
                                                ParamMode pmode)
{
    FuncParam *target_param;
    const char *borrowed_name;

    if (pmode != PARAM_MODE_REF
        || ctx == NULL
        || callee_decl == NULL
        || callee_decl != ctx->current_function_decl
        || callee_decl->type != AST_FUNC_DECL
        || callee_decl->is_async_decl
        || arg_index >= ast_func_param_count(callee_decl)) {
        return false;
    }

    target_param = ast_func_param(callee_decl, arg_index);
    borrowed_name = semantic_borrowed_boundary_root_name(arg_expr, ctx);
    if (borrowed_name == NULL)
        borrowed_name = semantic_addressable_boundary_root_name(arg_expr);

    return target_param != NULL
        && target_param->name != NULL
        && borrowed_name != NULL
        && strcmp(target_param->name, borrowed_name) == 0;
}

static bool
semantic_call_arg_is_named_move_source(ASTNode *arg_expr,
                                       SemanticContext *ctx)
{
    return arg_expr != NULL
        && (arg_expr->type == AST_IDENTIFIER
            || semantic_borrowed_boundary_root_name(arg_expr, ctx) != NULL);
}

bool
semantic_check_movable_call_argument(ASTNode *arg_expr, ASTNode *call_expr,
                                     SemanticContext *ctx,
                                     ASTNode *callee_decl, ParamMode pmode,
                                     const char *display_name,
                                     size_t arg_index,
                                     size_t formal_index,
                                     Type *param_type,
                                     Type *arg_type)
{
    const char *borrowed_name;

    if (!semantic_call_arg_is_named_move_source(arg_expr, ctx)) {
        semantic_error_with_hints(ctx, PGY_CODE_SEM_TYPE_MISMATCH,
            PGY_CAUSE_MOVE_SOURCE_NOT_NAMED,
            PGY_FIX_BIND_TO_NAMED_VARIABLE_BEFORE_MOVE,
            arg_expr,
            "%s arguments must be moved from a named variable; bind the value first, then pass that variable",
            resource_handle_display_name(param_type));
        return true;
    }

    if (pmode == PARAM_MODE_REF
        && callee_decl != NULL
        && ast_func_body(callee_decl) != NULL
        && !semantic_call_is_direct_sync_self_ref_reborrow(
            ctx, callee_decl, arg_expr, formal_index, pmode)) {
        unsigned callee_mask;
        borrowed_name = semantic_borrowed_boundary_root_name(arg_expr, ctx);
        if (semantic_param_publication_pending(ctx)) {
            if (borrowed_name != NULL && !semantic_param_publication_record_call(ctx, call_expr, arg_expr, callee_decl, arg_index,
                    arg_type, borrowed_name, display_name, "slot handle (movable)"))
                semantic_error(ctx, arg_expr, "Pending ref call identity/allocation failed");
            return true;
        }
        callee_mask = semantic_callable_param_escape_summary(
            callee_decl, formal_index, ctx);
        if (borrowed_name != NULL
            && semantic_param_summary_has_any_escape(callee_mask)) {
            semantic_validate_borrowed_escape(
                arg_expr,
                arg_expr,
                ctx,
                arg_type,
                borrowed_name,
                OWNERSHIP_CONSUMER_HELPER_CALL,
                NULL,
                display_name != NULL ? display_name : "<callee>",
                NULL,
                true,
                NULL,
                "slot handle (movable)");
            return true;
        }
    }
    if (pmode != PARAM_MODE_REF) {
        borrowed_name = semantic_borrowed_boundary_root_name(arg_expr, ctx);
        if (borrowed_name != NULL) {
            semantic_validate_borrowed_escape(
                arg_expr,
                arg_expr,
                ctx,
                arg_type,
                borrowed_name,
                OWNERSHIP_CONSUMER_HELPER_CALL,
                NULL,
                display_name != NULL ? display_name : "<callee>",
                NULL,
                false,
                pmode == PARAM_MODE_OWN ? "own" : "default",
                "slot handle (movable)");
            return true;
        }
    }
    if (pmode != PARAM_MODE_REF)
        consume_qubit_value(arg_expr, ctx, "moved");
    return true;
}

bool
semantic_check_subject_call_argument(ASTNode *arg_expr, ASTNode *call_expr,
                                     SemanticContext *ctx,
                                     ASTNode *callee_decl, ParamMode pmode,
                                     const char *display_name,
                                     size_t arg_index,
                                     size_t formal_index,
                                     Type *arg_type)
{
    if (!semantic_validate_borrowed_boundary_call_argument(
            arg_expr, call_expr,
            ctx,
            callee_decl,
            display_name,
            arg_index,
            formal_index,
            pmode,
            arg_type,
            "subject",
            true)) {
        return true;
    }
    if (pmode == PARAM_MODE_OWN) {
        consume_qubit_value(arg_expr, ctx, "moved");
        semantic_future_transfer_argument(arg_expr, ctx);
    }
    return true;
}

bool
semantic_check_value_boundary_call_argument(ASTNode *arg_expr, ASTNode *call_expr,
                                            SemanticContext *ctx,
                                            ASTNode *callee_decl, ParamMode pmode,
                                            const char *display_name,
                                            size_t arg_index,
                                            size_t formal_index,
                                            Type *arg_type)
{
    if (!semantic_validate_borrowed_boundary_call_argument(
            arg_expr, call_expr,
            ctx,
            callee_decl,
            display_name,
            arg_index,
            formal_index,
            pmode,
            arg_type,
            "value",
            true)) {
        return true;
    }
    if (pmode == PARAM_MODE_OWN) {
        consume_qubit_value(arg_expr, ctx, "moved");
        semantic_future_transfer_argument(arg_expr, ctx);
    }
    return true;
}

static bool
semantic_check_anchored_call_owner_state(ASTNode *arg_expr,
                                         SemanticContext *ctx,
                                         ParamMode pmode)
{
    const char *src;
    Symbol *src_sym;

    if (arg_expr == NULL || arg_expr->type != AST_IDENTIFIER)
        return true;

    src = ast_identifier_name(arg_expr);
    src_sym = scope_lookup(ctx->scope, src);
    if (pmode == PARAM_MODE_OWN) {
        if (src_sym != NULL && src_sym->kind == SYMBOL_SLOT) {
            if (src_sym->slot_info.state == SLOT_STATE_RELEASED) {
                semantic_error_with_hints(ctx, PGY_CODE_SEM_MOVE_FROM_RELEASED,
                    PGY_CAUSE_MOVE_FROM_RELEASED,
                    PGY_FIX_RECLAIM_OR_TRACE_EARLIER_MOVE,
                    arg_expr,
                    "Cannot move from released slot '%s'", src);
            } else {
                src_sym->slot_info.state = SLOT_STATE_RELEASED;
            }
        } else if (src_sym != NULL) {
            src_sym->is_consumed = true;
        }
        return true;
    }
    if (pmode == PARAM_MODE_REF
        && src_sym != NULL
        && src_sym->kind == SYMBOL_SLOT
        && src_sym->slot_info.state == SLOT_STATE_RELEASED) {
        semantic_error_with_hints(ctx, PGY_CODE_SEM_SLOT_RELEASED,
            PGY_CAUSE_SLOT_BORROW_RELEASED,
            PGY_FIX_RECLAIM_SOURCE_OR_TRACE_EARLIER_RELEASE,
            arg_expr,
            "Cannot borrow released slot '%s'.\n"
            "Reason:\n"
            "- slot '%s' was already released or invalidated earlier in this scope\n"
            "- a 'ref' borrow requires a live source handle\n"
            "Fix:\n"
            "- reacquire the slot before borrowing it\n"
            "- or remove the earlier release/invalidating transfer",
            src,
            src);
    }
    return true;
}

static bool
semantic_check_anchored_live_view_conflict(ASTNode *arg_expr,
                                           SemanticContext *ctx,
                                           const char *display_name)
{
    const char *src;
    Symbol *src_sym;
    const char *active_view_name = NULL;
    const char *active_view_kind = NULL;

    if (arg_expr == NULL || arg_expr->type != AST_IDENTIFIER)
        return true;

    src = ast_identifier_name(arg_expr);
    src_sym = scope_lookup(ctx->scope, src);
    if (src_sym == NULL || src_sym->kind != SYMBOL_SLOT)
        return true;
    if (!semantic_find_active_slot_view_for_source(ctx->scope,
            src_sym->name, &active_view_name, &active_view_kind, NULL)) {
        return true;
    }

    semantic_error_with_hints(ctx,
        PGY_CODE_SEM_PIN_PARALLEL_CONFLICT,
        PGY_CAUSE_PIN_PARALLEL_CONFLICT,
        PGY_FIX_SERIALIZE_PIN_ACCESS,
        arg_expr,
        "Cannot pass slot '%s' to '%s' while %s '%s' is live.\n"
        "Reason:\n"
        "- slot helper calls may read, write, release, or forward the owner handle\n"
        "- passing the owner while a view is live would bypass the view's aliasing contract\n"
        "Fix:\n"
        "- pass the active view to a view-typed helper\n"
        "- or end the pin/view scope before calling '%s'",
        src_sym->name,
        display_name != NULL ? display_name : "<callee>",
        active_view_kind != NULL ? active_view_kind : "view",
        active_view_name != NULL ? active_view_name : "<view>",
        display_name != NULL ? display_name : "<callee>");
    return false;
}

bool
semantic_check_anchored_call_argument(ASTNode *arg_expr, ASTNode *call_expr,
                                      SemanticContext *ctx,
                                      ASTNode *callee_decl, ParamMode pmode,
                                      const char *display_name,
                                      size_t arg_index,
                                      size_t formal_index,
                                      Type *arg_type)
{
    if (pmode == PARAM_MODE_DEFAULT) {
        semantic_error_with_hints(ctx, PGY_CODE_SEM_TYPE_MISMATCH,
            PGY_CAUSE_SLOT_PARAM_QUALIFIER_MISSING,
            PGY_FIX_ANNOTATE_SLOT_PARAM_QUALIFIER,
            arg_expr,
            "Slot-handle (anchored) arguments require 'own' or 'ref' in the callee signature.\n"
            "Reason:\n"
            "- slot-handle (anchored) boundaries must declare whether the call borrows or transfers ownership\n"
            "- implicit handle passing would hide that boundary contract\n"
            "Fix:\n"
            "- use 'own' in the callee signature to transfer the handle\n"
            "- or use 'ref' to borrow it");
        return true;
    }

    if (!semantic_check_anchored_live_view_conflict(
            arg_expr, ctx, display_name)) {
        return true;
    }
    if (!semantic_validate_borrowed_boundary_call_argument(
            arg_expr, call_expr,
            ctx,
            callee_decl,
            display_name,
            arg_index,
            formal_index,
            pmode,
            arg_type,
            "slot handle (anchored)",
            true)) {
        return true;
    }
    return semantic_check_anchored_call_owner_state(
        arg_expr, ctx, pmode);
}
