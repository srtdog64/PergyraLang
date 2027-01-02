/* Declarations shared by mir_branch_collection_transitions.c, mir_collection_owned_birth.c, mir_collection_deferred_retirements.c, mir_collection_transition_validation.c. */

#ifndef PGY_MIR_BRANCH_COLLECTION_TRANSITIONS_SHARED_H
#define PGY_MIR_BRANCH_COLLECTION_TRANSITIONS_SHARED_H

#include "mir_branch_source_facts.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../common/string_compat.h"
#include "../../parser/ast_api.h"
#include "mir_decl_headers.h"
#include "../collection_owned_local_transition_owner.h"
#include "../hir/hir_collection_owned_local_transition_adapter.h"
#include "mir_call_fact.h"
#include "../../semantic/builtin_kind.h"
#include "mir_json_expression_graph_materialize.h"
#include "mir_hir_fact_transfer.h"
#include "mir_loop_collection_cleanup.h"

#include "mir_branch_source_facts_internal.h"

typedef enum
{
    MIR_COLLECTION_STATE_BOTTOM = 0,
    MIR_COLLECTION_STATE_UNBORN = 1,
    MIR_COLLECTION_STATE_EMPTY = 2,
    MIR_COLLECTION_STATE_BORROWED = 4,
    MIR_COLLECTION_STATE_OWNED = 8,
    MIR_COLLECTION_STATE_RETIRED = 16,
    /* A rebind to anything but `[]` replaced the value: no fact of this
     * binding describes its elements, so it is never deep released. */
    MIR_COLLECTION_STATE_REBOUND = 32
} MIRCollectionTransitionState;

const char *
mir_collection_call_name(const MIRInstruction *inst);
bool
mir_collection_receipt_shape_ready(const MIRInstruction *inst,
                                   uint32_t binding_syntax_id);
bool
mir_collection_parameter_receipt_ready(const MIRRoutine *routine,
                                        const MIRInstruction *inst);
bool
mir_collection_member_receipt_ready(const MIRRoutine *routine,
                                    const MIRInstruction *inst);
bool
mir_collection_relevant_call_for_binding(const MIRInstruction *inst,
                                         uint32_t binding_syntax_id);
bool
mir_collection_binding_requires_transition_validation(
    const MIRRoutine *routine,
    uint32_t binding_syntax_id);
bool
mir_collection_rebind_source(const MIRInstruction *inst,
                             uint32_t binding_syntax_id);
const ASTNode *
mir_collection_rebind_value(const MIRInstruction *inst,
                            uint32_t binding_syntax_id);
bool
mir_collection_rebind_apply(const MIRInstruction *inst,
                            uint32_t binding_syntax_id,
                            MIRCollectionTransitionState *state);
bool
mir_collection_empty_birth_ready(const MIRRoutine *routine,
                                 const MIRInstruction *inst,
                                 const MIRCollectionOwnershipFact *fact);
bool
mir_collection_transition_apply(const MIRInstruction *inst,
                                MIRCollectionTransitionState *state);
bool
mir_collection_transition_error(const MIRRoutine *routine,
                                char **error_message,
                                uint32_t binding_syntax_id,
                                const char *stage);
bool
mir_collection_transition_apply_error(const MIRRoutine *routine,
                                      char **error_message,
                                      uint32_t binding_syntax_id,
                                      size_t block_id,
                                      size_t instruction_id,
                                      const MIRInstruction *inst,
                                      MIRCollectionTransitionState state,
                                      const char *stage);
bool
mir_collection_empty_birth_error(const MIRRoutine *routine,
                                 char **error_message,
                                 uint32_t binding_syntax_id,
                                 size_t block_id,
                                 size_t instruction_id,
                                 const MIRInstruction *inst,
                                 const MIRCollectionOwnershipFact *fact,
                                 MIRCollectionTransitionState state);
/* The only birth of its name lies in a loop, where each turn has another. */
bool
mir_collection_born_each_turn(const MIRRoutine *routine, const MIRInstruction *birth, size_t block_id);
bool
mir_collection_owned_birth_ready(const MIRRoutine *routine, const MIRInstruction *inst,
                                const MIRCollectionOwnershipFact *fact);
bool
mir_collection_owned_nested_calls_ready(const MIRRoutine *routine,
                                         ASTNode *expression);
bool
mir_collection_evaluated_expression_roots(const MIRRoutine *routine,
                                          const MIRInstruction *inst,
                                          ASTNode *roots[2]);
bool
mir_collection_terminal_return_block(const MIRBasicBlock *block);
bool
mir_collection_retirement_append(
    PgyCollectionTransitionRetirement **rows, size_t *count,
    size_t *capacity, PgyCollectionTransitionRetirement row);
bool
mir_collection_deferred_drop_binding(const MIRRoutine *routine,
                                     const MIRInstruction *part_inst,
                                     uint32_t *binding_out);
bool
mir_collection_validate_owned_local_transitions(
    const MIRRoutine *routine, char **error_message);

#endif
