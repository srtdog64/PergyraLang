/*
 * Copyright (c) 2025 Pergyra Language Project
 * All rights reserved.
 */

#ifdef PGY_LLVM_ENABLED

#include "llvm_expr_scalar_core.h"

static LLVMValueRef
llvm_unary_expr_error(LLVMGenCtx *ctx, ASTNode *node, const char *message)
{
    if (ctx != NULL && !ctx->has_error) {
        llvm_set_error_at_with_hints(ctx, node,
            PGY_CODE_LLVM_TYPE_UNSUPPORTED,
            PGY_CAUSE_LLVM_TYPE_UNSUPPORTED,
            PGY_FIX_ANNOTATE_CONCRETE_TYPE,
            "%s",
            message != NULL ? message
                : "LLVM unary expression could not be lowered");
    }
    return NULL;
}

LLVMValueRef
llvm_emit_unary(ASTNode *node, LLVMGenCtx *ctx)
{
    /* The analysis lowers every `?` to a branch and a return first. */
    if (ast_unary_operator(node).type == TOKEN_QUESTION)
        return llvm_unary_expr_error(ctx, node,
            "LLVM backend: a '?' reached code generation without its exit");

    LLVMValueRef operand = llvm_emit_expression(ast_unary_operand(node), ctx);
    if (operand == NULL)
        return llvm_unary_expr_error(ctx, node,
            "LLVM unary expression could not lower operand expression");

    const char *tmp = llvm_tmp_name(ctx);

    switch (ast_unary_operator(node).type) {
    case TOKEN_MINUS:
        if (LLVMTypeOf(operand) == ctx->type_f64 ||
            LLVMTypeOf(operand) == ctx->type_f32)
            return LLVMBuildFNeg(ctx->builder, operand, tmp);
        return LLVMBuildNeg(ctx->builder, operand, tmp);
    case TOKEN_NOT:
        return LLVMBuildNot(ctx->builder, operand, tmp);
    default:
        return operand;
    }
}

#endif
