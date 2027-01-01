#ifndef PGY_LLVM_ORDERED_OPERAND_H
#define PGY_LLVM_ORDERED_OPERAND_H

#include "llvm_internal.h"

/* The indexes a store has already evaluated. `llvm_emit_expression` answers
 * their nodes with these values, so the target can be addressed again after
 * the stored value ran. */
typedef struct LLVMOrderedOperands {
    struct LLVMOrderedOperands *outer;
    const ASTNode **nodes;
    LLVMValueRef *values;
    size_t count;
} LLVMOrderedOperands;

LLVMValueRef llvm_ordered_operand(const LLVMGenCtx *ctx, const ASTNode *node);

/* Evaluates each index of `place`, outermost first, checking the arrays above
 * the named element as they are reached. */
bool llvm_bind_place_indexes(LLVMOrderedOperands *frame, ASTNode *place,
                             LLVMGenCtx *ctx);

#endif /* PGY_LLVM_ORDERED_OPERAND_H */
