#ifdef PGY_LLVM_ENABLED

#include "llvm_expr_cast.h"

#include <string.h>

#include "llvm_expr_emit_support.h"
#include "llvm_internal_api.h"

LLVMValueRef
llvm_emit_cast_expr(ASTNode *node, LLVMGenCtx *ctx)
{
    const char *target = ast_cast_target_type(node);
    LLVMValueRef v = llvm_emit_expression(ast_cast_operand(node), ctx);
    LLVMTypeRef src;

    if (v == NULL)
        return NULL;
    src = LLVMTypeOf(v);
    if (target != NULL && strcmp(target, "Int") == 0) {
        if (src == ctx->type_f32 || src == ctx->type_f64)
            return llvm_build_checked_fptosi(ctx, v, ctx->type_i32,
                llvm_tmp_name(ctx));
        if (src == ctx->type_i64)
            return LLVMBuildTrunc(ctx->builder, v, ctx->type_i32,
                llvm_tmp_name(ctx));
        return v;
    }
    if (target != NULL && strcmp(target, "Long") == 0) {
        if (src == ctx->type_f32 || src == ctx->type_f64)
            return llvm_build_checked_fptosi(ctx, v, ctx->type_i64,
                llvm_tmp_name(ctx));
        if (src == ctx->type_i32)
            return LLVMBuildSExt(ctx->builder, v, ctx->type_i64,
                llvm_tmp_name(ctx));
        return v;
    }
    if (target != NULL && strcmp(target, "Float") == 0) {
        if (src == ctx->type_i32 || src == ctx->type_i64)
            return LLVMBuildSIToFP(ctx->builder, v, ctx->type_f32,
                llvm_tmp_name(ctx));
        if (src == ctx->type_f64)
            return LLVMBuildFPTrunc(ctx->builder, v, ctx->type_f32,
                llvm_tmp_name(ctx));
        return v;
    }
    return llvm_expression_error(ctx, node,
        "LLVM backend: cast target is not lowered (numeric Int/Long/Float only)");
}

/*
 * Scalar name for an LLVM value's type, matching ast_type_name_canonical_scalar
 * so the `expr is Type` predicate folds to the same boolean as the C backend.
 */
static const char *
llvm_value_canonical_scalar(LLVMGenCtx *ctx, LLVMValueRef value)
{
    LLVMTypeRef type = LLVMTypeOf(value);

    if (type == ctx->type_i32)
        return "Int";
    if (type == ctx->type_i64)
        return "Long";
    if (type == ctx->type_f32 || type == ctx->type_f64)
        return "Float";
    if (type == ctx->type_i1)
        return "Bool";
    return NULL;
}

LLVMValueRef
llvm_emit_type_test_expr(ASTNode *node, LLVMGenCtx *ctx)
{
    const char *target = ast_type_test_target_type(node);
    const char *tgt_canon = ast_type_name_canonical_scalar(target);
    LLVMValueRef v;
    const char *src_canon;
    int result;

    if (tgt_canon == NULL)
        return llvm_expression_error(ctx, node,
            "LLVM backend: type-test target is not lowered "
            "(Int/Long/Float/Bool only)");
    /* Evaluate the operand so any side effects run before the folded result. */
    v = llvm_emit_expression(ast_type_test_operand(node), ctx);
    if (v == NULL)
        return NULL;
    src_canon = llvm_value_canonical_scalar(ctx, v);
    result = (src_canon != NULL && strcmp(src_canon, tgt_canon) == 0) ? 1 : 0;
    return LLVMConstInt(ctx->type_i1, (unsigned long long)result, 0);
}

#endif /* PGY_LLVM_ENABLED */
