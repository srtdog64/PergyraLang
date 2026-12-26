#ifndef PGY_MAP_STORAGE_BIRTH_PROOF_H
#define PGY_MAP_STORAGE_BIRTH_PROOF_H
#include "compiler/mir.h"
typedef struct {
    uint32_t routine_syntax_id, binding_syntax_id;
    size_t definition_instruction_id;
    const char *definition_result, *abi_type_name, *origin;
    uint32_t origin_call_syntax_id, origin_arity, source_binding_syntax_id;
    size_t expression_graph_root;
    uint32_t expression_graph_digest, origin_identity_digest;
    size_t cleanup_block_id, cleanup_instruction_id, cleanup_target;
    uint32_t cleanup_kind, release_runtime_call_abi_id;
} MirMapStorageBirthProof;
/* Private proof consumes only validated native MIR. It does not admit or
 * emit any raw wire row. String map-key snapshot remains a distinct origin. */
bool pgy_map_storage_birth_prove(const MIRRoutine *, const MIRBasicBlock *,
    const MIRInstruction *, MirMapStorageBirthProof *);
bool pgy_map_storage_birth_same(const MirMapStorageBirthProof *,
    const MirMapStorageBirthProof *);
uint32_t pgy_map_storage_birth_identity_digest(const MirMapStorageBirthProof *);
void pgy_map_storage_birth_json(FILE *,const MirMapStorageBirthProof *);
/* Explicit extension writer; ordinary mir_dump_json remains V1. */
bool pgy_mir_dump_json_map_storage_birth_v1(const MIRProgram *, FILE *);
#endif
