/* Declarations shared by llvm_mir_local_emit.c, llvm_mir_local_allocas.c. */

#ifndef PGY_LLVM_MIR_LOCAL_EMIT_SHARED_H
#define PGY_LLVM_MIR_LOCAL_EMIT_SHARED_H

#ifdef PGY_LLVM_ENABLED

#include "llvm_mir_local_emit.h"
#include "llvm_mir_host_field.h"
#include <string.h>
#include "llvm_backend_type_map_internal.h"
#include "llvm_internal_api.h"
#include "llvm_mir_async_fact.h"
#include "llvm_mir_local_array_registry.h"
#include "llvm_mir_local_expected_type.h"
#include "llvm_mir_local_element_type.h"
#include "llvm_mir_local_type_lookup.h"
#include "llvm_mir_slice_fact.h"
#include "llvm_mir_type_helpers.h"
#include "../codegen_slot_type_policy.h"
#include "parser/ast_api.h"
#include "../../common/string_compat.h"

const MIRSourceLocalType *
llvm_mir_local_source_fact(const MIRRoutine *routine,
                           const MIRInstruction *inst, const char *name);
LLVMTypeRef
llvm_mir_local_type_from_source_fact_entry(LLVMGenCtx *ctx,
                                           const MIRSourceLocalType *fact);
LLVMTypeRef
llvm_mir_local_type_from_source_fact(const MIRRoutine *routine,
                                     LLVMGenCtx *ctx,
                                     const MIRInstruction *inst,
                                     const char *name);
void
llvm_mir_bind_source_local_base(const MIRRoutine *routine,
                                LLVMGenCtx *ctx,
                                const MIRInstruction *inst,
                                const char *name,
                                LLVMValueRef alloca,
                                LLVMTypeRef type);
LLVMTypeRef
llvm_mir_local_type_from_instruction_fact(const MIRRoutine *routine,
                                          LLVMGenCtx *ctx,
                                          const MIRInstruction *inst,
                                          LLVMMirVar *vars,
                                          size_t var_count,
                                          unsigned depth);

#endif

#endif
