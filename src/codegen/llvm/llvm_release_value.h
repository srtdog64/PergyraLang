#ifndef PGY_LLVM_RELEASE_VALUE_H
#define PGY_LLVM_RELEASE_VALUE_H

#ifdef PGY_LLVM_ENABLED

#include "llvm_internal.h"

/* Release all storage of the value of this type that lies at `storage`. A
 * null address, and a value of zeros, release nothing. */
bool llvm_release_value(LLVMGenCtx *ctx, const char *type_name, LLVMValueRef storage);

/* A value the plan copies, or keeps in a slot until its instruction is done.
 * False when it has nothing for this expression. */
bool llvm_emit_planned_value(LLVMGenCtx *ctx, ASTNode *node, LLVMValueRef *value);

/* Where the value of this expression waits, or NULL. */
LLVMValueRef llvm_kept_place(LLVMGenCtx *ctx, const ASTNode *node);

/* When `call` is a change whose old part the plan releases: hold the element
 * `at`, or the last one for NULL, until the instruction is done. */
void llvm_hold_array_part(LLVMGenCtx *ctx, ASTNode *call, LLVMValueRef array, LLVMTypeRef part, LLVMValueRef at);

/* The copies the top of this block makes of what a loop or a case names. */
bool llvm_copy_value_elements(LLVMGenCtx *ctx, const MIRRoutine *routine, size_t block);

/* Give the routine its own copy of the parameters it releases. */
bool llvm_copy_entry_values(LLVMGenCtx *ctx, const MIRRoutine *routine);

/* Release what waited for the end of this instruction, and clear its slots. */
bool llvm_release_value_temps(LLVMGenCtx *ctx, const MIRInstruction *inst);

#endif
#endif
