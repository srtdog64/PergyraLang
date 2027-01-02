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
/* Whether the registry says this builtin or standard call only borrows the
 * argument while it runs. */
bool mir_builtin_borrows_argument(const char *name, size_t ordinal, size_t arity);
/* Record the release of `value` on the edge to `target` (SIZE_MAX: at the
 * return), or, when `issue` is false, check that exactly one is there. */
/* `element` counts the element rows from one; 0 is a value with versions. */
bool mir_record_value_release(MIRRoutine *routine, size_t block, uint32_t binding, size_t element,
    const char *value, size_t target, bool issue, size_t *expected, const char *type_name);
/* Borrow the ABI fact issued with a validated scalar retirement. */
const MIRResourceRuntimeRow *mir_collection_retirement_runtime_row(
    const MIRInstruction *instruction);

#endif
