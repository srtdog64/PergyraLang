#include "transpiler_expr_dispatch_emit.h"

#include <stdlib.h>
#include <string.h>

#include "../../common/string_compat.h"
#include "../../parser/ast_api.h"
#include "../../semantic/diag_codes.h"

#include "../codegen_match_variant_policy.h"
#include "transpiler_async_parallel_emit.h"
#include "transpiler_clone_value_emit.h"
#include "transpiler_context.h"
#include "transpiler_decl_lookup.h"
#include "transpiler_mangled_name.h"
#include "transpiler_enum.h"
#include "transpiler_expr_array_access_emit.h"
#include "transpiler_expr_assignment_emit.h"
#include "transpiler_expr_type_infer.h"
#include "transpiler_expr_call_spawn_emit.h"
#include "transpiler_expr_composite_literal_emit.h"
#include "transpiler_expr_core_emit.h"
#include "transpiler_expr_dispatch_operand.h"
#include "transpiler_expr_literal_emit.h"
#include "transpiler_expr_party_instance_emit.h"
#include "transpiler_format.h"
#include "transpiler_future_type_query.h"
#include "transpiler_host_field_identifier.h"
#include "transpiler_host_self_policy.h"
#include "transpiler_mir_ssa_map.h"
#include "transpiler_mir_ssa_names.h"
#include "transpiler_mir_ssa_utils.h"
#include "transpiler_option_context.h"
#include "transpiler_overlay_host_fields.h"
#include "transpiler_overlay_projection.h"
#include "transpiler_projection.h"
#include "transpiler_slot_target.h"
#include "transpiler_slot_runtime_row.h"
#include "transpiler_spawn_channel_emit.h"
#include "transpiler_symbols.h"
#include "../codegen_type_mapping.h"
#include "transpiler_type_require.h"
#include "transpiler_mir_local_binding.h"
#include "../../compiler/mir/mir_string_result.h"
#include "../../compiler/mir/mir_value_release.h"

static char *capture_owned_value(TranspilerCtx *ctx, ASTNode *expr, char *value)
{
    const MIRInstruction *inst = ctx->active_mir_instruction;
    if (value && inst && inst->stored_array_site == expr) {
        char *copy = strdup_fmt("(__pgy_stored_array_%zu = (%s))", inst->stored_array_slot, value);
        free(value);
        return copy;
    }
    size_t slot = mir_string_leaf_slot(inst, expr);
    if (!value || slot == SIZE_MAX) return value;
    const MIRRoutine *r = ctx->active_mir_routine;
    bool returning = inst->kind == MIR_INST_RETURN || inst->string_receipt_forward;
    if (!r || slot >= (returning ? r->string_receipt_width : r->local_string_count)) {
        free(value);
        transpiler_set_mir_topology_invalid(ctx, "Invalid String allocation receipt");
        return NULL;
    }
    char *captured = strdup_fmt("(%s[%zu] = (char *)(%s))",
        returning ? "__pgy_out_string" : "__pgy_local_strings", slot, value);
    free(value);
    return captured;
}

static char *emit_value(ASTNode *node, TranspilerCtx *ctx);

/* The value of the node. The places it gives away hold nothing afterwards. */
static char *
emit_giving(ASTNode *node, TranspilerCtx *ctx)
{
    char *value = emit_value(node, ctx), *emptied = NULL;
    const MIRValueGive *give = NULL;
    bool nothing = false;
    for (size_t at = 0; node != NULL && value != NULL &&
            (give = mir_value_give_take(&ctx->value_copies, node, &at)) != NULL;) {
        char *place = emit_value((ASTNode *)give->place, ctx);
        char *more = place != NULL ? strdup_fmt("%s%s = (__typeof__(%s)){0}; ",
            emptied != NULL ? emptied : "", place, place) : NULL;
        nothing = give->gives_nothing;
        free(place);
        free(emptied);
        emptied = more;
        if (more != NULL) continue;
        free(value);
        return NULL;
    }
    if (emptied == NULL) return value;
    char *given = nothing ? strdup_fmt("({ %s; %s})", value, emptied)
        : strdup_fmt("({ __auto_type _pgy_given = (%s); %s_pgy_given; })", value, emptied);
    free(emptied);
    free(value);
    return given;
}

char *
emit_expression(ASTNode *node, TranspilerCtx *ctx)
{
    /* A temporary that stands in for the node already holds the copy. */
    if (node != NULL && ctx != NULL && transpiler_ordered_argument_name(ctx, node) == NULL)
        node = mir_value_spared(&ctx->value_copies, node);
    const char *ordered = node != NULL && ctx != NULL ? transpiler_ordered_argument_name(ctx, node) : NULL;
    if (ordered != NULL)
        return strdup_fmt("%s", ordered);
    const MIRValueTemp *temp = node != NULL && ctx != NULL ? mir_value_temp_take(&ctx->value_copies, node) : NULL;
    if (temp != NULL) {
        char *made = emit_expression(node, ctx);
        if (made != NULL && temp->copied) {
            char *copy = transpiler_copy_value(ctx, temp->type_name, made);
            free(made);
            made = copy;
        }
        char *kept = made != NULL ? strdup_fmt("(*(__pgy_value_%zu = (%s), &__pgy_value_%zu))", temp->slot, made, temp->slot) : NULL;
        ctx->value_copies.catching = NULL;
        free(made);
        return kept;
    }
    const char *copied = node != NULL && ctx != NULL
        ? mir_value_copies_take(&ctx->value_copies, node) : NULL;
    if (copied == NULL)
        return emit_giving(node, ctx);
    char *value = emit_giving(node, ctx);
    char *copy = value != NULL ? transpiler_copy_value(ctx, copied, value) : NULL;
    ctx->value_copies.making = NULL;
    free(value);
    return copy;
}

static char *
emit_value(ASTNode *node, TranspilerCtx *ctx)
{
    if (node == NULL) {
        transpiler_set_backend_error_with_hints(ctx,
            PGY_CODE_C_TYPE_UNSUPPORTED,
            PGY_CAUSE_C_TYPE_UNSUPPORTED,
            PGY_FIX_USE_LLVM_BACKEND_OR_EXTEND_TRANSPILER,
            "C backend: expression lowering received a null AST node");
        return NULL;
    }
    switch (node->type) {
    case AST_NUMBER:
    case AST_STRING:
    case AST_BOOLEAN:
        return emit_literal_expression(node);

    case AST_IDENTIFIER: {
        const char *id_name = ast_identifier_name(node);
        char defer_ssa_name[128];
        int defer_ssa = transpiler_defer_exit_ssa_name(
            ctx, node, defer_ssa_name, sizeof(defer_ssa_name));
        if (id_name == NULL) {
            transpiler_set_backend_error_with_hints(ctx,
                PGY_CODE_C_TYPE_UNSUPPORTED,
                PGY_CAUSE_C_TYPE_UNSUPPORTED,
                PGY_FIX_USE_LLVM_BACKEND_OR_EXTEND_TRANSPILER,
                "C backend: identifier expression is missing a name");
            return NULL;
        }
        if (defer_ssa < 0) {
            transpiler_set_mir_topology_invalid(ctx,
                "Deferred read has no current exact MIR SSA binding for '%s'",
                id_name);
            return NULL;
        }
        /* None is target-typed; without contextual Option<T> semantic should
         * already reject it, and the backend keeps a hard guard. */
        if (pgy_codegen_match_variant_lookup(id_name)
                == PGY_MATCH_VARIANT_NONE_CTOR) {
            return transpiler_emit_none_with_context(ctx, node);
        }
        /* Inside parallel wrapper: captured outer variables are accessed
         * through the context struct pointer.  (*_pctx->x) yields the
         * value, and &(*_pctx->x) collapses to _pctx->x (a pointer). */
        if (ctx->in_parallel_wrapper) {
            for (int i = 0; i < ctx->par_capture_slot_count; i++) {
                if (strcmp(ctx->par_capture_slot_names[i], id_name) == 0)
                    return strdup_fmt("(*_pctx->%s)", id_name);
            }
            for (int i = 0; i < ctx->par_capture_typed_count; i++) {
                if (strcmp(ctx->par_capture_typed_names[i], id_name) == 0) {
                    /* Reader arm of a single-writer scalar: the arm sees
                     * the pre-parallel snapshot member, not the live
                     * location (docs/178 Copy evidence). */
                    if (ctx->par_capture_typed_snapshot[i])
                        return strdup_fmt("_pctx->%s__snap", id_name);
                    return strdup_fmt("(*_pctx->%s)", id_name);
                }
            }
        }
        if (defer_ssa == 0 && transpiler_current_function_has_self_receiver(ctx)
            && transpiler_is_implicit_field(ctx, id_name)) {
            char *field_expr =
                transpiler_emit_current_host_field_identifier(ctx, id_name);
            if (field_expr != NULL)
                return field_expr;
        }
        /* When the same identifier is both an active SSA local (let-decl
         * or assignment LHS in the current scope) AND a field of the
         * enclosing host class/zone/party/etc., the local must win.
         * Otherwise `let heated = ...` inside a zone method silently
         * resolves the right-hand `heated` to `self->heated` and the
         * `_pgy_ssa_heated_N` local goes unused, breaking the C build
         * with "heated undeclared". Skip every implicit-field promotion
         * branch when the SSA resolver has a binding for this name. */
        bool ident_has_active_ssa = defer_ssa == 1 ||
            transpiler_resolve_active_ssa_name(ctx, id_name) != NULL;
        bool ident_is_stale_host_field_snapshot = false;
        if (ident_has_active_ssa && defer_ssa == 0) {
            ident_is_stale_host_field_snapshot =
                transpiler_identifier_is_stale_host_field_snapshot(ctx,
                    id_name);
            if (ident_is_stale_host_field_snapshot) {
                ident_has_active_ssa = false;
            }
        }
        if (strcmp(id_name, "self") != 0
            && ident_is_stale_host_field_snapshot) {
            char *field_expr =
                transpiler_emit_current_host_field_identifier(ctx, id_name);
            if (field_expr != NULL)
                return field_expr;
        }
        if (strcmp(id_name, "self") != 0
            && !ident_has_active_ssa
            && lookup_typed_entry(ctx, id_name) == NULL
            && !transpiler_identifier_is_current_true_local(ctx, id_name)) {
            bool id_is_slot = is_slot_var(ctx, id_name);
            if (!id_is_slot
                || (lookup_slot_is_self_field(ctx, id_name)
                    && current_class_has_field(ctx, id_name))) {
                char *field_expr =
                    transpiler_emit_current_host_field_identifier(ctx,
                        id_name);
                if (field_expr != NULL)
                    return field_expr;
            }
        }
        const char *ssa_name = defer_ssa == 1 ? defer_ssa_name
            : transpiler_resolve_active_ssa_name(ctx, id_name);
        if (ssa_name != NULL) {
            char *c_ssa_name = transpiler_make_c_ssa_name(ctx, ssa_name);
            const char *slot_type = lookup_typed_var(ctx, id_name);
            if (slot_type == NULL) {
                char base_name[128];
                size_t version = 0;
                if (transpiler_parse_versioned_name(id_name, base_name, sizeof(base_name), &version))
                    slot_type = lookup_typed_var(ctx, base_name);
            }
            if (slot_type != NULL && transpiler_type_name_is_slot_like(slot_type)
                && !ctx->suppress_slot_auto_read) {
                char inner_buf[128];
                const char *inner = NULL;
                bool secure = strncmp(slot_type, "SecureSlot<", 11) == 0;
                if (slot_inner_type_name_copy(slot_type, inner_buf,
                        sizeof(inner_buf)))
                    inner = inner_buf;
                if (inner == NULL || inner[0] == '\0'
                    || strcmp(inner, "Unknown") == 0) {
                    transpiler_set_backend_error_with_hints(ctx,
                        PGY_CODE_C_TYPE_UNSUPPORTED,
                        PGY_CAUSE_C_TYPE_UNSUPPORTED,
                        PGY_FIX_ANNOTATE_CONCRETE_TYPE,
                    "C slot SSA auto-read requires concrete Slot<T> payload metadata");
                    free(c_ssa_name);
                    return NULL;
                }
                const char *token_name = secure
                    ? require_slot_token_name(ctx, id_name, "SecureSlot SSA auto-read")
                    : NULL;
                if (secure && token_name == NULL) {
                    free(c_ssa_name);
                    return NULL;
                }
                const char *read_fn = transpiler_slot_runtime_fn(
                    ctx, secure, inner, "Read");
                if (read_fn == NULL) {
                    free(c_ssa_name);
                    return NULL;
                }
                char *result = secure
                    ? strdup_fmt("%s(&%s, &%s)",
                                  read_fn, c_ssa_name, token_name)
                    : strdup_fmt("%s(&%s)", read_fn, c_ssa_name);
                free(c_ssa_name);
                return result;
            }
            return c_ssa_name;
        }
        {
            ASTNode *alias_expr = lookup_alias_expr(ctx, id_name);
            if (alias_expr != NULL)
                return emit_expression(alias_expr, ctx);
        }
        TypedVarEntry *projection_entry = lookup_typed_entry(ctx, id_name);
        /* Slot sugar: auto-Read emits pgy_read_T(&x) instead of x. */
        if (!ctx->suppress_slot_auto_read && is_slot_var(ctx, id_name)) {
            char inner_buf[128];
            const char *inner = NULL;
            bool secure = lookup_slot_is_secure(ctx, id_name);
            if (lookup_slot_type_copy(ctx, id_name, inner_buf,
                    sizeof(inner_buf))) {
                inner = inner_buf;
            }
            if (inner == NULL || inner[0] == '\0'
                || strcmp(inner, "Unknown") == 0) {
                transpiler_set_backend_error_with_hints(ctx, PGY_CODE_C_TYPE_UNSUPPORTED, PGY_CAUSE_C_TYPE_UNSUPPORTED, PGY_FIX_USE_LLVM_BACKEND_OR_EXTEND_TRANSPILER, "cannot determine slot payload type for auto-read of '%s'",
                    id_name != NULL ? id_name : "<slot>");
                return NULL;
            }
            char *slot_ref = slot_ref_expr(ctx, id_name, id_name);
            if (slot_ref == NULL)
                return NULL;
            const char *token_name = secure
                ? require_slot_token_name(ctx, id_name, "SecureSlot auto-read")
                : NULL;
            if (secure && token_name == NULL) {
                free(slot_ref);
                return NULL;
            }
            const char *read_fn = transpiler_slot_runtime_fn(
                ctx, secure, inner, "Read");
            if (read_fn == NULL) {
                free(slot_ref);
                return NULL;
            }
            char *result = secure
                ? strdup_fmt("%s(%s, &%s)",
                              read_fn, slot_ref, token_name)
                : strdup_fmt("%s(%s)", read_fn, slot_ref);
            free(slot_ref);
            return result;
        }
        {
            char enum_variant[128];
            if (lookup_enum_variant_qualified_name_copy(ctx, id_name,
                    enum_variant, sizeof(enum_variant))) {
                return pergyra_strdup(enum_variant);
            }
        }
        if (projection_entry != NULL && projection_entry->is_projection_borrow) {
            const char *source_type = lookup_typed_var(ctx, projection_entry->source_slot);
            if (transpiler_projection_type_is_struct_like(
                    ctx, projection_entry->type_name)
                && is_nominal_host_type_name(ctx, source_type)) {
                return emit_projection_literal_by_name(
                    ctx, projection_entry->type_name, source_type,
                    projection_entry->source_slot);
            }
        }
        if (projection_entry == NULL
            && !transpiler_identifier_is_current_true_local(ctx, id_name)) {
            const char *callable_symbol =
                transpiler_c_user_callable_reference_symbol(ctx, id_name);
            if (callable_symbol != NULL)
                return pergyra_strdup(callable_symbol);
        }
        return pergyra_strdup(id_name);
    }

    case AST_BINARY:
        return capture_owned_value(ctx, node, emit_binary(node, ctx));

    case AST_UNARY:
        return emit_unary(node, ctx);

    case AST_CALL:
        return capture_owned_value(ctx, node, emit_call(node, ctx));

    case AST_MEMBER_ACCESS: {
        ASTNode *member_object = ast_member_object(node);
        const char *member_name = ast_member_name(node);
        if (member_object != NULL
            && member_object->type == AST_IDENTIFIER
            && member_name != NULL) {
            TypedVarEntry *entry = lookup_typed_entry(ctx,
                ast_identifier_name(member_object));
            if (entry != NULL && entry->is_projection_borrow) {
                const char *source_type = lookup_typed_var(ctx, entry->source_slot);
                char *source_path = NULL;
                int source_status = 0;
                if (is_nominal_host_type_name(ctx, source_type)) {
                    source_status = resolve_projection_source_path_by_name(
                        ctx, source_type, member_name, 0, &source_path);
                }
                if (source_status == 1 && source_path != NULL) {
                    TypedVarEntry *source_entry = lookup_typed_entry(ctx, entry->source_slot);
                    char *result = strdup_fmt(
                        (source_entry != NULL && source_entry->is_indirect_ref)
                            ? "%s->%s"
                            : "%s.%s",
                        entry->source_slot, source_path);
                    return result;
                }
            }
        }
        char *obj = transpiler_dispatch_emit_part(ctx, member_object,
            "member access", "receiver");
        if (obj == NULL)
            return NULL;
        /* Enum variant access: Color.Red -> Color_Red. A module namespace
         * member `Math.Add` names the normalized top-level function
         * `Math_Add`, whose C symbol the callable owner spells. */
        if (member_object->type == AST_IDENTIFIER
            && ast_identifier_name(member_object) != NULL
            && ast_identifier_name(member_object)[0] >= 'A'
            && ast_identifier_name(member_object)[0] <= 'Z') {
            char *result = strdup_fmt("%s_%s", obj, member_name);
            const char *callable_symbol = result != NULL
                ? transpiler_c_user_callable_reference_symbol(ctx, result)
                : NULL;
            free(obj);
            if (callable_symbol != NULL) {
                free(result);
                return pergyra_strdup(callable_symbol);
            }
            return result;
        }
        if (member_object->type == AST_IDENTIFIER
            && strcmp(ast_identifier_name(member_object), "self") == 0) {
            ASTNode *host_decl = transpiler_current_host_decl_local(ctx);
            bool self_is_pointer = current_class_uses_self_cell(ctx)
                || transpiler_host_decl_uses_pointer_self(host_decl);
            char *result = strdup_fmt(self_is_pointer
                ? "%s->%s"
                : "%s.%s", obj, member_name);
            free(obj);
            return result;
        }
        /* Subject-ref parameter: use -> for member access */
        if (member_object->type == AST_IDENTIFIER) {
            TypedVarEntry *entry = lookup_typed_entry(ctx,
                ast_identifier_name(member_object));
            if (entry != NULL && entry->is_indirect_ref) {
                char *result = strdup_fmt("%s->%s", obj, member_name);
                free(obj);
                return result;
            }
        }
        char *result = strdup_fmt("%s.%s", obj, member_name);
        free(obj);
        return result;
    }

    case AST_ARRAY_ACCESS: {
        return emit_array_access_expression(node, ctx);
    }

    case AST_TUPLE_LITERAL:
    case AST_ARRAY_LITERAL:
    case AST_MAP_LITERAL:
    case AST_SET_LITERAL:
        return emit_composite_literal_expression(node, ctx);

    case AST_CAST: {
        const char *target = ast_cast_target_type(node);
        ASTNode *operand_node = ast_cast_operand(node);
        char *operand = emit_expression(operand_node, ctx);
        const char *c_cast = NULL;
        char *result;
        if (operand == NULL)
            return NULL;
        if (target != NULL && strcmp(target, "Int") == 0)
            c_cast = "int32_t";
        else if (target != NULL && strcmp(target, "Long") == 0)
            c_cast = "int64_t";
        else if (target != NULL && strcmp(target, "Float") == 0)
            c_cast = "float";
        if (c_cast == NULL) {
            free(operand);
            transpiler_set_backend_error_with_hints(ctx,
                PGY_CODE_C_TYPE_UNSUPPORTED, PGY_CAUSE_C_TYPE_UNSUPPORTED,
                PGY_FIX_ANNOTATE_CONCRETE_TYPE,
                "C backend: cast to '%s' is not lowered (numeric Int/Long/Float only)",
                target != NULL ? target : "<type>");
            return NULL;
        }
        /* Float->Int is hard UB in C when the value is NaN or out of the
         * target's range; route it through the fail-closed runtime
         * conversion, mirroring the LLVM leg (docs/189 C1). */
        if (strcmp(c_cast, "float") != 0) {
            const char *operand_type =
                transpiler_expr_infer_type_name(ctx, operand_node);
            bool operand_is_fp = operand_type != NULL
                && (strcmp(operand_type, "Float") == 0
                    || strcmp(operand_type, "Double") == 0);
            if (operand_is_fp) {
                result = strdup_fmt("pgy_checked_f2i_%s_export((double)(%s))",
                    strcmp(c_cast, "int64_t") == 0 ? "i64" : "i32", operand);
                free(operand);
                return result;
            }
        }
        result = strdup_fmt("((%s)(%s))", c_cast, operand);
        free(operand);
        return result;
    }

    case AST_TYPE_TEST: {
        const char *target = ast_type_test_target_type(node);
        ASTNode *operand_node = ast_type_test_operand(node);
        const char *tgt_canon = ast_type_name_canonical_scalar(target);
        const char *src_canon;
        char *operand;
        char *result;
        if (tgt_canon == NULL) {
            transpiler_set_backend_error_with_hints(ctx,
                PGY_CODE_C_TYPE_UNSUPPORTED, PGY_CAUSE_C_TYPE_UNSUPPORTED,
                PGY_FIX_ANNOTATE_CONCRETE_TYPE,
                "C backend: type-test to '%s' is not lowered (Int/Long/Float/Bool only)",
                target != NULL ? target : "<type>");
            return NULL;
        }
        src_canon = ast_type_name_canonical_scalar(
            infer_expression_type_name(ctx, operand_node));
        operand = emit_expression(operand_node, ctx);
        if (operand == NULL)
            return NULL;
        result = strdup_fmt("((void)(%s), %s)", operand,
            (src_canon != NULL && strcmp(src_canon, tgt_canon) == 0)
                ? "true" : "false");
        free(operand);
        return result;
    }

    case AST_ASSIGNMENT: {
        ASTNode *target_node = ast_assignment_target(node);
        ASTNode *value_node = ast_assignment_value(node);
        return transpiler_emit_assignment_expression_parts(ctx,
            target_node, value_node, ast_assignment_operation(node));
    }

    case AST_AWAIT_EXPR:
        {
            ASTNode *awaited = ast_await_expression(node);
            char *expr = transpiler_dispatch_emit_part(ctx, awaited,
                "await", "task handle");
            char inner_buf[128];
            const char *inner = NULL;
            bool is_remote = is_remote_future_expr(ctx,
                awaited);
            char *result;
            if (lookup_future_inner_type_copy(ctx,
                    awaited,
                    inner_buf, sizeof(inner_buf))) {
                inner = inner_buf;
            }
            if (expr == NULL
                || inner == NULL || inner[0] == '\0'
                || strcmp(inner, "Unknown") == 0) {
                transpiler_set_backend_error_with_hints(ctx,
                    PGY_CODE_C_TYPE_UNSUPPORTED,
                    PGY_CAUSE_C_TYPE_UNSUPPORTED,
                    PGY_FIX_ANNOTATE_CONCRETE_TYPE,
                    "C await expression requires concrete Future<T> result metadata");
                free(expr);
                return NULL;
            }
            if (is_remote && strcmp(inner, "Void") == 0) {
                transpiler_set_backend_error_with_hints(ctx,
                    PGY_CODE_C_TYPE_UNSUPPORTED,
                    PGY_CAUSE_C_TYPE_UNSUPPORTED,
                    PGY_FIX_ANNOTATE_CONCRETE_TYPE,
                    "C await expression does not lower RemoteFuture<Void>; "
                    "semantic analysis must reject it until Result<Void> ABI "
                    "is frozen");
                free(expr);
                return NULL;
            }
            if (strcmp(inner, "Void") == 0) {
                result = strdup_fmt("pgy_await_void(%s)", expr);
            } else if (is_remote) {
                /* RemoteFuture<T> -> Result<T>: wrap in PgyResult. */
                char inner_c_type_buf[256];
                const char *inner_c_type = NULL;
                if (transpiler_require_type_name_c_type_copy(ctx, inner,
                        "RemoteFuture await result",
                        inner_c_type_buf,
                        sizeof(inner_c_type_buf))) {
                    inner_c_type = inner_c_type_buf;
                }
                if (inner_c_type == NULL) {
                    transpiler_set_backend_error_with_hints(ctx,
                        PGY_CODE_C_TYPE_UNSUPPORTED,
                        PGY_CAUSE_C_TYPE_UNSUPPORTED,
                        PGY_FIX_ANNOTATE_CONCRETE_TYPE,
                        "C await expression cannot render RemoteFuture result type '%s'",
                        inner);
                    free(expr);
                    return NULL;
                }
                result = strdup_fmt("pgy_await_result_take(%s, %s, %s)",
                    expr, inner, inner_c_type);
            } else {
                char inner_c_type_buf[256];
                const char *inner_c_type = NULL;
                if (transpiler_require_type_name_c_type_copy(ctx, inner,
                        "Future await result",
                        inner_c_type_buf,
                        sizeof(inner_c_type_buf))) {
                    inner_c_type = inner_c_type_buf;
                }
                if (inner_c_type == NULL) {
                    transpiler_set_backend_error_with_hints(ctx,
                        PGY_CODE_C_TYPE_UNSUPPORTED,
                        PGY_CAUSE_C_TYPE_UNSUPPORTED,
                        PGY_FIX_ANNOTATE_CONCRETE_TYPE,
                        "C await expression cannot render Future result type '%s'",
                        inner);
                    free(expr);
                    return NULL;
                }
                result = strdup_fmt("pgy_await_take(%s, %s)",
                    expr, inner_c_type);
            }
            free(expr);
            return result;
        }

    case AST_SPAWN_EXPR:
        return emit_spawn_expr(node, ctx);

    case AST_PARALLEL_BLOCK:
        /* Expression-form parallel join (docs/181 R2). */
        return transpiler_emit_parallel_join_expr_parts(node, ctx);

    case AST_CHANNEL_SEND:
        return emit_channel_send(node, ctx);

    case AST_CHANNEL_RECV:
        return emit_channel_recv(node, ctx);

    case AST_EVENT_INVOKE: {
        char *event = transpiler_dispatch_emit_part(ctx,
            ast_event_invoke_event(node), "event invoke", "event");
        CodeBuf *args = codebuf_create();
        if (event == NULL) {
            codebuf_destroy(args);
            return NULL;
        }
        for (size_t i = 0; i < ast_event_invoke_arg_count(node); i++) {
            char *arg = transpiler_dispatch_emit_part(ctx,
                ast_event_invoke_argument(node, i),
                "event invoke", "argument");
            if (arg == NULL) {
                free(event);
                codebuf_destroy(args);
                return NULL;
            }
            if (i > 0)
                codebuf_write(args, ", ");
            codebuf_write(args, "%s", arg);
            free(arg);
        }
        char *result = strdup_fmt("%s_INVOKE(&%s%s%s)",
                                  event,
                                  event,
                                  args->len > 0 ? ", " : "",
                                  args->data);
        free(event);
        codebuf_destroy(args);
        return result;
    }

    case AST_CONTEXT_ACCESS:
        if (ast_context_access_role_slot_name(node) != NULL) {
            return strdup_fmt("self->%s",
                              ast_context_access_role_slot_name(node));
        }
        return pergyra_strdup("self");

    case AST_PARTY_INSTANCE:
        return emit_party_instance_expr(node, ctx);

    case AST_LAMBDA_EXPR:
        return emit_lambda_expr(node, ctx);

    default:
        transpiler_set_backend_error_with_hints(ctx, PGY_CODE_C_TYPE_UNSUPPORTED, PGY_CAUSE_C_TYPE_UNSUPPORTED, PGY_FIX_USE_LLVM_BACKEND_OR_EXTEND_TRANSPILER, "C backend: unsupported expression node type %d at line %d",
            (int)node->type, node->line);
        return NULL;
    }
}
