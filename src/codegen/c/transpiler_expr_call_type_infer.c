/*
 * Copyright (c) 2026 Pergyra Language Project
 * C backend call expression type inference owner.
 */

#include "transpiler_expr_call_type_infer.h"

#include <stdlib.h>
#include <string.h>

#include "../../compiler/mir/mir_decl_headers.h"
#include "../codegen_slot_type_policy.h"
#include "../codegen_builtin_type_table.h"
#include "../codegen_match_variant_policy.h"
#include "transpiler_channel_type_query.h"
#include "transpiler_context.h"
#include "transpiler_decl_lookup.h"
#include "transpiler_expr_type_infer.h"
#include "transpiler_enum.h"
#include "transpiler_expr_type_infer_call_policy.h"
#include "transpiler_future_type_query.h"
#include "transpiler_generic_binding_query.h"
#include "transpiler_generic_param_query.h"
#include "transpiler_inventory_view.h"
#include "transpiler_mir_inventory_intent_collect.h"
#include "transpiler_mir_signature.h"
#include "transpiler_nominal.h"
#include "transpiler_role_ability_helpers.h"
#include "transpiler_symbols.h"
#include "transpiler_option_context.h"
#include "../codegen_type_mapping.h"
#include "transpiler_type_render.h"

#include "../../compiler/mir/mir_source_local_expr_call_facts.h"
#include "../../parser/ast_api.h"

static const char *
transpiler_infer_selected_routine_call_type_name(TranspilerCtx *ctx,
                                                 ASTNode *call,
                                                 bool *handled)
{
    MIRRoutineSourceLookup lookup;
    const char *return_type_name;
    uint32_t callee_decl_id;
    ASTNode *callee;

    if (handled != NULL)
        *handled = false;
    if (ctx == NULL || call == NULL || call->type != AST_CALL
        || (callee = ast_call_callee(call)) == NULL
        || (callee->type != AST_MEMBER_ACCESS
            && callee->type != AST_IDENTIFIER)) {
        return NULL;
    }

    callee_decl_id = ast_call_semantic_callee_decl_id(call);
    if (callee_decl_id == 0)
        return NULL;

    if (callee->type == AST_IDENTIFIER) {
        MIRRoutineInventory inventory;
        mir_routine_inventory_from_program(ctx->mir, &inventory);
        lookup = mir_routine_inventory_find_method_alias(
            &inventory, callee_decl_id, ast_identifier_name(callee));
    } else {
        lookup = transpiler_active_routine_lookup_by_source_syntax_id(
            ctx, callee_decl_id);
    }
    if (lookup.status == MIR_ROUTINE_SOURCE_LOOKUP_DUPLICATE) {
        if (handled != NULL)
            *handled = true;
        transpiler_set_mir_inventory_missing(ctx,
            "MIR-only C path found duplicate qualified function-call routines for source syntax id '%u'",
            callee_decl_id);
        return "Unknown";
    }
    const MIRRoutine *routine = lookup.routine;
    if (lookup.status != MIR_ROUTINE_SOURCE_LOOKUP_UNIQUE
        || routine == NULL
        || (callee->type == AST_MEMBER_ACCESS
            && mir_routine_kind(routine) != MIR_SCOPE_FUNCTION)) {
        return NULL;
    }

    if (handled != NULL)
        *handled = true;
    if (!transpiler_mir_routine_signature_metadata_complete_for(ctx,
            routine,
            NULL,
            TRANSPILER_MIR_SIGNATURE_REQUIRE_RETURN_TYPE_NAME,
            "MIR-only C path missing qualified function-call signature metadata for '%s'",
            "MIR-only C path missing qualified function-call return type-name metadata for '%s'",
            NULL)) {
        return "Unknown";
    }
    return_type_name =
        transpiler_mir_routine_return_type_name(routine);
    if (return_type_name == NULL)
        return "Unknown";
    return transpiler_infer_arena_copy_type_name(ctx, return_type_name);
}

/* The declared function's own return type; no builtin spelling applies. */
static const char *
transpiler_infer_function_decl_call_type_name(TranspilerCtx *ctx,
                                              ASTNode *expr,
                                              const char *name,
                                              ASTNode *decl)
{
    if (decl != NULL && decl->type == AST_INTENT_DECL)
        return "Bool";
    if (decl == NULL || decl->type != AST_FUNC_DECL)
        return "Unknown";
    {
        ASTNode *return_type = NULL;
        const MIRRoutine *routine =
            transpiler_find_mir_function(ctx, decl);
        bool generic_call =
            transpiler_mir_or_ast_function_is_generic(routine, decl);
        bool extern_func =
            transpiler_decl_is_extern_function(ctx, decl);
        if (generic_call) {
            char *resolved = transpiler_generic_call_return_type_from_mir(ctx, decl, expr);
            if (resolved == NULL) {
                transpiler_set_mir_inventory_missing(ctx,
                    "C generic call return requires MIR specialization metadata for '%s'", name);
                return "Unknown";
            }
            const char *copied = transpiler_infer_arena_copy_type_name(ctx, resolved);
            free(resolved);
            return copied != NULL ? copied : "Unknown";
        }
        if (!generic_call && !extern_func
            && transpiler_active_has_mir(ctx)) {
            const char *return_type_name = NULL;
            if (routine == NULL) {
                transpiler_set_mir_inventory_missing(ctx,
                    "MIR-only C path missing function inference routine for '%s'",
                    name != NULL ? name : "(anonymous-call)");
                return "Unknown";
            }
            if (!transpiler_mir_routine_signature_metadata_complete_for(ctx,
                    routine,
                    decl,
                    TRANSPILER_MIR_SIGNATURE_REQUIRE_RETURN_TYPE_NAME,
                    "MIR-only C path missing function inference signature metadata for '%s'",
                    "MIR-only C path missing function inference return type-name metadata for '%s'",
                    NULL)) {
                return "Unknown";
            }
            return_type_name =
                transpiler_mir_routine_return_type_name(routine);
            if (return_type_name != NULL) {
                return transpiler_infer_arena_copy_type_name(
                    ctx, return_type_name);
            }
            return_type =
                transpiler_mir_routine_return_type(routine);
        } else if (extern_func) {
            return_type = ast_func_return_type(decl);
        } else {
            return_type = NULL;
        }
        if (return_type != NULL) {
            char *resolved = render_type_name_in_ctx(ctx, return_type);
            {
                const char *copied =
                    transpiler_infer_arena_copy_type_name(ctx,
                                                          resolved);
                free(resolved);
                return copied != NULL ? copied : "Unknown";
            }
        }
    }
    return "Unknown";
}

/* A declared call uses only its selected event, method, function, or intent. */
static const char *
transpiler_infer_declared_call_type_name(TranspilerCtx *ctx, ASTNode *expr,
                                         const char *name)
{
    TranspilerSelectedCall selected =
        transpiler_selected_source_callable(ctx, expr, name);
    ASTNode *decl = selected.decl;
    if (selected.kind == TRANSPILER_SELECTED_CALL_INVALID) {
        transpiler_set_mir_inventory_missing(ctx,
            "MIR-only C path missing selected declaration for call '%s'",
            name != NULL ? name : "(anonymous)");
        return "Unknown";
    }
    if (selected.kind == TRANSPILER_SELECTED_CALL_EVENT)
        return "Void";
    if (selected.kind == TRANSPILER_SELECTED_CALL_METHOD_ALIAS) {
        if (!transpiler_mir_routine_signature_metadata_complete_for(ctx,
                selected.alias, NULL,
                TRANSPILER_MIR_SIGNATURE_REQUIRE_RETURN_TYPE_NAME,
                "MIR-only C path missing qualified function-call signature metadata for '%s'",
                "MIR-only C path missing qualified function-call return type-name metadata for '%s'",
                NULL))
            return "Unknown";
        return transpiler_infer_arena_copy_type_name(ctx,
            transpiler_mir_routine_return_type_name(selected.alias));
    }
    if (selected.kind == TRANSPILER_SELECTED_CALL_HOST_METHOD) {
        const char *host_name = transpiler_decl_name_local(
            transpiler_current_host_decl_local(ctx));
        const MIRDeclMethod *host_method_meta = selected.host_method;
        ASTNode *host_return_type = NULL;
        const char *host_return_type_name =
            transpiler_mir_decl_method_return_type_name(
                host_method_meta);
        if (!transpiler_mir_decl_method_metadata_complete_for(ctx,
                host_method_meta,
                host_name,
                name,
                TRANSPILER_MIR_DECL_METHOD_REQUIRE_RETURN_TYPE_NAME,
                "MIR-only C path missing hosted self-call inference return type-name metadata for '%s.%s'",
                NULL)) {
            return "Unknown";
        }
        if (host_return_type_name != NULL) {
            return transpiler_infer_arena_copy_type_name(
                ctx, host_return_type_name);
        }
        host_return_type =
            transpiler_mir_decl_method_return_type(host_method_meta);
        if (host_return_type != NULL) {
            char *resolved =
                render_type_name_in_ctx(ctx, host_return_type);
            const char *copied =
                transpiler_infer_arena_copy_type_name(ctx, resolved);
            free(resolved);
            return copied != NULL ? copied : "Unknown";
        }
        transpiler_set_mir_inventory_missing(ctx,
            "MIR-only C path missing selected hosted-call result for '%s.%s'",
            host_name, name != NULL ? name : "(anonymous)");
        return "Unknown";
    }

    return transpiler_infer_function_decl_call_type_name(
        ctx, expr, name, decl);
}

const char *
transpiler_expr_infer_call_type_name(TranspilerCtx *ctx, ASTNode *expr)
{
    if (expr == NULL || expr->type != AST_CALL)
        return "Unknown";

    if (ast_call_callee(expr) != NULL
        && ast_call_callee(expr)->type == AST_MEMBER_ACCESS
        && ast_member_name(ast_call_callee(expr)) != NULL) {
        bool static_function_call = false;
        const char *static_return_type =
            transpiler_infer_selected_routine_call_type_name(
                ctx, expr, &static_function_call);
        if (static_function_call)
            return static_return_type != NULL ? static_return_type : "Unknown";
        ASTNode *receiver = ast_member_object(ast_call_callee(expr));
        const char *method_name = ast_member_name(ast_call_callee(expr));
        const char *receiver_type =
            transpiler_expr_infer_type_name(ctx, receiver);
        if (receiver_type != NULL && method_name != NULL) {
            if (pgy_codegen_type_name_is_slot_or_view(receiver_type)
                && pgy_codegen_call_name_is_read(method_name)) {
                return transpiler_infer_slot_inner_type_name(ctx,
                                                             receiver_type);
            }
            if (pgy_codegen_type_name_is_device_slot(receiver_type)
                && pgy_codegen_call_name_is_read(method_name)) {
                return transpiler_infer_slot_inner_type_name(ctx,
                                                             receiver_type);
            }
            if (pgy_codegen_type_name_is_slot_family(receiver_type)
                && (pgy_codegen_call_name_is_write(method_name)
                    || pgy_codegen_call_name_is_release(method_name))) {
                return "Void";
            }
            if (transpiler_type_name_is_array_or_slice(receiver_type)
                && strcmp(method_name, "Slice") == 0) {
                const char *inner =
                    transpiler_infer_slot_inner_type_name(ctx, receiver_type);
                if (inner == NULL || inner[0] == '\0')
                    return "Unknown";
                return transpiler_infer_arena_format_type_name(ctx, "Slice",
                                                               inner);
            }
        }
        if (receiver != NULL && receiver->type == AST_MEMBER_ACCESS
            && ast_member_object(receiver) != NULL
            && ast_member_object(receiver)->type == AST_IDENTIFIER
            && ast_member_name(receiver) != NULL) {
            /* A party's dyn role slot dispatches through the required
             * ability that provides the method; that declaration owns the
             * result type. */
            const char *party_type = lookup_typed_var(ctx,
                ast_identifier_name(ast_member_object(receiver)));
            const char *slot_result =
                transpiler_party_slot_method_return_type_name(ctx,
                    find_party_decl(ctx, party_type),
                    ast_member_name(receiver), method_name);
            if (slot_result != NULL)
                return transpiler_infer_arena_copy_type_name(ctx, slot_result);
        }
        {
            const MIRDeclMethod *method_meta = NULL;
            ASTNode *method_return_type = NULL;
            receiver_type =
                transpiler_resolve_nominal_host_expr_type_name(ctx, receiver);
            if (receiver_type != NULL) {
                const char *method_return_type_name = NULL;
                method_meta = transpiler_find_host_method_metadata_in_context(
                    ctx, receiver_type, method_name);
                if (!transpiler_mir_decl_method_metadata_complete_for(ctx,
                        method_meta,
                        receiver_type,
                        method_name,
                        TRANSPILER_MIR_DECL_METHOD_REQUIRE_RETURN_TYPE_NAME,
                        "MIR-only C path missing member-call inference return type-name metadata for '%s.%s'",
                        NULL)) {
                    return "Unknown";
                }
                method_return_type_name =
                    transpiler_mir_decl_method_return_type_name(method_meta);
                if (method_return_type_name != NULL)
                    return transpiler_infer_arena_copy_type_name(
                        ctx, method_return_type_name);
                method_return_type =
                    transpiler_mir_decl_method_return_type(method_meta);
            }
            if (method_return_type != NULL) {
                char *resolved = render_type_name_in_ctx(ctx,
                                                         method_return_type);
                const char *copied =
                    transpiler_infer_arena_copy_type_name(ctx, resolved);
                free(resolved);
                return copied != NULL ? copied : "Unknown";
            }
        }
    }

    /* Semantic chose a declaration over a builtin or stdlib operation of
     * the same spelling (docs/205 R7). */
    if (ast_call_semantic_callee_declared_callable(expr))
        return transpiler_infer_declared_call_type_name(
            ctx, expr, ast_identifier_name(ast_call_callee(expr)));

    if (ast_call_callee(expr) != NULL
        && ast_call_callee(expr)->type == AST_IDENTIFIER
        && ast_identifier_name(ast_call_callee(expr)) != NULL) {
        const char *name = ast_identifier_name(ast_call_callee(expr));
        uint32_t selected_id = ast_call_semantic_callee_decl_id(expr);
        uint32_t binding_id = ast_identifier_binding_syntax_id(
            ast_call_callee(expr));
        ASTNode *constructor = NULL;
        char qualified[128];
        const char *constructor_result = NULL;
        if (!pgy_codegen_match_variant_is_builtin(
                pgy_codegen_match_variant_lookup(name))) {
            constructor = find_class_decl(ctx, name);
            if (constructor == NULL)
                constructor = transpiler_find_domain_constructor_decl_local(
                    ctx, name);
            if (constructor != NULL) {
                constructor_result = name;
            } else if (lookup_enum_variant_qualified_name_copy(
                    ctx, name, qualified, sizeof(qualified))) {
                size_t len = strlen(qualified), variant_len = strlen(name);
                if (len > variant_len + 1
                    && qualified[len - variant_len - 1] == '_') {
                    qualified[len - variant_len - 1] = '\0';
                    constructor = find_enum_decl(ctx, qualified);
                    constructor_result = qualified;
                }
            }
        }
        if (constructor_result != NULL) {
            if (constructor == NULL || selected_id == 0
                || selected_id != ast_node_stable_id(constructor)
                || (binding_id != 0 && binding_id != selected_id)
                || ast_call_semantic_callee_is_stdlib(expr)
                || ast_call_semantic_callee_value_binding_id(expr) != 0) {
                transpiler_set_mir_inventory_missing(ctx,
                    "C constructor inference has no matching selected declaration");
                return "Unknown";
            }
            return transpiler_infer_arena_copy_type_name(ctx,
                constructor_result);
        }
        if (selected_id != 0) {
            transpiler_set_mir_inventory_missing(ctx,
                "C call inference has no matching selected constructor");
            return "Unknown";
        }
        size_t argc = ast_call_arg_count(expr);
        ASTNode *arg0 = ast_call_argument(expr, 0);
        const char *simple_type = NULL;
        TranspilerInferCallOp op = transpiler_infer_call_lookup(name);
        if ((strcmp(name, "ArrayFilter") == 0
             || strcmp(name, "ArrayMap") == 0)
            && transpiler_active_has_mir(ctx)
            && ctx->active_mir_routine != NULL) {
            MIRSourceLocalTypeScratch scratch = {0};
            const char *owner_type = mir_source_local_call_expr_type_name(
                transpiler_active_mir_identity(ctx), ctx->active_mir_routine,
                &scratch, expr);
            /* The MIR source-local call owner is authoritative for this
             * result shape. An absent callback/collection fact stays
             * Unknown; the array-access consumer then fails closed. */
            if (owner_type == NULL || owner_type[0] == '\0')
                return "Unknown";
            return transpiler_infer_arena_copy_type_name(ctx, owner_type);
        }
        if (transpiler_infer_call_is_numeric_passthrough(op)) {
            if (argc >= 1) {
                const char *arg_type =
                    transpiler_expr_infer_type_name(ctx, arg0);
                if (arg_type != NULL && strcmp(arg_type, "Unknown") != 0)
                    return arg_type;
            }
            return "Int";
        }
        if (op == TRANS_INFER_CALL_MAP_GET && argc >= 1) {
            const char *map_type = transpiler_expr_infer_type_name(ctx, arg0);
            if (transpiler_type_name_is_hashmap(map_type)) {
                char value_buf[64];
                copy_constructed_arg_name_at(map_type, 1, value_buf,
                                             sizeof(value_buf));
                if (value_buf[0] == '\0')
                    return "Unknown";
                return transpiler_infer_arena_copy_type_name(ctx, value_buf);
            }
            return "Unknown";
        }
        if ((op == TRANS_INFER_CALL_MAP_KEYS
             || op == TRANS_INFER_CALL_SET_VALUES)
            && argc >= 1) {
            const char *collection_type =
                transpiler_expr_infer_type_name(ctx, arg0);
            char inner_buf[64];
            if ((op == TRANS_INFER_CALL_MAP_KEYS
                 && transpiler_type_name_is_hashmap(collection_type))
                || (op == TRANS_INFER_CALL_SET_VALUES
                    && transpiler_type_name_is_set(collection_type))) {
                copy_constructed_arg_name_at(collection_type, 0, inner_buf,
                                             sizeof(inner_buf));
                return inner_buf[0] != '\0'
                    ? transpiler_infer_arena_format_type_name(ctx, "Array",
                                                              inner_buf)
                    : "Unknown";
            }
            return "Unknown";
        }
        if (strcmp(name, "SliceCopy") == 0 && argc == 1) {
            const char *slice_type =
                transpiler_expr_infer_type_name(ctx, arg0);
            if (transpiler_type_name_is_slice(slice_type)) {
                const char *inner =
                    transpiler_infer_slot_inner_type_name(ctx, slice_type);
                if (inner == NULL || inner[0] == '\0')
                    return "Unknown";
                return transpiler_infer_arena_format_type_name(ctx, "Array",
                                                               inner);
            }
            return "Unknown";
        }
        if (op == TRANS_INFER_CALL_LIST_GET && argc >= 1) {
            const char *list_type = transpiler_expr_infer_type_name(ctx, arg0);
            if (transpiler_type_name_is_list(list_type))
                return transpiler_infer_slot_inner_type_name(ctx, list_type);
            return "Unknown";
        }
        if (pgy_codegen_call_name_is_claim_device_slot(name)) {
            if (ctx != NULL
                && ctx->active_type_hint != NULL
                && strncmp(ctx->active_type_hint, "DeviceSlot<", 11) == 0) {
                return ctx->active_type_hint;
            }
            return "Unknown";
        }
        if (op == TRANS_INFER_CALL_VIEW_READ && argc >= 1) {
            const char *slot_type =
                transpiler_expr_infer_type_name(ctx, arg0);
            const char *inner =
                transpiler_infer_slot_inner_type_name(ctx, slot_type);
            if (inner == NULL || inner[0] == '\0')
                return "Unknown";
            return transpiler_infer_arena_format_type_name(ctx, "ReadView",
                                                           inner);
        }
        if (op == TRANS_INFER_CALL_VIEW_WRITE && argc >= 1) {
            const char *slot_type =
                transpiler_expr_infer_type_name(ctx, arg0);
            const char *inner =
                transpiler_infer_slot_inner_type_name(ctx, slot_type);
            if (inner == NULL || inner[0] == '\0')
                return "Unknown";
            return transpiler_infer_arena_format_type_name(ctx, "WriteView",
                                                           inner);
        }
        if (pgy_codegen_call_name_is_read(name) && argc >= 1) {
            const char *slot_type =
                transpiler_expr_infer_type_name(ctx, arg0);
            if (pgy_codegen_type_name_is_slot_family(slot_type)) {
                const char *inner =
                    transpiler_infer_slot_inner_type_name(ctx, slot_type);
                return (inner != NULL && inner[0] != '\0') ? inner : "Unknown";
            }
        }
        if ((pgy_codegen_call_name_is_write(name)
             || pgy_codegen_call_name_is_release(name))
            && argc >= 1) {
            const char *slot_type =
                transpiler_expr_infer_type_name(ctx, arg0);
            if (pgy_codegen_type_name_is_slot_family(slot_type))
                return "Void";
        }
        if (op == TRANS_INFER_CALL_DEVICE_READ && argc >= 1) {
            const char *slot_type =
                transpiler_expr_infer_type_name(ctx, arg0);
            if (strncmp(slot_type, "DeviceSlot<", 11) == 0) {
                const char *inner =
                    transpiler_infer_slot_inner_type_name(ctx, slot_type);
                return (inner != NULL && inner[0] != '\0') ? inner : "Unknown";
            }
        }
        if (op == TRANS_INFER_CALL_SUBMIT_DEVICE_READ && argc >= 1) {
            const char *slot_type =
                transpiler_expr_infer_type_name(ctx, arg0);
            if (strncmp(slot_type, "DeviceSlot<", 11) == 0) {
                const char *inner =
                    transpiler_infer_slot_inner_type_name(ctx, slot_type);
                if (inner == NULL || inner[0] == '\0')
                    return "Unknown";
                return transpiler_infer_arena_format_type_name(
                    ctx, "RemoteFuture", inner);
            }
            return "Unknown";
        }
        if (transpiler_infer_call_returns_channel_option(op) && argc >= 1) {
            if (transpiler_infer_call_returns_channel_status(op)) {
                return "Option<Bool>";
            } else {
                char inner_buf[128];
                const char *inner = inner_buf;
                (void)channel_inner_type_name_copy(ctx, arg0, inner_buf,
                                                   sizeof(inner_buf));
                if (inner == NULL || inner[0] == '\0')
                    return "Unknown";
                return transpiler_infer_arena_format_type_name(ctx, "Option",
                                                               inner);
            }
        }
        if (op == TRANS_INFER_CALL_SOME && argc == 1) {
            const char *inner = transpiler_expr_infer_type_name(ctx, arg0);
            char inner_buf[128];
            if (inner == NULL || inner[0] == '\0'
                || strcmp(inner, "Unknown") == 0) {
                if (transpiler_contextual_option_inner_type_copy(ctx,
                        inner_buf, sizeof(inner_buf))) {
                    inner = inner_buf;
                }
            }
            if (inner == NULL || inner[0] == '\0')
                inner = "Unknown";
            return transpiler_infer_arena_format_type_name(ctx, "Option",
                                                           inner);
        }
        if (op == TRANS_INFER_CALL_NONE_CTOR) {
            char inner_buf[128];
            if (transpiler_contextual_option_inner_type_copy(ctx,
                    inner_buf, sizeof(inner_buf))) {
                return transpiler_infer_arena_format_type_name(ctx, "Option",
                                                               inner_buf);
            }
            return "Unknown";
        }
        if ((op == TRANS_INFER_CALL_IS_SOME
             || op == TRANS_INFER_CALL_IS_NONE)
            && argc == 1) {
            return "Bool";
        }
        simple_type = pgy_builtin_simple_return_type(name);
        if (simple_type != NULL)
            return simple_type;
        if (op == TRANS_INFER_CALL_UNWRAP_OPTION && argc == 1) {
            const char *opt_type = transpiler_expr_infer_type_name(ctx, arg0);
            if (transpiler_type_name_is_option(opt_type)) {
                char inner_buf[128];
                if (slot_inner_type_name_copy(opt_type, inner_buf,
                                              sizeof(inner_buf))) {
                    return transpiler_infer_arena_copy_type_name(ctx,
                                                                 inner_buf);
                }
            }
        }
        if (op == TRANS_INFER_CALL_TO_TOBJECT && argc >= 1
            && arg0 != NULL
            && arg0->type == AST_IDENTIFIER
            && ast_identifier_name(arg0) != NULL) {
            return ast_identifier_name(arg0);
        }
        if (op == TRANS_INFER_CALL_TO_OBJECT && argc >= 1
            && arg0 != NULL
            && arg0->type == AST_IDENTIFIER
            && ast_identifier_name(arg0) != NULL) {
            return ast_identifier_name(arg0);
        }
        /* Semantic resolved this bare call to no declared callable, so it
         * is not an implicit-self method call even inside a host body: an
         * enum variant constructor, an intent or an extern function. Only
         * a declared call above reads the host's method rows. The type
         * checker names the value of an Unwrap or UnwrapOr on the call. */
        const char *checked = ast_call_semantic_value_type_name(expr);
        return checked != NULL && checked[0] != '\0' ? checked : "Unknown";
    }

    return "Unknown";
}
