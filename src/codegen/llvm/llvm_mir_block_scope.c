/* MIR block-entry SSA scope reconstruction. */

#ifdef PGY_LLVM_ENABLED

#include "llvm_mir_block_scope.h"

#include "llvm_internal_api.h"
#include "llvm_mir_scope_bind.h"

#include <stdio.h>
#include <string.h>

static void
llvm_mir_bind_versioned_local_scope(LLVMGenCtx *ctx,
                                    LLVMMirVar *vars,
                                    size_t var_count,
                                    const char *versioned_name,
                                    const char *type_name,
                                    bool required)
{
    char base_name[128];
    LLVMMirVar *entry;

    if (ctx == NULL || versioned_name == NULL)
        return;
    if (!llvm_mir_base_name_from_versioned(versioned_name, base_name,
            sizeof(base_name))) {
        if (required)
            llvm_set_mir_inventory_missing(ctx,
                "LLVM MIR use '%s' has no valid SSA identity", versioned_name);
        return;
    }
    entry = llvm_mir_get_var_entry(vars, var_count, versioned_name);
    if (entry == NULL || entry->alloca == NULL || entry->type == NULL) {
        /* A slot or channel binding keeps its storage in the resource
         * registry, never in the local inventory, so its versioned uses
         * name that resource rather than a missing local. */
        if (llvm_lookup_channel_inner(ctx, base_name) != NULL
            || llvm_lookup_slot_inner(ctx, base_name) != NULL)
            return;
        /* Entry inventories may retain dead versions after DCE. Actual reads
         * and phi results require exact storage, never another binding's .1. */
        if (required)
            llvm_set_mir_inventory_missing(ctx,
                "LLVM MIR use '%s' is missing exact SSA storage", versioned_name);
        return;
    }
    if (strcmp(base_name, versioned_name) != 0
        && llvm_lookup_channel_inner(ctx, base_name) != NULL) {
        return;
    }
    if (strcmp(base_name, versioned_name) != 0
        && llvm_lookup_slot_inner(ctx, base_name) != NULL
        && llvm_lookup_slot_inner(ctx, versioned_name) != NULL) {
        return;
    }
    llvm_mir_bind_base_local_scope(ctx, base_name, entry->alloca,
        entry->type,
        entry->abi_type_name != NULL ? entry->abi_type_name : type_name);
}

/* The scope still holds the names of the block emitted before this one. A
 * block that no assigned version reaches reads what the caller passed. */
static void
llvm_mir_bind_passed_values(LLVMGenCtx *ctx, LLVMMirVar *vars, size_t var_count)
{
    const MIRRoutine *routine = ctx->current_mir_routine;

    for (size_t i = 0; i < mir_routine_param_count(routine); i++) {
        const FuncParam *param = mir_routine_param(routine, i);
        char name[256];

        if (param != NULL && param->name != NULL
            && snprintf(name, sizeof(name), "%s.0", param->name) < (int)sizeof(name))
            llvm_mir_bind_versioned_local_scope(ctx, vars, var_count, name,
                NULL, false);
    }
}

void
llvm_mir_seed_block_entry_scope(const MIRBasicBlock *mir_block,
                                LLVMGenCtx *ctx,
                                LLVMMirVar *vars,
                                size_t var_count)
{
    if (mir_block == NULL)
        return;
    llvm_mir_bind_passed_values(ctx, vars, var_count);
    /* An older version can stay live until it is released, so the version
     * that reaches the block is bound last. */
    for (size_t i = 0; i < mir_block->live_in_name_count; i++) {
        llvm_mir_bind_versioned_local_scope(ctx, vars, var_count,
            mir_block->live_in_names[i], NULL, false);
    }
    for (size_t i = 0; i < mir_block->ssa_entry_value_count; i++) {
        llvm_mir_bind_versioned_local_scope(ctx, vars, var_count,
            mir_block->ssa_entry_values[i], NULL, false);
    }
}

void
llvm_mir_seed_block_phi_scope(const MIRBasicBlock *mir_block,
                              LLVMGenCtx *ctx,
                              LLVMMirVar *vars,
                              size_t var_count)
{
    if (mir_block == NULL)
        return;
    for (size_t i = 0; i < mir_block->instruction_count; i++) {
        const MIRInstruction *inst = &mir_block->instructions[i];
        if (inst->kind == MIR_INST_PHI && inst->result_name != NULL)
            llvm_mir_bind_versioned_local_scope(ctx, vars, var_count,
                inst->result_name, inst->arg1, true);
    }
}

void
llvm_mir_seed_instruction_use_scope(const MIRInstruction *inst,
                                    LLVMGenCtx *ctx,
                                    LLVMMirVar *vars, size_t var_count)
{
    if (inst == NULL || inst->kind == MIR_INST_PHI)
        return;
    for (size_t i = 0; i < inst->use_count; i++)
        llvm_mir_bind_versioned_local_scope(ctx, vars, var_count,
            inst->uses[i], NULL, true);
}

#endif /* PGY_LLVM_ENABLED */
