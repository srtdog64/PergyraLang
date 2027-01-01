#ifndef PGY_LLVM_EXPR_AGGREGATE_H
#define PGY_LLVM_EXPR_AGGREGATE_H

#ifdef PGY_LLVM_ENABLED

#include "llvm_internal.h"

LLVMValueRef llvm_emit_tuple_literal_expr(ASTNode *node, LLVMGenCtx *ctx);
/* An element is lowered for the type of the storage that takes it: None, Ok
 * and Err have no type of their own. */
LLVMValueRef llvm_emit_stored_element(ASTNode *value, const char *type_name,
                                      LLVMTypeRef type, LLVMGenCtx *ctx);
LLVMValueRef llvm_emit_array_literal_expr(ASTNode *node, LLVMGenCtx *ctx);
LLVMValueRef llvm_emit_map_literal_expr(ASTNode *node, LLVMGenCtx *ctx);
LLVMValueRef llvm_emit_set_literal_expr(ASTNode *node, LLVMGenCtx *ctx);
LLVMValueRef llvm_emit_cast_expr(ASTNode *node, LLVMGenCtx *ctx);
LLVMValueRef llvm_emit_type_test_expr(ASTNode *node, LLVMGenCtx *ctx);
LLVMValueRef llvm_emit_array_access_expr(ASTNode *node, LLVMGenCtx *ctx);

#endif /* PGY_LLVM_ENABLED */

#endif /* PGY_LLVM_EXPR_AGGREGATE_H */
