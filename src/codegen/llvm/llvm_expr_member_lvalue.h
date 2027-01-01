#ifndef PGY_LLVM_EXPR_MEMBER_LVALUE_H
#define PGY_LLVM_EXPR_MEMBER_LVALUE_H

#include "llvm_internal.h"

/* The type of the field a member place names, without emitting the place. */
LLVMTypeRef llvm_member_place_field_type(ASTNode *node, LLVMGenCtx *ctx);

LLVMValueRef llvm_emit_member_lvalue_ptr(ASTNode *node, LLVMGenCtx *ctx,
                                         LLVMTypeRef *out_field_type);

#endif
