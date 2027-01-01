#ifndef PGY_LLVM_STRING_RESULT_H
#define PGY_LLVM_STRING_RESULT_H
#include "llvm_internal.h"

bool llvm_init_local_release_storage(LLVMGenCtx *ctx, const MIRRoutine *routine, LLVMValueRef fn);
void llvm_string_result_declare(LLVMGenCtx *ctx, const MIRRoutine *routine,
    LLVMTypeRef ret, LLVMTypeRef *params, unsigned count);
LLVMValueRef llvm_string_result_body(LLVMGenCtx *ctx, const MIRRoutine *routine,
    LLVMValueRef public_fn);
LLVMValueRef llvm_string_result_call(LLVMGenCtx *ctx, const MIRStringCall *call,
    LLVMValueRef *args, unsigned count);
bool llvm_string_result_exit(LLVMGenCtx *ctx, const MIRBasicBlock *block,
    LLVMValueRef result);

/* Releases what this instruction left behind on the pass before. */
bool llvm_release_reused_strings(LLVMGenCtx *ctx, const MIRRoutine *routine, const MIRInstruction *inst);

#endif
