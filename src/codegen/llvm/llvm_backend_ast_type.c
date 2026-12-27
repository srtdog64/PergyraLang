/*
 * Copyright (c) 2025 Pergyra Language Project
 * LLVM backend AST type-node lowering.
 */

#ifdef PGY_LLVM_ENABLED

#include "llvm_backend_type_map_internal.h"
#include "llvm_internal.h"

#include <limits.h>
#include <string.h>

/* Checked MIR callable component names use the same canonical scalar/function
 * tree as the occurrence receipt. Only explicit signature consumers may call
 * this decoder; the general LLVM type map still refuses unregistered names.
 * Construct every ordered LLVMFunctionType before forming its pointer. This
 * retains the ABI contract even where LLVM's pointer representation is opaque. */
static LLVMTypeRef
llvm_checked_callable_tree(LLVMGenCtx *ctx, const char **cursor,
                           unsigned depth, size_t *nodes, bool parameter)
{
    const char *p = *cursor;
    if (depth >= 32 || *nodes >= 256 || p == NULL)
        return NULL;
    ++*nodes;
    if (strncmp(p, "func(", 5) == 0) {
        LLVMTypeRef params[256];
        unsigned n = 0;
        p += 5;
        if (*p != ')') {
            for (;;) {
                if (n >= 256) return NULL;
                LLVMTypeRef t = llvm_checked_callable_tree(
                    ctx, &p, depth + 1, nodes, true);
                if (t == NULL || ctx->has_error || t == ctx->type_void)
                    return NULL;
                params[n++] = t;
                if (*p != ',') break;
                ++p;
            }
        }
        if (strncmp(p, ")->", 3) != 0) return NULL;
        p += 3;
        LLVMTypeRef result = llvm_checked_callable_tree(
            ctx, &p, depth + 1, nodes, false);
        if (result == NULL || ctx->has_error) return NULL;
        LLVMTypeRef fn = LLVMFunctionType(result, n ? params : NULL, n, 0);
        if (fn == NULL || LLVMGetTypeKind(fn) != LLVMFunctionTypeKind)
            return NULL;
        *cursor = p;
        return LLVMPointerType(fn, 0);
    }
    const char *const leaves[] = {
        "Int", "Long", "Float", "Double", "Bool", "String", "Duration", "Void"
    };
    size_t len = 0;
    while ((p[len] >= 'A' && p[len] <= 'Z') ||
           (p[len] >= 'a' && p[len] <= 'z')) ++len;
    if (len == 0 || (p[len] && p[len] != ',' && p[len] != ')')) return NULL;
    for (size_t i = 0; i < sizeof(leaves) / sizeof(leaves[0]); ++i) {
        const char *leaf = leaves[i];
        if (strlen(leaf) != len || strncmp(p, leaf, len) != 0) continue;
        if (parameter && strcmp(leaf, "Void") == 0) return NULL;
        LLVMTypeRef t = pergyra_type_to_llvm(ctx, leaf);
        if (t == NULL || ctx->has_error) return NULL;
        *cursor = p + len;
        return t;
    }
    return NULL;
}

LLVMTypeRef
llvm_mir_callable_component_type(LLVMGenCtx *ctx, const char *type_name)
{
    if (ctx == NULL) return NULL;
    if (type_name == NULL || strncmp(type_name, "func(", 5) != 0)
        return pergyra_type_to_llvm(ctx, type_name);
    size_t nodes = 0;
    const char *cursor = type_name;
    LLVMTypeRef t = strlen(type_name) <= 4096
        ? llvm_checked_callable_tree(ctx, &cursor, 0, &nodes, false) : NULL;
    if (t != NULL && *cursor == '\0' && !ctx->has_error)
        return t;
    if (!ctx->has_error)
        llvm_set_mir_inventory_missing(ctx,
            "LLVM nested callable type has an invalid or unsupported sealed signature");
    return NULL;
}

LLVMTypeRef
llvm_mir_callable_function_type(LLVMGenCtx *ctx, const MIRCallableSig *sig)
{
    LLVMTypeRef *param_types = NULL;
    LLVMTypeRef ret_type;
    LLVMTypeRef fn_type;

    if (ctx == NULL || sig == NULL || !sig->is_callable)
        return NULL;
    if (sig->param_count > (size_t)UINT_MAX) {
        llvm_set_mir_inventory_missing(ctx,
            "MIR callable signature parameter count exceeds LLVM ABI limits");
        return NULL;
    }
    if (sig->return_type_name != NULL) {
        ret_type = llvm_mir_callable_component_type(ctx, sig->return_type_name);
        if (ctx->has_error || ret_type == NULL)
            return NULL;
    } else {
        ret_type = ctx->type_void;
    }

    if (sig->param_count > 0) {
        if (sig->param_type_names == NULL) {
            llvm_set_mir_inventory_missing(ctx,
                "MIR callable signature is missing parameter type-name rows");
            return NULL;
        }
        param_types = pgy_arena_calloc(&ctx->scratch,
            sig->param_count * sizeof(LLVMTypeRef));
        if (param_types == NULL) {
            llvm_set_error_with_hints(ctx,
                PGY_CODE_LLVM_OOM,
                PGY_CAUSE_LLVM_MEMORY_EXHAUSTED,
                PGY_FIX_REDUCE_UNIT_SIZE_OR_RAISE_LIMIT,
                "LLVM MIR callable signature parameter allocation failed");
            return NULL;
        }
        for (size_t i = 0; i < sig->param_count; i++) {
            if (sig->param_type_names[i] == NULL
                || sig->param_type_names[i][0] == '\0') {
                llvm_set_mir_inventory_missing(ctx,
                    "MIR callable signature is missing parameter type-name row %llu",
                    (unsigned long long)i);
                return NULL;
            }
            param_types[i] = llvm_mir_callable_component_type(
                ctx, sig->param_type_names[i]);
            if (ctx->has_error || param_types[i] == NULL)
                return NULL;
        }
    }

    fn_type = LLVMFunctionType(ret_type, param_types,
        (unsigned)sig->param_count, 0);
    return fn_type;
}

LLVMTypeRef
llvm_mir_callable_sig_to_llvm(LLVMGenCtx *ctx, const MIRCallableSig *sig)
{
    LLVMTypeRef fn = llvm_mir_callable_function_type(ctx, sig);
    return fn != NULL ? LLVMPointerType(fn, 0) : NULL;
}

LLVMTypeRef
ast_type_to_llvm(LLVMGenCtx *ctx, ASTNode *type_node)
{
    if (type_node == NULL)
        return ctx->type_void;

    if (type_node->type == AST_EVENT_HANDLER_TYPE) {
        size_t param_count = ast_event_handler_param_count(type_node);
        LLVMTypeRef *param_types = NULL;
        LLVMTypeRef ret_type = ctx->type_void;
        LLVMTypeRef fn_type;

        ASTNode *return_type = ast_event_handler_return_type(type_node);
        if (return_type != NULL) {
            ret_type = ast_type_to_llvm(ctx,
                return_type);
            if (ctx->has_error || ret_type == NULL)
                return NULL;
        }

        if (param_count > 0) {
            /* Param-type buffer is consumed by LLVMFunctionType (which
             * copies contents) and never retained by the caller. */
            param_types = pgy_arena_calloc(&ctx->scratch,
                param_count * sizeof(LLVMTypeRef));
            if (param_types == NULL) {
                llvm_set_error_at_with_hints(ctx, type_node,
                    PGY_CODE_LLVM_TYPE_UNSUPPORTED,
                    PGY_CAUSE_LLVM_TYPE_UNSUPPORTED,
                    PGY_FIX_INSPECT_MIR_INVENTORY,
                    "LLVM event-handler type parameter allocation failed");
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
        /* param_types is ctx->scratch-owned. */
        return LLVMPointerType(fn_type, 0);
    }

    /* Tuple type: anonymous struct { T0, T1, ... } */
    if (type_node->type == AST_TYPE
        && ast_type_tuple_element_count(type_node) > 0) {
        size_t n = ast_type_tuple_element_count(type_node);
        /* Field-type buffer is consumed by LLVMStructTypeInContext (copies). */
        LLVMTypeRef *fields = pgy_arena_calloc(&ctx->scratch,
            n * sizeof(LLVMTypeRef));
        if (fields == NULL) {
            llvm_set_error_at_with_hints(ctx, type_node,
                PGY_CODE_LLVM_TYPE_UNSUPPORTED,
                PGY_CAUSE_LLVM_TYPE_UNSUPPORTED,
                PGY_FIX_INSPECT_MIR_INVENTORY,
                "LLVM tuple type field allocation failed");
            return NULL;
        }
        for (size_t i = 0; i < n; i++) {
            fields[i] = ast_type_to_llvm(ctx,
                ast_type_tuple_element(type_node, i));
            if (ctx->has_error || fields[i] == NULL)
                return NULL;
        }
        LLVMTypeRef result = LLVMStructTypeInContext(ctx->context, fields,
            (unsigned)n, 0);
        /* fields is ctx->scratch-owned. */
        return result;
    }

    if (ast_type_name(type_node) != NULL) {
        char *full_name = llvm_render_type_name_scratch_in_ctx(
            ctx, type_node, &ctx->scratch);
        if (full_name == NULL || full_name[0] == '\0') {
            llvm_set_error_at_with_hints(ctx, type_node,
                PGY_CODE_LLVM_TYPE_UNSUPPORTED,
                PGY_CAUSE_LLVM_TYPE_UNSUPPORTED,
                PGY_FIX_ANNOTATE_CONCRETE_TYPE,
                "LLVM type rendering requires concrete type metadata; silent Int fallback is not allowed");
            return NULL;
        }
        LLVMTypeRef resolved = pergyra_type_to_llvm(ctx, full_name);
        return resolved;
    }

    if (ctx != NULL && !ctx->has_error) {
        llvm_set_error_at_with_hints(ctx, type_node,
            PGY_CODE_LLVM_TYPE_UNSUPPORTED,
            PGY_CAUSE_LLVM_TYPE_UNSUPPORTED,
            PGY_FIX_ANNOTATE_CONCRETE_TYPE,
            "LLVM AST type mapping requires AST_TYPE or event handler metadata; silent i32 fallback is not allowed");
    }
    return NULL;
}

#endif /* PGY_LLVM_ENABLED */
