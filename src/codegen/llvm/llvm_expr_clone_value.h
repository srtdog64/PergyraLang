#ifndef PGY_LLVM_EXPR_CLONE_VALUE_H
#define PGY_LLVM_EXPR_CLONE_VALUE_H

#include "../../compiler/mir/mir_storage_type.h"
#include "llvm_internal.h"

/* An independent copy of a value of this type, for the release plan. */
LLVMValueRef llvm_copy_value(ASTNode *node, LLVMGenCtx *ctx, const char *type_name, LLVMValueRef value);

/* `Clone` of `value`, a value of Pergyra type `type_name`. Every String,
 * Array, Option payload and non-generic struct field it owns is copied into
 * new storage (2026-10-19_struct_clone_is_deep); any other part is copied by
 * value. The checker's result relation treats only fully copied types as
 * independent of the argument. NULL after a backend error. */
LLVMValueRef llvm_emit_clone_value(ASTNode *node, LLVMGenCtx *ctx,
                                   const char *type_name, LLVMValueRef value);

/* Where part `i` of a case lies in an Option, a Result or an enum, or NULL. */
LLVMValueRef llvm_case_place(LLVMGenCtx *ctx, LLVMBuilderRef builder, const char *type_name, LLVMValueRef value,
                             const MIRStorageCase *of, size_t tag, size_t i);
/* Go on in a block that runs when the tag is `index`. The block after it is
 * the answer. */
LLVMBasicBlockRef llvm_case_enter(LLVMGenCtx *ctx, LLVMBuilderRef builder, LLVMValueRef tag, size_t index);

#endif
