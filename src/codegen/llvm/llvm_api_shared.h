/* Declarations shared by llvm_api.c, llvm_api_codegen_entry.c. */

#ifndef PGY_LLVM_API_SHARED_H
#define PGY_LLVM_API_SHARED_H

#ifdef PGY_LLVM_ENABLED


#include "llvm_internal.h"
#include "llvm_target_machine_internal.h"
#include "llvm_runtime_attrs.h"
#include "llvm_runtime_bitcode_freshness.h"
#include "../codegen_scalar_arithmetic_policy.h"
#include "../../common/string_compat.h"
#include "../../compiler/verified_projection_plan.h"
#include <llvm-c/IRReader.h>
#include <llvm-c/Linker.h>

/* A multi-kilobyte value-return aggregate can make mutually recursive callers
 * retain several copies after aggressive inlining.  Keep that value boundary
 * intact so nested lowering does not multiply the caller's native stack frame.
 * This is a target-layout optimization policy, not a source ABI or syntax
 * choice. */
#define PGY_LLVM_LARGE_AGGREGATE_RETURN_BYTES 2048u
/* Whole self-host modules carry thousands of internal routines.  Running the
 * full development O2 pipeline over that closed graph costs more than object
 * emission itself.  Retire unreachable definitions and promote stack values
 * at this measured compiler-scale boundary; ordinary modules keep O2 and
 * explicit release builds keep O3. */
#define PGY_LLVM_LARGE_MODULE_FUNCTIONS 1024u

void
llvm_debug_stage(const char *stage);
bool
llvm_apply_intent_observability_projection_plan(LLVMGenCtx *ctx);
LLVMGenResult *
llvm_result_from_ctx_error(LLVMGenCtx *ctx);
LLVMGenResult *
llvm_verify_module_result(LLVMGenCtx *ctx);
LLVMGenResult *
llvm_run_optimization(LLVMGenCtx *ctx, LLVMTargetMachineRef machine,
                      const char *triple, bool release_opt);

#endif

#endif
