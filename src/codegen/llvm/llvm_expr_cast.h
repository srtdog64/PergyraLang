#ifndef PGY_LLVM_EXPR_CAST_H
#define PGY_LLVM_EXPR_CAST_H

#ifdef PGY_LLVM_ENABLED

#include "llvm_internal.h"

LLVMValueRef llvm_emit_cast_expr(ASTNode *node, LLVMGenCtx *ctx);
LLVMValueRef llvm_emit_type_test_expr(ASTNode *node, LLVMGenCtx *ctx);

#endif /* PGY_LLVM_ENABLED */

#endif
