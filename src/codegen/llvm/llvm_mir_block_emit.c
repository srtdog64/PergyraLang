/*
 * Copyright (c) 2025 Pergyra Language Project
 * All rights reserved.
 */

#ifdef PGY_LLVM_ENABLED

#include "llvm_mir_block_emit_shared.h"

/* A conditional retirement selects a null receiver on the other edge. The
 * existing drop ABI accepts null, so predecessor identities and phi edges do
 * not change, and the already-evaluated condition is never evaluated twice. */
bool llvm_mir_collection_retirements(LLVMGenCtx *ctx, const MIRBasicBlock *block,
    LLVMMirVar *vars, size_t count, size_t target, LLVMValueRef condition, bool inverse)
{
    for (size_t i = 0; i < block->instruction_count; i++) {
        const MIRInstruction *inst = &block->instructions[i];
        if (inst->collection_cleanup_kind == 0 || inst->collection_cleanup_target != target) continue;
        LLVMValueRef storage = llvm_mir_get_var(vars, count, inst->arg0);
        const MIRResourceRuntimeRow *runtime = mir_collection_retirement_runtime_row(inst);
        if (inst->collection_cleanup_kind == 3 && runtime == NULL) {
            llvm_set_mir_topology_invalid(ctx, "MIR scalar retirement has no runtime ABI fact");
            return false;
        }
        const char *name = runtime != NULL ?
            (strcmp(runtime->call_shape, "owned_string_map_ptr_to_void") == 0
                ? "pgy_map_drop_string_value_raw_export"
                : strcmp(runtime->call_shape, "map_ptr_to_void") == 0
                    ? "pgy_map_drop_raw_export" : runtime->runtime_fn) :
            (inst->collection_cleanup_kind == 2 ?
                "pgy_array_drop_owned_String" : "pgy_array_drop_storage_raw_export");
        LLVMFuncEntry *fn = llvm_lookup_function(ctx, name);
        if (storage == NULL || fn == NULL || fn->fn == NULL) {
            llvm_set_mir_topology_invalid(ctx, "MIR collection retirement is missing SSA storage or runtime ABI");
            return false;
        }
        if (condition != NULL) {
            LLVMValueRef selected = inverse ? LLVMBuildNot(ctx->builder, condition, "retire.edge") : condition;
            storage = LLVMBuildSelect(ctx->builder, selected, storage,
                LLVMConstNull(LLVMTypeOf(storage)), "retire.storage");
        }
        LLVMValueRef args[] = {storage,
            LLVMBuildIntCast2(ctx->builder, LLVMSizeOf(ctx->type_i8ptr), ctx->type_i64, false, "retire.element.size")};
        LLVMBuildCall2(ctx->builder, fn->fn_type, fn->fn, args,
            runtime != NULL || inst->collection_cleanup_kind == 2 ? 1 : 2, "");
    }
    return true;
}

bool
llvm_mir_def_uses_source_statement_emit(const MIRInstruction *inst)
{
    return mir_instruction_uses_source_statement_emit(inst);
}

bool
llvm_mir_def_uses_source_local_decl_emit(const MIRInstruction *inst)
{
    return mir_instruction_uses_source_local_decl_emit(inst);
}

bool
llvm_mir_def_uses_channel_receive_statement_emit(const MIRInstruction *inst)
{
    return mir_instruction_uses_channel_receive_statement_emit(inst);
}

const char *
llvm_mir_instruction_expected_type_name(const MIRRoutine *routine,
                                        const MIRInstruction *inst)
{
    if (inst == NULL)
        return NULL;
    return llvm_mir_local_expected_type_name(routine, inst, NULL);
}

ASTNode *
llvm_mir_return_callable_type(LLVMGenCtx *ctx, const MIRRoutine *routine)
{
    ASTNode *return_type = llvm_mir_routine_return_type(routine);

    if (return_type != NULL) {
        if (return_type->type == AST_EVENT_HANDLER_TYPE)
            return return_type;
        return NULL;
    }
    return llvm_stmt_current_return_callable_type(ctx);
}

bool
llvm_mir_emit_exit_defers(LLVMGenCtx *ctx, const MIRBasicBlock *block)
{
    const MIRBasicBlock *saved = ctx->current_defer_exit_block;
    ctx->current_defer_exit_block = block;
    llvm_emit_defers_from(ctx, 0);
    ctx->current_defer_exit_block = saved;
    return !ctx->has_error;
}

#endif
