/* Declarations shared by air.c (synthesis) and air_program_access.c. */

#ifndef PGY_AIR_SHARED_H
#define PGY_AIR_SHARED_H

/*
 * Copyright (c) 2026 Pergyra Language Project
 * AIR (Abstraction Intent Representation) synthesis owner.
 */

#include "air.h"
#include "air/air_internal.h"
#include "hir/hir_cfg.h"
#include "../common/env_flags.h"
#include "../parser/ast_api.h"

#include <stdint.h>
#include <stdlib.h>

struct AIRSourceOriginWitness {
    const AIRProgram *owner;
    const ASTNode *program;
    uint32_t program_id;
    struct RIRIntentReceipt *intent_receipt;
    size_t intent_count;
    bool intent_epoch_checked;
    uint8_t *intent_wire;
    size_t intent_wire_size;
};

bool air_capture_intent_certificate(AIRProgram *, const MIRProgram *);
bool air_intent_certificate_current(const AIRProgram *, const MIRProgram *);

const char *
air_routine_boundary_owner_name(const ASTNode *routine);
bool
air_count_add(size_t *count, size_t addend);
bool
air_assign_authority_names(AIRProgram *air,
                           AIRBoundaryNode *boundary,
                           const char **names,
                           size_t name_count);
bool
air_assign_required_abilities(AIRProgram *air,
                              AIRBoundaryNode *boundary,
                              const char **names,
                              size_t name_count);
const char *
air_dir_node_name(const DIRProgram *dir, size_t node_id);
ASTNode *
air_dir_node_ast(const DIRProgram *dir, size_t node_id);
ASTNode *
air_step_provenance_ast(const DIRIntentStep *step, ASTNode *owner_ast);
AIRSyncClass
air_sync_from_dir_step(const DIRIntentStep *step);
AIRFailureClass
air_failure_from_dir_step(const DIRIntentStep *step);
bool
air_strict_evidence_enabled(void);
void
air_mark_hir_input(AIRProgram *air);
void
air_mark_rir_input(AIRProgram *air);
void
air_refresh_execution_lane_facts(AIRProgram *air);

#endif
