/*
 * Copyright (c) 2026 Pergyra Language Project
 * C backend MIR CFG control policy helpers.
 */

#include "transpiler_mir_cfg_policy.h"

#include "../codegen_type_mapping.h"

const char *
transpiler_mir_for_in_length_field(const char *collection_type)
{
    if (transpiler_type_name_is_array_or_slice(collection_type)) {
        return "length";
    }
    return "count";
}

const MIRInstruction *
transpiler_mir_find_loop_branch_inst(const MIRBasicBlock *block)
{
    if (block == NULL)
        return NULL;
    for (size_t i = 0; i < block->instruction_count; i++) {
        const MIRInstruction *inst = &block->instructions[i];
        if (inst->kind == MIR_INST_BRANCH
            && (inst->branch_shape == MIR_BRANCH_FOR_RANGE
                || inst->branch_shape == MIR_BRANCH_FOR_IN)) {
            return inst;
        }
    }
    return NULL;
}
