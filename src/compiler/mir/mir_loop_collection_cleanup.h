#ifndef PGY_MIR_LOOP_COLLECTION_CLEANUP_H
#define PGY_MIR_LOOP_COLLECTION_CLEANUP_H

#include "../mir.h"

bool mir_local_array_store(const MIRRoutine *r, const MIRInstruction *inst, uint32_t binding);
uint32_t mir_private_returned_map(const MIRRoutine *fn, const char *type);
bool mir_private_map_birth(const MIRInstruction *def);
bool mir_private_map_effect(const MIRRoutine *r, const MIRInstruction *inst);
bool mir_synthesize_loop_collection_cleanup(MIRRoutine *routine, char **error);
bool mir_validate_loop_collection_cleanup(const MIRRoutine *routine, char **error);
bool mir_loop_collection_cleanup_edge(const MIRBasicBlock *block,
    uint32_t binding, size_t target);
/* Borrow the ABI fact issued with a validated scalar retirement. */
const MIRResourceRuntimeRow *mir_collection_retirement_runtime_row(
    const MIRInstruction *instruction);

#endif
