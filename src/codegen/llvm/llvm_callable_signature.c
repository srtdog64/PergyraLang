/*
 * Copyright (c) 2025 Pergyra Language Project
 * All rights reserved.
 * LLVM callable signature lowering.
 */

#ifdef PGY_LLVM_ENABLED

#include "llvm_expr_scalar_core.h"
#include "llvm_backend_type_map_internal.h"
#include "llvm_internal_api.h"
#include "../../parser/ast_api.h"

#include <limits.h>
#include <stdint.h>

static LLVMTypeRef
llvm_function_signature_from_event_type(LLVMGenCtx *ctx, ASTNode *type_node)
{
    size_t param_count;
    LLVMTypeRef *param_types = NULL;
    LLVMTypeRef ret_type = ctx->type_void;
    LLVMTypeRef fn_type;

    if (ctx == NULL || type_node == NULL || type_node->type != AST_EVENT_HANDLER_TYPE)
        return NULL;

    param_count = ast_event_handler_param_count(type_node);
    ASTNode *return_type = ast_event_handler_return_type(type_node);
    if (return_type != NULL) {
        ret_type = ast_type_to_llvm(ctx, return_type);
        if (ctx->has_error || ret_type == NULL)
            return NULL;
    }

    if (param_count > 0) {
        if (param_count > (size_t)UINT_MAX
            || param_count > SIZE_MAX / sizeof(LLVMTypeRef)) {
            llvm_set_error_at_with_hints(ctx, type_node,
                PGY_CODE_LLVM_TYPE_UNSUPPORTED,
                PGY_CAUSE_LLVM_TYPE_UNSUPPORTED,
                PGY_FIX_ALIGN_GENERIC_ARG_LIST,
                "LLVM event-handler signature parameter count exceeds backend ABI limits");
            return NULL;
        }
        param_types = pgy_arena_calloc(&ctx->scratch, param_count * sizeof(LLVMTypeRef));
        if (param_types == NULL) {
            llvm_set_error_at_with_hints(ctx, type_node,
                PGY_CODE_LLVM_TYPE_UNSUPPORTED,
                PGY_CAUSE_LLVM_TYPE_UNSUPPORTED,
                PGY_FIX_INSPECT_MIR_INVENTORY,
                "LLVM event-handler signature parameter allocation failed");
            return NULL;
        }
        for (size_t i = 0; i < param_count; i++) {
            param_types[i] = ast_type_to_llvm(ctx,
                ast_event_handler_param_type(type_node, i));
            if (ctx->has_error || param_types[i] == NULL)
                return NULL;
        }
    }

    fn_type = LLVMFunctionType(ret_type, param_types, (unsigned)param_count, 0);
    return fn_type;
}

LLVMTypeRef
llvm_function_signature_from_callable_entry(LLVMGenCtx *ctx,
                                            const LLVMCallableVarEntry *entry)
{
    LLVMTypeRef *param_types = NULL;
    LLVMTypeRef ret_type = NULL;

    if (ctx == NULL || entry == NULL)
        return NULL;
    if (entry->value_callable_sig != NULL)
        return llvm_mir_callable_function_type(ctx,
            entry->value_callable_sig);
    if (entry->type_node != NULL)
        return llvm_function_signature_from_event_type(ctx, entry->type_node);

    if (entry->return_callable_sig != NULL) {
        ret_type = llvm_mir_callable_sig_to_llvm(ctx,
            entry->return_callable_sig);
    } else if (entry->return_type_name != NULL) {
        ret_type = llvm_mir_callable_component_type(ctx, entry->return_type_name);
    } else {
        ret_type = entry->return_type != NULL
            ? ast_type_to_llvm(ctx, entry->return_type)
            : ctx->type_void;
    }
    if (ctx->has_error || ret_type == NULL)
        return NULL;
    if (entry->param_count > 0) {
        param_types = pgy_arena_calloc(&ctx->scratch,
                                       entry->param_count * sizeof(LLVMTypeRef));
        if (param_types == NULL) {
            llvm_set_error_with_hints(ctx,
                PGY_CODE_LLVM_TYPE_UNSUPPORTED,
                PGY_CAUSE_LLVM_TYPE_UNSUPPORTED,
                PGY_FIX_INSPECT_MIR_INVENTORY,
                "LLVM callable signature parameter allocation failed");
            return NULL;
        }
        for (size_t i = 0; i < entry->param_count; i++) {
            param_types[i] = entry->param_callable_sigs != NULL
                && entry->param_callable_sigs[i] != NULL
                ? llvm_mir_callable_sig_to_llvm(ctx,
                    entry->param_callable_sigs[i])
                : entry->param_type_names != NULL
                ? llvm_mir_callable_component_type(ctx, entry->param_type_names[i])
                : ast_type_to_llvm(ctx, entry->param_types[i]);
            if (ctx->has_error || param_types[i] == NULL)
                return NULL;
        }
    }

    return LLVMFunctionType(ret_type, param_types,
                            (unsigned)entry->param_count, 0);
}

#endif /* PGY_LLVM_ENABLED */
