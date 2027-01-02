#ifndef PGY_LLVM_EXPR_BOUNDARY_PROJECTION_HELPERS_H
#define PGY_LLVM_EXPR_BOUNDARY_PROJECTION_HELPERS_H

#include "llvm_internal.h"

/* Store an already evaluated value only after the caller established
 * that the argument may take fresh frame storage. */
LLVMValueRef
llvm_materialize_call_argument(LLVMGenCtx *ctx, LLVMValueRef value,
                               LLVMTypeRef expected_ty);

/* Where an object made for this call lies: the slot it waits in until its
 * instruction is done, or fresh frame storage. */
LLVMValueRef
llvm_new_object_address(LLVMGenCtx *ctx, const ASTNode *node,
                        LLVMValueRef value, LLVMTypeRef type);

/* Non-NULL entries in evaluated_values are already evaluated value operands.
 * They are consumed exactly once and cannot replace indirect storage. Ordinary
 * calls pass NULL; operator dispatch may supply a resolved primitive operand. */
LLVMValueRef *llvm_build_boundary_call_args(LLVMGenCtx *ctx, ASTNode *decl,
                                            const MIRRoutine *bound_routine,
                                            ASTNode **arg_nodes, size_t argc,
                              const LLVMValueRef *evaluated_values,
                                            unsigned *out_count);

#endif
