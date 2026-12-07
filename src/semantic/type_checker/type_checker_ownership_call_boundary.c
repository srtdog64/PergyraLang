#include "type_checker_ownership_call_shared.h"

bool
semantic_check_function_call_ownership_argument(ASTNode *arg_expr, ASTNode *call_expr,
                                                SemanticContext *ctx,
                                                ASTNode *typed_callee_decl,
                                                ParamMode typed_param_mode,
                                                const char *display_name,
                                                size_t arg_index,
                                                size_t formal_index,
                                                Type *param_type,
                                                Type *arg_type,
                                                OwnershipTypeClass param_ownership,
                                                OwnershipTypeClass arg_ownership,
                                                bool *handled_out)
{
    if (handled_out != NULL)
        *handled_out = false;

    if (type_equals(param_type, TYPE_STRING) && type_equals(arg_type, TYPE_STRING)) {
        if (typed_param_mode == PARAM_MODE_REF) {
            if (handled_out != NULL)
                *handled_out = true;
            if (typed_callee_decl == NULL) {
                const char *label = semantic_addressable_boundary_root_name(arg_expr);
                ASTNode *site = arg_expr != NULL && arg_expr->line != 0 ? arg_expr : call_expr;
                semantic_validate_borrowed_escape(
                    site, arg_expr, ctx, arg_type,
                    label != NULL ? label : "<temporary String>",
                    OWNERSHIP_CONSUMER_HELPER_CALL, NULL, display_name,
                    NULL, true, NULL, "value");
                return false;
            }
            return semantic_validate_borrowed_boundary_call_argument(
                arg_expr, call_expr, ctx, typed_callee_decl, display_name, arg_index, formal_index,
                typed_param_mode, arg_type, "value", true);
        }
    }

    if (param_ownership == OWNERSHIP_TYPE_MOVE_ONLY
        || arg_ownership == OWNERSHIP_TYPE_MOVE_ONLY) {
        if (handled_out != NULL)
            *handled_out = true;
        if (arg_ownership != OWNERSHIP_TYPE_MOVE_ONLY
            || param_ownership != OWNERSHIP_TYPE_MOVE_ONLY) {
            semantic_error_with_hints(ctx, PGY_CODE_SEM_TYPE_MISMATCH,
                PGY_CAUSE_TYPE_MOVABLE_HANDLE_REQUIRED,
                PGY_FIX_PROVIDE_MOVABLE_HANDLE,
                arg_expr,
                "Movable resource argument type mismatch: expected '%s', got '%s'",
                resource_handle_display_name(param_type),
                resource_handle_display_name(arg_type));
            return true;
        }
        return semantic_check_movable_call_argument(
            arg_expr, call_expr, ctx, typed_callee_decl, typed_param_mode,
            display_name, arg_index, formal_index, param_type, arg_type);
    }

    if (param_ownership == OWNERSHIP_TYPE_SUBJECT_IDENTITY) {
        if (handled_out != NULL)
            *handled_out = true;
        if (arg_ownership != OWNERSHIP_TYPE_SUBJECT_IDENTITY) {
            semantic_error_with_hints(ctx, PGY_CODE_SEM_TYPE_MISMATCH,
                PGY_CAUSE_TYPE_SUBJECT_ARG_MISMATCH,
                PGY_FIX_ALIGN_SUBJECT_ARG_TYPE,
                arg_expr,
                "Subject argument type mismatch: expected '%s', got '%s'.\n"
                "Reason:\n"
                "- subject boundary passing requires the caller value and callee contract to agree on the same subject type\n"
                "- ownership/borrow provenance cannot be preserved across mismatched subject types\n"
                "Fix:\n"
                "- pass a value of type '%s'\n"
                "- or change the callee contract to accept '%s'",
                type_name_or_unknown(param_type),
                type_name_or_unknown(arg_type),
                type_name_or_unknown(param_type),
                type_name_or_unknown(arg_type));
            return true;
        }
        return semantic_check_subject_call_argument(
            arg_expr, call_expr, ctx, typed_callee_decl, typed_param_mode,
            display_name, arg_index, formal_index, arg_type);
    }

    if (param_ownership == OWNERSHIP_TYPE_BORROW_TRACKED) {
        /* Value-mode formal forwarding retains the same opaque type. This
         * does not admit own/ref generic declarations: their parameter-mode
         * contract still requires a concrete boundary classification. */
        bool same_formal = arg_type != NULL && param_type != NULL
            && arg_type->kind == TYPE_KIND_GENERIC
            && param_type->kind == TYPE_KIND_GENERIC
            && type_equals(arg_type, param_type);
        if (handled_out != NULL)
            *handled_out = true;
        if ((!same_formal && !type_is_general_boundary_type(arg_type, ctx))
            || arg_ownership == OWNERSHIP_TYPE_SUBJECT_IDENTITY
            || arg_ownership == OWNERSHIP_TYPE_MOVE_ONLY
            || !type_is_assignable(arg_type, param_type)
            || !type_is_assignable(param_type, arg_type)) {
            semantic_error_with_hints(ctx, PGY_CODE_SEM_TYPE_MISMATCH,
                PGY_CAUSE_TYPE_BOUNDARY_ARG_MISMATCH,
                PGY_FIX_ALIGN_BOUNDARY_ARG_TYPE,
                arg_expr,
                "Boundary value argument type mismatch in '%s' calling '%s': expected '%s', got '%s'.\n"
                "Reason:\n"
                "- own/ref value boundaries require the caller value and callee contract to agree on the same boundary value type\n"
                "- provenance cannot be preserved across mismatched boundary value types\n"
                "Fix:\n"
                "- pass a value of type '%s'\n"
                "- or change the callee contract to accept '%s'",
                semantic_current_consumer_name(ctx),
                display_name != NULL ? display_name : "<callee>",
                type_name_or_unknown(param_type),
                type_name_or_unknown(arg_type),
                type_name_or_unknown(param_type),
                type_name_or_unknown(arg_type));
            return true;
        }
        return semantic_check_value_boundary_call_argument(
            arg_expr, call_expr, ctx, typed_callee_decl, typed_param_mode,
            display_name, arg_index, formal_index, arg_type);
    }

    if (param_ownership == OWNERSHIP_TYPE_ANCHORED_HANDLE
        || arg_ownership == OWNERSHIP_TYPE_ANCHORED_HANDLE) {
        if (handled_out != NULL)
            *handled_out = true;
        if (arg_ownership != OWNERSHIP_TYPE_ANCHORED_HANDLE
            || param_ownership != OWNERSHIP_TYPE_ANCHORED_HANDLE) {
            semantic_error_with_hints(ctx, PGY_CODE_SEM_TYPE_MISMATCH,
                PGY_CAUSE_TYPE_RESOURCE_HANDLE_ARG_MISMATCH,
                PGY_FIX_ALIGN_RESOURCE_HANDLE_ARG,
                arg_expr,
                "Resource handle argument type mismatch: expected '%s', got '%s'",
                resource_handle_display_name(param_type),
                resource_handle_display_name(arg_type));
            return true;
        }
        return semantic_check_anchored_call_argument(
            arg_expr, call_expr, ctx, typed_callee_decl, typed_param_mode,
            display_name, arg_index, formal_index, arg_type);
    }

    return true;
}

bool
semantic_validate_borrowed_boundary_call_argument(ASTNode *arg_expr, ASTNode *call_expr,
                                                  SemanticContext *ctx,
                                                  ASTNode *callee_decl,
                                                  const char *display_name,
                                                  size_t arg_index,
                                                  size_t formal_index,
                                                  ParamMode pmode,
                                                  Type *arg_type,
                                                  const char *local_fix_label,
                                                  bool track_borrow_provenance)
{
    const char *borrowed_name = NULL;
    OwnershipTypeClass ownership_class;
    const char *named_value_cap = "Value";
    const char *named_value_lower = "value";
    const char *bind_fix = "bind the value to a local variable first";

    if (arg_expr == NULL)
        return true;

    ownership_class = semantic_classify_ownership_type(arg_type, ctx);
    switch (ownership_class) {
    case OWNERSHIP_TYPE_MOVE_ONLY:
        named_value_cap = "Slot handle (movable)";
        named_value_lower = "slot handle (movable)";
        bind_fix = "bind the slot handle (movable) to a local variable first";
        break;
    case OWNERSHIP_TYPE_SUBJECT_IDENTITY:
        named_value_cap = "Subject";
        named_value_lower = "subject";
        bind_fix = "bind the subject to a local variable first";
        break;
    case OWNERSHIP_TYPE_ANCHORED_HANDLE:
        named_value_cap = "Slot handle (anchored)";
        named_value_lower = "slot handle (anchored)";
        bind_fix = "bind the slot handle (anchored) to a local variable first";
        break;
    case OWNERSHIP_TYPE_BORROW_TRACKED:
    case OWNERSHIP_TYPE_COPY_ONLY:
    default:
        break;
    }

    bool string_ref = pmode == PARAM_MODE_REF && type_equals(arg_type, TYPE_STRING);
    bool view_ref = pmode == PARAM_MODE_REF && type_is_read_view(arg_type);
    if (ownership_class == OWNERSHIP_TYPE_COPY_ONLY && !string_ref && !view_ref)
        return true;

    if (arg_expr->type != AST_IDENTIFIER && !string_ref && !view_ref) {
        const char *borrowed_root_name =
            semantic_borrowed_boundary_root_name(arg_expr, ctx);
        const char *addressable_root_name =
            semantic_addressable_boundary_root_name(arg_expr);
        if (pmode == PARAM_MODE_DEFAULT)
            return true;
        if (borrowed_root_name == NULL
            && !(pmode == PARAM_MODE_REF
                 && addressable_root_name != NULL)) {
            semantic_report_named_boundary_argument_required(
                arg_expr,
                arg_expr,
                ctx,
                named_value_cap,
                named_value_lower,
                bind_fix);
            return false;
        }
    }

    borrowed_name = semantic_borrowed_boundary_root_name(arg_expr, ctx);
    if (borrowed_name == NULL && pmode == PARAM_MODE_REF)
        borrowed_name = semantic_addressable_boundary_root_name(arg_expr);
    if (borrowed_name == NULL && string_ref)
        borrowed_name = "<temporary String>";
    if (borrowed_name == NULL && view_ref)
        borrowed_name = "<temporary read view>";
    if (pmode == PARAM_MODE_REF && track_borrow_provenance) {
        if (!semantic_call_is_direct_sync_self_ref_reborrow(
                ctx, callee_decl, arg_expr, formal_index, pmode)) {
            if (semantic_param_publication_pending(ctx)) {
                if (borrowed_name != NULL && !semantic_param_publication_record_call(ctx, call_expr, arg_expr, callee_decl, arg_index,
                        arg_type, borrowed_name, display_name, local_fix_label)) {
                    semantic_error(ctx, arg_expr, "Pending ref call identity/allocation failed");
                    return false;
                }
            } else {
            unsigned callee_mask =
                semantic_callable_param_escape_summary(
                    callee_decl, formal_index, ctx);
            if (view_ref)
                return !semantic_validate_ref_view_payload_escape(call_expr, arg_expr, ctx, callee_decl,
                    formal_index, borrowed_name, OWNERSHIP_CONSUMER_HELPER_CALL, display_name, local_fix_label);
            if ((string_ref
                    ? callee_decl == NULL || ast_func_body(callee_decl) == NULL
                        || ((semantic_param_summary_has_call_escape(callee_mask)
                                || semantic_param_summary_has_channel_escape(callee_mask))
                            && !semantic_param_publication_value_has_static_string_backing(ctx, arg_expr))
                    : semantic_param_summary_has_any_escape(callee_mask))
                && borrowed_name != NULL) {
                semantic_validate_borrowed_escape(
                    string_ref && arg_expr->line == 0 ? call_expr : arg_expr,
                    arg_expr, ctx, arg_type, borrowed_name,
                    OWNERSHIP_CONSUMER_HELPER_CALL, NULL,
                    display_name != NULL ? display_name : "<callee>",
                    NULL, true, NULL, local_fix_label);
                return false;
            }
            }
        }
    }

    if (pmode != PARAM_MODE_REF && track_borrow_provenance
        && borrowed_name != NULL) {
        if (pmode == PARAM_MODE_DEFAULT && callee_decl != NULL &&
            callee_decl->type == AST_FUNC_DECL &&
            ast_func_body(callee_decl) != NULL &&
            semantic_default_aggregate_value(ctx, arg_type) &&
            semantic_param_publication_pending(ctx)) {
            if (!semantic_param_publication_record_default_borrow_call(
                    ctx, call_expr, arg_expr, callee_decl, arg_index,
                    arg_type, borrowed_name, display_name,
                    local_fix_label)) {
                semantic_error(ctx, arg_expr,
                    "Pending default aggregate borrow identity/allocation failed");
                return false;
            }
            return true;
        }
        semantic_validate_borrowed_escape(
            arg_expr, arg_expr, ctx, arg_type, borrowed_name,
            OWNERSHIP_CONSUMER_HELPER_CALL, NULL,
            display_name != NULL ? display_name : "<callee>",
            NULL, false, pmode == PARAM_MODE_OWN ? "own" : "default",
            local_fix_label);
        return false;
    }

    return true;
}
