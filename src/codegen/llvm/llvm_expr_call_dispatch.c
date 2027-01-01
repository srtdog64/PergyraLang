#ifdef PGY_LLVM_ENABLED
#include "llvm_string_result.h"
#include "../../compiler/mir/mir_string_result.h"
#include "llvm_expr_call_dispatch.h"
#include "../codegen_place_order.h"
#include "../codegen_subject_argument_policy.h"
#include "llvm_inventory_internal.h"
#include "llvm_expr_call_builtin_families.h"
#include "llvm_expr_array_calls.h"
#include "llvm_expr_clone_value.h"
#include "llvm_expr_allocator_calls.h"
#include "llvm_expr_boundary_projection_helpers.h"
#include "llvm_expr_call_inline_policy.h"
#include "llvm_expr_call_intent_policy.h"
#include "llvm_expr_call_collections_extended.h"
#include "llvm_expr_collection_base_calls.h"
#include "llvm_expr_call_variable.h"
#include "llvm_expr_constructor_calls.h"
#include "llvm_expr_domain_query_calls.h"
#include "llvm_expr_event_calls.h"
#include "llvm_expr_intent_observability_calls.h"
#include "llvm_expr_log_calls.h"
#include "expression/math_calls.h"
#include "llvm_expr_member_lvalue.h"
#include "llvm_expr_projection_path_helpers.h"
#include "llvm_expr_rc_calls.h"
#include "llvm_expr_result_option_calls.h"
#include "llvm_expr_scalar_core.h"
#include "llvm_expr_slot_device_calls.h"
#include "llvm_expr_spawn_call_helpers.h"
#include "llvm_expr_stdlib_scalar_io_calls.h"
#include "llvm_expr_task_channel_calls.h"
#include "llvm_expr_text_builder_calls.h"
#include "llvm_ordered_operand.h"
#include "llvm_mir_signature.h"
#include "llvm_mir_store_coercion.h"
#include "llvm_intent_internal.h"
#include "llvm_internal_api.h"
#include "llvm_inventory_decl_lookup.h"
#include "llvm_inventory_host_methods.h"
#include "llvm_member_call_emit.h"
#include "../../compiler/mir/mir_decl_headers.h"
#include "../../parser/ast_api.h"

/* C splits a struct over registers or copies it to memory by rules each
 * target sets; a first-class LLVM aggregate follows none of them, so a host
 * would read other registers than the call filled. */
static bool
llvm_extern_call_passes_aggregate(LLVMValueRef fn)
{
    if (fn == NULL)
        return false;
    if (LLVMGetTypeKind(LLVMGetReturnType(LLVMGlobalGetValueType(fn)))
            == LLVMStructTypeKind)
        return true;
    for (unsigned i = 0; i < LLVMCountParams(fn); i++) {
        if (LLVMGetTypeKind(LLVMTypeOf(LLVMGetParam(fn, i)))
                == LLVMStructTypeKind)
            return true;
    }
    return false;
}

/* A container builtin that reaches a place inside an array: the indexes, then
 * the other arguments, then the call, which addresses the place again. */
static LLVMValueRef
llvm_emit_ordered_storage_call(ASTNode *node, LLVMGenCtx *ctx,
                               const char *callee_name, bool *handled)
{
    ASTNode *place = codegen_storage_call_place(node);
    size_t argc = ast_call_arg_count(node);
    size_t capacity = argc + codegen_place_indexed_parts(place, NULL, 0);
    LLVMOrderedOperands frame = {
        ctx->ordered_operands, calloc(capacity, sizeof(*frame.nodes)),
        calloc(capacity, sizeof(*frame.values)), 0
    };
    bool bound = frame.nodes != NULL && frame.values != NULL
        && llvm_bind_place_indexes(&frame, place, ctx);
    LLVMValueRef result = NULL;

    for (size_t i = 1; bound && i < argc; i++) {
        ASTNode *arg = codegen_call_operand(ast_call_argument(node, i));
        LLVMValueRef value;

        if (codegen_call_operand_is_literal(arg))
            continue;
        value = llvm_emit_expression(arg, ctx);
        bound = value != NULL;
        if (bound) {
            frame.nodes[frame.count] = arg;
            frame.values[frame.count++] = value;
        }
    }
    if (bound) {
        ctx->ordered_operands = &frame;
        result = llvm_emit_builtin_family_call(node, ctx, callee_name, argc,
            handled);
        ctx->ordered_operands = frame.outer;
    } else {
        *handled = true;
        result = llvm_call_error_recovery(ctx, node,
            "LLVM container call could not lower its place or arguments");
    }
    free(frame.nodes);
    free(frame.values);
    return result;
}

LLVMValueRef
llvm_emit_call(ASTNode *node, LLVMGenCtx *ctx)
{
    ASTNode *callee_node = ast_call_callee(node);
    size_t argc = ast_call_arg_count(node);
    ASTNode **call_args = ast_call_arguments(node, NULL);

    if (callee_node == NULL)
        return llvm_call_error_recovery(ctx, node,
            "LLVM call expression requires a callee");

    if (callee_node->type == AST_MEMBER_ACCESS)
        return llvm_emit_member_call(node, ctx);

    const char *callee_name = NULL;
    if (callee_node->type == AST_IDENTIFIER)
        callee_name = ast_identifier_name(callee_node);

    if (callee_name == NULL)
        return llvm_call_error_recovery(ctx, node,
            "LLVM call expression requires an identifier or member callee");

    /* A local value owns the target even when its name is a builtin or a
     * global function. Missing callable facts must not reopen that route. */
    if (ast_call_semantic_callee_value_binding_id(node) != 0)
        return llvm_emit_callable_variable_call(node, ctx, callee_name);
    /* A selected event has an invocation ABI, not the ordinary callable
     * ABI. Both routes must be chosen by the same declaration identity. */
    if (ast_call_semantic_callee_declared_callable(node)) {
        LLVMValueRef event_call = NULL;
        if (ast_call_semantic_callee_decl_id(node) == 0
            || ast_call_semantic_callee_is_stdlib(node))
            return llvm_call_error_recovery(ctx, node,
                "LLVM declared call has conflicting target identity");
        if (llvm_emit_event_invocation_call(node, ctx, callee_name,
                &event_call))
            return ctx->has_error ? NULL : event_call;
        goto emit_declared_callable;
    }
    if (ast_call_semantic_callee_decl_id(node) != 0) {
        LLVMValueRef selected_constructor =
            llvm_emit_constructor_call(node, ctx, callee_name);
        if (selected_constructor != NULL || ctx->has_error)
            return selected_constructor;
        return llvm_call_error_recovery(ctx, node,
            "LLVM selected source call is not an admitted constructor");
    }

    bool builtin_family = false;
    LLVMValueRef builtin_value = codegen_storage_call_place(node) != NULL
        ? llvm_emit_ordered_storage_call(node, ctx, callee_name,
            &builtin_family)
        : llvm_emit_builtin_family_call(
            node, ctx, callee_name, argc, &builtin_family);
    if (builtin_family)
        return builtin_value;
emit_declared_callable:;
    /* The checker resolved this spelling to a stdlib runtime operation: no
     * declaration and no local value own it, and no builtin route above
     * claimed it. Its runtime declaration is resolved by name below; any
     * other call needs its selected declaration. */
    bool stdlib_runtime_call = !ast_call_semantic_callee_declared_callable(node)
        && ast_call_semantic_callee_is_stdlib(node)
        && ast_call_semantic_callee_decl_id(node) == 0;
    LLVMSelectedCall selected = {LLVM_SELECTED_CALL_INVALID, NULL, NULL};
    if (!stdlib_runtime_call)
        selected = llvm_selected_source_callable(ctx, node, callee_name);
    ASTNode *callable_decl = selected.decl;
    if (!stdlib_runtime_call
        && (selected.kind == LLVM_SELECTED_CALL_INVALID
            || selected.kind == LLVM_SELECTED_CALL_EVENT))
        return llvm_call_error_recovery(ctx, node,
            "LLVM declared call has no matching selected declaration");
    if (selected.kind == LLVM_SELECTED_CALL_HOST_METHOD) {
        LLVMValueRef hosted_call =
            llvm_emit_hosted_self_call(node, ctx, callee_name);
        if (ctx->has_error)
            return NULL;
        if (hosted_call != NULL)
            return hosted_call;
        return llvm_call_error_recovery(ctx, node,
            "LLVM selected hosted call could not be emitted");
    }

    ASTNode *decl = callable_decl != NULL
        && callable_decl->type == AST_FUNC_DECL ? callable_decl : NULL;
    ASTNode *intent_decl = callable_decl != NULL
        && callable_decl->type == AST_INTENT_DECL ? callable_decl : NULL;
    unsigned emitted_argc = 0;
    LLVMValueRef *args = NULL;
    LLVMFuncEntry *predeclared_func = NULL;
    LLVMValueRef predeclared_value = NULL;
    const MIRRoutine *bound_generic_routine = NULL;
    const MIRRoutine *intent_routine = NULL;
    IntentBindingMetadataView binding_metadata = {0};
    size_t mir_binding_count = 0;
    size_t intent_step_count = 0;
    bool decl_is_generic_func = false;
    bool decl_is_extern_func = false;
    bool mir_requires_routine = false;
    bool mir_only_intent = false;
    LLVMValueRef result = NULL;

    if (decl != NULL) {
        decl_is_extern_func = llvm_decl_is_extern_function(ctx, decl);
        decl_is_generic_func =
                llvm_mir_or_ast_function_is_generic(
                llvm_active_has_mir(ctx) && !decl_is_extern_func
                    ? llvm_active_function_routine_by_name(ctx, callee_name)
                    : NULL,
                decl);
    }

    if (intent_decl != NULL) {
        intent_step_count = ast_intent_decl_step_count(intent_decl);
        mir_requires_routine = llvm_active_has_mir(ctx) && intent_step_count > 0;
        intent_routine = llvm_find_mir_intent_routine(ctx, intent_decl);
        if (mir_requires_routine && intent_routine == NULL) {
            llvm_set_mir_inventory_missing(ctx,
                "MIR-only LLVM path missing intent routine for call target '%s'",
                callee_name != NULL ? callee_name : "(anonymous-intent)");
            goto cleanup;
        }
        mir_only_intent = intent_routine != NULL;
        if (intent_routine != NULL) {
            mir_binding_count = llvm_collect_mir_intent_bindings(
                intent_routine, ctx, &binding_metadata);
        }
        if (mir_only_intent) {
            for (size_t i = 0; i < mir_binding_count; i++) {
                if (!intent_binding_metadata_view_has_complete_row(
                        &binding_metadata, i)) {
                    llvm_set_mir_inventory_missing(ctx,
                        "MIR-only LLVM path has incomplete ordered intent binding metadata for call target '%s'",
                        callee_name != NULL ? callee_name : "(anonymous-intent)");
                    goto cleanup;
                }
                if (!intent_binding_metadata_kind_is_supported(
                        intent_binding_metadata_view_kind_at(
                            &binding_metadata, i))) {
                    llvm_set_mir_inventory_missing(ctx,
                        "MIR-only LLVM path has invalid ordered intent binding metadata for call target '%s'",
                        callee_name != NULL ? callee_name : "(anonymous-intent)");
                    goto cleanup;
                }
            }
            if (argc != mir_binding_count) {
                llvm_set_error_at_with_hints(ctx, node,
                    PGY_CODE_LLVM_TYPE_UNSUPPORTED,
                    PGY_CAUSE_LLVM_TYPE_UNSUPPORTED,
                    PGY_FIX_ALIGN_ARG_TYPE,
                    "LLVM MIR-backed intent call '%s' expects %zu argument(s), got %zu",
                    callee_name != NULL ? callee_name : "(anonymous-intent)",
                    mir_binding_count,
                    argc);
                goto cleanup;
            }
        }
    }

    predeclared_func = intent_decl != NULL
        ? llvm_lookup_intent_function(ctx, callee_name)
        : llvm_resolve_callee_entry(ctx, node, callee_name,
            &bound_generic_routine);
    if (ctx->has_error) goto cleanup;
    if (predeclared_func != NULL) predeclared_value = predeclared_func->fn;
    /* `Class_Method(value, ..)`: the method's own parameters type the call. */
    const MIRRoutine *called_routine = bound_generic_routine != NULL
        ? bound_generic_routine : selected.alias;
    if (decl != NULL || called_routine != NULL)
        args = llvm_build_boundary_call_args(ctx, decl, called_routine, call_args,
            argc, NULL, &emitted_argc);
    if (args == NULL && (decl != NULL || called_routine != NULL) && ctx->has_error) {
        result = llvm_call_error_recovery(ctx, node,
            "LLVM boundary call argument lowering failed");
        goto cleanup;
    }
    if (args == NULL && intent_decl != NULL) {
        args = pgy_arena_calloc(&ctx->scratch,
            (argc > 0 ? argc : 1) * sizeof(LLVMValueRef));
        if (args != NULL) {
            for (size_t i = 0; i < argc; i++) {
                const char *type_name = NULL;
                bool participant_binding = false;
                bool fresh_subject = false;
                bool pointer_self = false;
                ASTNode *arg_node = ast_call_argument(node, i);

                {
                    size_t binding_count = 0;
                    ASTNode *binding = NULL;

                    if (mir_only_intent) {
                        if (i >= mir_binding_count) {
                            llvm_set_mir_inventory_missing(ctx,
                                "MIR-only LLVM path missing ordered intent binding metadata for call target '%s'",
                                callee_name != NULL ? callee_name : "(anonymous-intent)");
                            goto cleanup;
                        }
                        if (intent_binding_metadata_view_row_is_kind(
                                &binding_metadata, i, "participant")) {
                            participant_binding = true;
                            type_name = intent_binding_metadata_view_type_at(
                                &binding_metadata, i);
                        } else if (intent_binding_metadata_view_row_is_kind(
                                       &binding_metadata, i, "value")) {
                            type_name = intent_binding_metadata_view_type_at(
                                &binding_metadata, i);
                        } else {
                            llvm_set_mir_inventory_missing(ctx,
                                "MIR-only LLVM path has invalid ordered intent binding metadata for call target '%s'",
                                callee_name != NULL ? callee_name : "(anonymous-intent)");
                            goto cleanup;
                        }
                    } else {
                        binding = llvm_non_mir_intent_call_binding_at(
                            intent_decl, i, &binding_count);
                    }
                    if (!mir_only_intent && i < binding_count) {
                        ASTNode *binding_type = NULL;
                        if (binding != NULL && binding->type == AST_INTENT_INVOLVES) {
                            participant_binding = true;
                            if (ast_intent_involves_subject_type(binding) != NULL
                                && ast_intent_involves_subject_type(binding)->type == AST_TYPE) {
                                binding_type = ast_intent_involves_subject_type(binding);
                                type_name = ast_type_name(binding_type);
                            }
                        }
                        /* Row 607: intent VALUE type is MIR-carrier-owned; the
                           non-MIR AST value fallback is retired. */
                        (void) binding_type;
                    }
                }
                /* Ordered binding kind owns the call ABI. Nominal pointer-self
                 * policy may refine participant addressing, but a value row
                 * remains by-value even when its type is a data-bearing enum. */
                if (participant_binding) {
                    pointer_self =
                        llvm_type_name_uses_pointer_self(ctx, type_name);
                    if (!pointer_self && type_name != NULL) {
                        ASTNode *host_decl =
                            llvm_find_host_decl_in_active_inventory(ctx,
                                type_name);
                        if (host_decl != NULL
                            && !(host_decl->type == AST_CLASS_DECL
                                 && ast_class_is_struct(host_decl))) {
                            pointer_self = true;
                        }
                    }
                }
                if (pointer_self) {
                    if (arg_node != NULL && arg_node->type == AST_IDENTIFIER) {
                        const char *arg_name = ast_identifier_name(arg_node);
                        LLVMVarEntry arg_var;
                        if (llvm_scope_lookup_snapshot(ctx, arg_name, &arg_var)) {
                            if (LLVMGetTypeKind(arg_var.type) == LLVMPointerTypeKind)
                                args[i] = LLVMBuildLoad2(ctx->builder, arg_var.type,
                                    arg_var.alloca, llvm_tmp_name(ctx));
                            else
                                args[i] = arg_var.alloca;
                        } else {
                            ASTNode *host_decl = llvm_current_host_decl(ctx);
                            const char *host_name = llvm_decl_node_name(host_decl);
                            LLVMClassTypeEntry *host_cls =
                                host_name != NULL ? llvm_lookup_class(ctx, host_name) : NULL;
                            if (host_cls != NULL) {
                                int field_idx = llvm_class_field_index(host_cls, arg_name);
                                if (field_idx >= 0) {
                                    LLVMValueRef base_ptr = llvm_current_self_base_ptr(ctx, host_cls);
                                    if (base_ptr != NULL) {
                                        args[i] = LLVMBuildStructGEP2(ctx->builder,
                                            host_cls->struct_type, base_ptr,
                                            (unsigned)field_idx, llvm_tmp_name(ctx));
                                    }
                                }
                            }
                        }
                    } else if (arg_node != NULL && arg_node->type == AST_MEMBER_ACCESS) {
                        args[i] = llvm_emit_member_lvalue_ptr(arg_node, ctx, NULL);
                    }
                    /* Constructors have no existing address. A call through
                     * a value binding must never manufacture one by copying. */
                    fresh_subject = args[i] == NULL && type_name != NULL
                        && pgy_codegen_is_subject_constructor(
                            llvm_active_mir_identity(ctx), arg_node);
                    if (args[i] == NULL && !fresh_subject
                        && !llvm_intent_call_arg_can_take_subject_address(
                            arg_node)) {
                        llvm_set_error_at_with_hints(ctx, arg_node,
                            PGY_CODE_LLVM_TYPE_UNSUPPORTED,
                            PGY_CAUSE_LLVM_TYPE_UNSUPPORTED,
                            PGY_FIX_BIND_TO_NAMED_VARIABLE_BEFORE_MOVE,
                            "LLVM intent subject argument %zu for '%s' requires addressable storage",
                            i + 1, callee_name != NULL ? callee_name : "<intent>");
                        goto cleanup;
                    }
                }
                if (args[i] == NULL) {
                    LLVMTypeRef arg_type = llvm_stmt_infer_expr_type(ctx,
                        arg_node);
                    if (ctx->has_error)
                        goto cleanup;
                    if (arg_type == ctx->type_void) {
                        llvm_set_error_at_with_hints(ctx, arg_node,
                            PGY_CODE_LLVM_TYPE_UNSUPPORTED,
                            PGY_CAUSE_LLVM_TYPE_UNSUPPORTED,
                            PGY_FIX_ALIGN_ARG_TYPE,
                            "LLVM intent call '%s' cannot consume a Void expression as argument %zu",
                            callee_name != NULL ? callee_name : "<intent>",
                            i + 1);
                        goto cleanup;
                    }
                    args[i] = llvm_emit_expression(arg_node, ctx);
                    if (fresh_subject) {
                        args[i] = llvm_materialize_call_argument(ctx, args[i],
                            pergyra_type_to_llvm(ctx, type_name));
                    } else if (!participant_binding && type_name != NULL) {
                        LLVMTypeRef parameter_type = pergyra_type_to_llvm(ctx,
                            type_name);
                        args[i] = llvm_mir_coerce_value_for_store(ctx, args[i],
                            parameter_type);
                        if (ctx->has_error)
                            goto cleanup;
                        if (args[i] != NULL && (parameter_type == NULL
                                || LLVMTypeOf(args[i]) != parameter_type)) {
                            result = llvm_call_error_recovery(ctx, node,
                                "LLVM intent value argument does not match its admitted ABI");
                            goto cleanup;
                        }
                    }
                }
                if (args[i] == NULL) {
                    result = llvm_call_arg_error_recovery(ctx, node,
                        callee_name, i);
                    goto cleanup;
                }
            }
            emitted_argc = (unsigned)argc;
        }
    }
    if (args == NULL) {
        if (!llvm_materialize_declared_call_args(node, ctx, callee_name,
                argc, predeclared_value, &args, &result))
            goto cleanup;
        emitted_argc = (unsigned)argc;
    }

    const MIRRoutine *callee_routine = NULL;
    LLVMFuncEntry *func = predeclared_value != NULL
        ? llvm_lookup_function(ctx, LLVMGetValueName(predeclared_value))
        : (intent_decl != NULL
            ? llvm_lookup_intent_function(ctx, callee_name)
            : llvm_lookup_function(ctx, callee_name));
    if (func == NULL && decl != NULL && decl->type == AST_FUNC_DECL) {
        if (llvm_active_has_mir(ctx)
            && !decl_is_generic_func
            && !decl_is_extern_func) {
            callee_routine =
                llvm_active_function_routine_by_name(ctx, callee_name);
            if (callee_routine == NULL) {
                llvm_set_mir_inventory_missing(ctx,
                    "MIR-only LLVM path missing user-call routine for '%s'",
                    callee_name != NULL ? callee_name : "(anonymous-function)");
                goto cleanup;
            }
            if (!llvm_mir_routine_signature_metadata_complete(ctx,
                    callee_routine, decl,
                    "MIR-only LLVM path missing user-call signature metadata for '%s'",
                    "MIR-only LLVM path missing user-call return type-name metadata for '%s'",
                    "MIR-only LLVM path missing user-call parameter type-name metadata for '%s'")) {
                goto cleanup;
            }
        }
        if (callee_routine != NULL)
            llvm_forward_declare_func_from_mir(callee_routine, decl, ctx);
        else
            llvm_forward_declare_func(decl, ctx);
        if (ctx->has_error)
            goto cleanup;
        func = llvm_lookup_function(ctx, callee_name);
        if (func == NULL && callee_routine != NULL) {
            llvm_set_mir_inventory_missing(ctx,
                "MIR-only LLVM path missing registered function call target '%s'",
                callee_name != NULL ? callee_name : "(anonymous-function)");
            goto cleanup;
        }
    }
    if (decl_is_extern_func
        && llvm_extern_call_passes_aggregate(func != NULL ? func->fn : NULL)) {
        llvm_set_error_at_with_hints(ctx, node,
            PGY_CODE_LLVM_TYPE_UNSUPPORTED,
            PGY_CAUSE_LLVM_TYPE_UNSUPPORTED,
            PGY_FIX_ALIGN_ARG_TYPE,
            "extern member '%s' takes or returns a record or a collection by value; the LLVM backend does not follow the C calling convention for it, so pass its fields or compile with --backend=c",
            callee_name != NULL ? callee_name : "(anonymous)");
        goto cleanup;
    }
    if (func == NULL && intent_decl != NULL) {
        LLVMTypeRef *param_types = NULL;
        LLVMTypeRef fn_type;
        LLVMValueRef fn;
        size_t forward_param_count = 0;

        if (mir_only_intent) {
            forward_param_count = mir_binding_count;
        } else {
            (void)llvm_non_mir_intent_call_binding_at(intent_decl, 0,
                &forward_param_count);
        }
        if (forward_param_count > 0) {
            param_types = pgy_arena_calloc(&ctx->scratch,
                forward_param_count * sizeof(LLVMTypeRef));
            if (param_types == NULL) {
                result = llvm_call_error_recovery(ctx, node,
                    "LLVM intent forward declaration parameter allocation failed");
                goto cleanup;
            }
            for (size_t i = 0; i < forward_param_count; i++) {
                LLVMTypeRef pt = NULL;
                ASTNode *binding = mir_only_intent
                    ? NULL
                    : llvm_non_mir_intent_call_binding_at(intent_decl, i,
                        NULL);
                const char *type_name = NULL;
                ASTNode *binding_type = NULL;

                if (mir_only_intent) {
                    if (!intent_binding_metadata_view_has_complete_row(
                            &binding_metadata, i)) {
                        llvm_set_mir_inventory_missing(ctx,
                            "MIR-only LLVM path missing ordered intent binding metadata for call target '%s'",
                            callee_name != NULL ? callee_name : "(anonymous-intent)");
                        goto cleanup;
                    }
                    type_name = intent_binding_metadata_view_type_at(
                        &binding_metadata, i);
                    pt = pergyra_type_to_llvm(ctx, type_name);
                    if (ctx->has_error || pt == NULL) {
                        result = llvm_call_error_recovery(ctx, node,
                            "LLVM intent forward declaration could not lower ordered binding type");
                        goto cleanup;
                    }
                    if (intent_binding_metadata_view_row_is_kind(
                            &binding_metadata, i, "participant")) {
                        if (llvm_type_name_uses_pointer_self(ctx, type_name))
                            pt = LLVMPointerType(pt, 0);
                        else if (type_name != NULL) {
                            ASTNode *host_decl =
                                llvm_find_host_decl_in_active_inventory(
                                    ctx, type_name);
                            if (host_decl != NULL
                                && !(host_decl->type == AST_CLASS_DECL
                                     && ast_class_is_struct(host_decl))) {
                                pt = LLVMPointerType(pt, 0);
                            }
                        }
                    } else if (!intent_binding_metadata_kind_is_supported(
                                   intent_binding_metadata_view_kind_at(
                                       &binding_metadata, i))) {
                        llvm_set_mir_inventory_missing(ctx,
                            "MIR-only LLVM path has invalid ordered intent binding metadata for call target '%s'",
                            callee_name != NULL ? callee_name : "(anonymous-intent)");
                        goto cleanup;
                    }
                } else if (binding != NULL && binding->type == AST_INTENT_INVOLVES) {
                    if (ast_intent_involves_subject_type(binding) != NULL
                        && ast_intent_involves_subject_type(binding)->type == AST_TYPE) {
                        binding_type = ast_intent_involves_subject_type(binding);
                        type_name = ast_type_name(binding_type);
                        pt = ast_type_to_llvm(ctx, binding_type);
                    }
                    if (ctx->has_error || pt == NULL) {
                        result = llvm_call_error_recovery(ctx, node,
                            "LLVM intent forward declaration could not lower participant type");
                        goto cleanup;
                    }
                    if (llvm_type_name_uses_pointer_self(ctx, type_name)) {
                        pt = LLVMPointerType(pt, 0);
                    } else if (type_name != NULL) {
                        ASTNode *host_decl =
                            llvm_find_host_decl_in_active_inventory(
                                ctx, type_name);
                        if (host_decl != NULL
                            && !(host_decl->type == AST_CLASS_DECL
                                 && ast_class_is_struct(host_decl)))
                            pt = LLVMPointerType(pt, 0);
                    }
                }
                /* Row 607: intent VALUE type is MIR-carrier-owned; the non-MIR
                   AST value fallback is retired and fails closed below. */
                if (pt == NULL) {
                    result = llvm_call_error_recovery(ctx, node,
                        "LLVM intent forward declaration requires binding type metadata; silent i8ptr fallback is not allowed");
                    goto cleanup;
                }
                param_types[i] = pt;
            }
        }

        fn_type = LLVMFunctionType(ctx->type_i1, param_types,
            (unsigned)forward_param_count, 0);
        const char *symbol = llvm_intent_symbol_name(ctx, callee_name);
        if (symbol == NULL)
            goto cleanup;
        fn = LLVMAddFunction(ctx->module, symbol, fn_type);
        llvm_register_function(ctx, symbol, fn, fn_type, ctx->type_i1);
        func = llvm_lookup_function(ctx, symbol);
        if (func == NULL && mir_only_intent) {
            llvm_set_mir_inventory_missing(ctx,
                "MIR-only LLVM path missing registered intent call target '%s'",
                callee_name != NULL ? callee_name : "(anonymous-intent)");
            goto cleanup;
        }
    }
    if (func == NULL) {
        if (ctx != NULL && !ctx->has_error) {
            llvm_set_error_at_with_hints(ctx, node,
                PGY_CODE_LLVM_TYPE_UNSUPPORTED,
                PGY_CAUSE_SYMBOL_UNDEFINED,
                PGY_FIX_IMPORT_OR_DECLARE_SYMBOL,
                "LLVM call target '%s' is not declared in the backend function registry",
                callee_name != NULL ? callee_name : "<unknown>");
        }
        goto cleanup;
    }

    for (size_t i = 0; decl == NULL && called_routine == NULL && i < argc; i++) {
        ASTNode *arg_node = ast_call_argument(node, i);
        unsigned param_count = LLVMCountParams(func->fn);
        LLVMTypeRef param_ty = (i < param_count)
            ? LLVMTypeOf(LLVMGetParam(func->fn, (unsigned)i))
            : NULL;
        if (param_ty != NULL
            && LLVMGetTypeKind(param_ty) == LLVMPointerTypeKind) {
            if (arg_node->type == AST_IDENTIFIER) {
                const char *arg_name = ast_identifier_name(arg_node);
                LLVMVarEntry v;
                bool has_var = llvm_scope_lookup_snapshot(ctx, arg_name, &v);
                LLVMCallableVarEntry *callable_entry =
                    llvm_lookup_callable_entry(ctx, arg_name);
                if (has_var) {
                    if (callable_entry != NULL) {
                        LLVMTypeRef callable_sig =
                            llvm_function_signature_from_callable_entry(ctx, callable_entry);
                        if (ctx->has_error || callable_sig == NULL) {
                            result = llvm_call_error_recovery(ctx, node,
                                "LLVM callable argument could not lower callable signature");
                            goto cleanup;
                        }
                        LLVMTypeRef callable_ptr_ty =
                            LLVMPointerType(callable_sig, 0);
                        args[i] = LLVMBuildLoad2(ctx->builder, callable_ptr_ty,
                            v.alloca, llvm_tmp_name(ctx));
                    } else if (LLVMGetTypeKind(v.type) == LLVMPointerTypeKind) {
                        args[i] = LLVMBuildLoad2(ctx->builder, v.type,
                            v.alloca, llvm_tmp_name(ctx));
                    } else {
                        args[i] = v.alloca;
                    }
                }
            } else if (arg_node->type == AST_MEMBER_ACCESS) {
                args[i] = llvm_emit_member_lvalue_ptr(arg_node, ctx, NULL);
            }
            if (args[i] == NULL && arg_node->type == AST_CALL) {
                LLVMValueRef maybe_value = llvm_emit_expression(arg_node, ctx);
                if (maybe_value != NULL
                    && LLVMGetTypeKind(LLVMTypeOf(maybe_value)) == LLVMPointerTypeKind) {
                    args[i] = maybe_value;
                }
            }
        }
    }

    const MIRStringCall *receipt = mir_string_call_at(ctx->current_mir_instruction, node);
    if (func->ret_type == ctx->type_void) {
        LLVMBuildCall2(ctx->builder, func->fn_type, func->fn,
                       args, emitted_argc, "");
        result = llvm_void_expression_placeholder(ctx, node,
            "direct-call");
    } else if (receipt) {
        result = llvm_string_result_call(ctx, receipt, args, emitted_argc);
    } else {
        result = LLVMBuildCall2(ctx->builder, func->fn_type, func->fn,
                                args, emitted_argc, llvm_tmp_name(ctx));
    }

cleanup:
    intent_binding_metadata_view_dispose(&binding_metadata);
    return result;
}

#endif
