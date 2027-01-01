/* Declarations shared by llvm_mir_block_emit.c, llvm_mir_block_exprs_emit.c. */

#ifndef PGY_LLVM_MIR_BLOCK_EMIT_SHARED_H
#define PGY_LLVM_MIR_BLOCK_EMIT_SHARED_H

#ifdef PGY_LLVM_ENABLED


#include "llvm_mir_block_emit.h"
#include "llvm_mir_await_emit.h"
#include "llvm_mir_bind_emit.h"
#include "llvm_mir_block_scope.h"
#include "llvm_mir_destructure_results.h"
#include "llvm_mir_host_field.h"
#include "llvm_mir_lifecycle_emit.h"
#include "llvm_mir_local_emit.h"
#include "llvm_mir_local_expected_type.h"
#include "llvm_mir_source_def_copy.h"
#include "llvm_mir_source_resource_defs.h"
#include "llvm_mir_store_coercion.h"

#include <string.h>

#include "llvm_internal_api.h"
#include "llvm_mir_resource_view.h"
#include "llvm_expr_assignment_member_projection.h"
#include "llvm_expr_member_lvalue.h"
#include "llvm_expr_scalar_core.h"
#include "../../compiler/mir/mir_cfg_contract_cleanup_root_membership.h"
#include "../../compiler/mir/mir_loop_collection_cleanup.h"
#include "../../parser/ast_api.h"

bool llvm_mir_release_replaced(LLVMGenCtx *ctx, const MIRInstruction *inst, LLVMValueRef old);
bool llvm_mir_emit_assign(const MIRRoutine *routine, const MIRInstruction *inst,
    LLVMMirVar *vars, size_t var_count, LLVMGenCtx *ctx);
bool llvm_mir_collection_retirements(LLVMGenCtx *ctx, const MIRBasicBlock *block,
    LLVMMirVar *vars, size_t count, size_t target, LLVMValueRef condition, bool inverse);
bool
llvm_mir_def_uses_source_statement_emit(const MIRInstruction *inst);
bool
llvm_mir_def_uses_source_local_decl_emit(const MIRInstruction *inst);
bool
llvm_mir_def_uses_channel_receive_statement_emit(const MIRInstruction *inst);
const char *
llvm_mir_instruction_expected_type_name(const MIRRoutine *routine,
                                        const MIRInstruction *inst);
ASTNode *
llvm_mir_return_callable_type(LLVMGenCtx *ctx, const MIRRoutine *routine);
bool
llvm_mir_emit_exit_defers(LLVMGenCtx *ctx, const MIRBasicBlock *block);

#endif

#endif
