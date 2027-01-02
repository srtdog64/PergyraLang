#ifdef PGY_LLVM_ENABLED

#include "llvm_member_call_internal.h"

#include <stdio.h>
#include <string.h>

#include "../codegen_subject_argument_policy.h"
#include "llvm_expr_boundary_projection_helpers.h"
#include "llvm_inventory_host_methods.h"
#include "llvm_inventory_internal.h"
#include "llvm_mir_store_coercion.h"

LLVMValueRef
llvm_member_call_error_recovery(LLVMGenCtx *ctx, ASTNode *node,
                                const char *class_name,
                                const char *method_name,
                                const char *message)
{
    if (ctx != NULL && !ctx->has_error) {
        llvm_set_error_at_with_hints(ctx, node,
            PGY_CODE_LLVM_TYPE_UNSUPPORTED,
            PGY_CAUSE_LLVM_TYPE_UNSUPPORTED,
            PGY_FIX_INSPECT_MIR_INVENTORY,
            "LLVM member call %s.%s %s",
            class_name != NULL ? class_name : "<unknown>",
            method_name != NULL ? method_name : "<unknown>",
            message != NULL ? message : "failed to lower");
    }
    return NULL;
}

LLVMValueRef *
llvm_member_call_alloc_args(LLVMGenCtx *ctx, ASTNode *node,
                            const char *class_name,
                            const char *method_name,
                            size_t argc)
{
    LLVMValueRef *args = pgy_arena_calloc(&ctx->scratch,
                                          (argc + 1) * sizeof(LLVMValueRef));
    if (args == NULL) {
        llvm_member_call_error_recovery(ctx, node, class_name, method_name,
            "could not allocate argument storage");
    }
    return args;
}

bool
llvm_member_call_store_arg(LLVMGenCtx *ctx, ASTNode *node,
                           const char *class_name,
                           const char *method_name,
                           LLVMValueRef *args,
                           size_t index,
                           LLVMValueRef value)
{
    if (value != NULL) {
        args[index + 1] = value;
        return true;
    }
    llvm_member_call_error_recovery(ctx, node, class_name, method_name,
        "could not lower an argument");
    return false;
}

/* A method argument lowers against its MIR parameter type, as on the C
 * backend, so an empty collection literal takes the declared type. */
LLVMValueRef
llvm_member_call_emit_arg(LLVMGenCtx *ctx,
                          const MIRDeclMethod *method_meta,
                          size_t logical_index,
                          ASTNode *arg_node)
{
    const char *saved_expected_type_name = ctx->expected_type_name;
    const char *param_type_name = NULL;
    size_t logical_idx = 0;
    size_t param_count = method_meta != NULL
        ? llvm_mir_decl_method_param_count(method_meta) : 0;
    LLVMValueRef value;

    for (size_t pk = 0; pk < param_count; pk++) {
        FuncParam *p = llvm_mir_decl_method_param(method_meta, pk);
        if (p == NULL || p->name == NULL
            || (p->type == NULL && strcmp(p->name, "self") == 0))
            continue;
        if (logical_idx++ == logical_index) {
            param_type_name =
                llvm_mir_decl_method_param_type_name(method_meta, pk);
            break;
        }
    }
    if (param_type_name != NULL)
        ctx->expected_type_name = param_type_name;
    value = llvm_emit_expression(arg_node, ctx);
    ctx->expected_type_name = saved_expected_type_name;
    if (value != NULL && param_type_name != NULL)
        value = llvm_mir_coerce_value_for_store(ctx, value,
            pergyra_type_to_llvm(ctx, param_type_name));
    if (ctx->has_error)
        return NULL;
    return value;
}

LLVMValueRef
llvm_member_call_adjust_pointer_self_arg(LLVMGenCtx *ctx,
                                         const MIRDeclMethod *method_meta,
                                         ASTNode *method_decl,
                                         const char *class_name,
                                         const char *method_name,
                                         size_t logical_index,
                                         ASTNode *arg_node,
                                         LLVMValueRef arg_val)
{
    size_t logical_idx = 0;
    /* MIR-only: member-call param shape is owned by MIR metadata; the non-MIR
     * AST method-decl fallback is retired (production always has MIR). */
    bool allow_ast_compat = false;

    if (method_meta == NULL
        && (!allow_ast_compat
            || method_decl == NULL
            || method_decl->type != AST_FUNC_DECL))
        return arg_val;
    if (!llvm_mir_decl_method_metadata_complete_for(ctx,
            method_meta,
            class_name,
            method_name,
            LLVM_MIR_DECL_METHOD_REQUIRE_PARAM_TYPE_NAMES,
            NULL,
            "MIR-only LLVM path missing member-call parameter type-name metadata for '%s.%s'")) {
        return NULL;
    }

    size_t method_param_count = method_meta != NULL
        ? llvm_mir_decl_method_param_count(method_meta)
        : (allow_ast_compat ? ast_func_param_count(method_decl) : 0);

    for (size_t pk = 0; pk < method_param_count; pk++) {
        FuncParam *p = method_meta != NULL
            ? llvm_mir_decl_method_param(method_meta, pk)
            : (allow_ast_compat ? ast_func_param(method_decl, pk) : NULL);
        const char *ptn = NULL;
        LLVMClassTypeEntry *param_cls = NULL;

        if (p == NULL || p->name == NULL)
            continue;
        if (p->type == NULL && strcmp(p->name, "self") == 0)
            continue;
        if (logical_idx != logical_index) {
            logical_idx++;
            continue;
        }

        ptn = method_meta != NULL
            ? llvm_mir_decl_method_param_type_name(method_meta, pk)
            : NULL;
        if (allow_ast_compat
            && ptn == NULL && p->type != NULL && p->type->type == AST_TYPE)
            ptn = ast_type_name(p->type);
        param_cls = ptn != NULL ? llvm_lookup_class(ctx, ptn) : NULL;
        if (param_cls != NULL && param_cls->is_pointer_self_host
            && arg_node != NULL) {
            /* A subject parameter takes the participant's address. */
            LLVMValueRef address =
                llvm_subject_argument_address(ctx, arg_node, param_cls);
            if (address == NULL && !ctx->has_error && arg_val != NULL
                && LLVMTypeOf(arg_val) == param_cls->struct_type
                && pgy_codegen_is_subject_constructor(
                    llvm_active_mir_identity(ctx), arg_node))
                address = llvm_new_object_address(ctx, arg_node, arg_val, param_cls->struct_type);
            if (address == NULL && !ctx->has_error) {
                llvm_set_error_at_with_hints(ctx, arg_node,
                    PGY_CODE_LLVM_TYPE_UNSUPPORTED,
                    PGY_CAUSE_LLVM_TYPE_UNSUPPORTED,
                    PGY_FIX_BIND_TO_NAMED_VARIABLE_BEFORE_MOVE,
                    "LLVM subject argument %zu for '%s.%s' requires addressable storage",
                    logical_index + 1,
                    class_name != NULL ? class_name : "(anonymous)",
                    method_name != NULL ? method_name : "(anonymous)");
            }
            return address;
        }
        /* An inout parameter takes the caller's storage. */
        LLVMVarEntry storage;
        if (p->mode == PARAM_MODE_MUT_REF && arg_node != NULL
            && arg_node->type == AST_IDENTIFIER
            && llvm_scope_lookup_snapshot(ctx,
                ast_identifier_name(arg_node), &storage))
            return storage.alloca;
        break;
    }

    return arg_val;
}

char *
llvm_member_call_mangle_method_name(LLVMGenCtx *ctx, ASTNode *node,
                                    const char *class_name,
                                    const char *method_name)
{
    size_t class_len;
    size_t method_len;
    size_t fn_len;
    char *full_name;

    if (class_name == NULL || method_name == NULL) {
        llvm_member_call_error_recovery(ctx, node, class_name, method_name,
            "requires a concrete receiver and method name");
        return NULL;
    }

    class_len = strlen(class_name);
    method_len = strlen(method_name);
    if (method_len > ((size_t)-1) - class_len - 2) {
        llvm_member_call_error_recovery(ctx, node, class_name, method_name,
            "method name is too large");
        return NULL;
    }

    fn_len = class_len + method_len + 2;
    full_name = pgy_arena_alloc(&ctx->scratch, fn_len);
    if (full_name == NULL) {
        llvm_member_call_error_recovery(ctx, node, class_name, method_name,
            "could not allocate method name");
        return NULL;
    }
    snprintf(full_name, fn_len, "%s_%s", class_name, method_name);
    return full_name;
}

#endif
