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

/* Release what waited for the end of this instruction, and clear its slots. */
bool llvm_release_value_temps(LLVMGenCtx *ctx, const MIRInstruction *inst);

#endif
#endif
