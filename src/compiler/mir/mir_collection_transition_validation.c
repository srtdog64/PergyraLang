#include "mir_branch_collection_transitions_shared.h"
#include "mir_value_release.h"

static bool
mir_validate_collection_ownership_transitions_local(
    const MIRRoutine *routine,
    char **error_message)
{
    if (!mir_validate_loop_collection_cleanup(routine, error_message))
        return false;
    for (size_t block_id = 0; block_id < routine->block_count; block_id++) {
        const MIRBasicBlock *block = &routine->blocks[block_id];
        for (size_t inst_row = 0;
             inst_row < block->instruction_count;
             inst_row++) {
            const MIRInstruction *inst = &block->instructions[inst_row];
            const MIRCollectionOwnershipFact *fact;

            if (!inst->has_collection_ownership_receipt) {
                if (ast_call_semantic_collection_effect(inst->expr0, NULL, NULL, NULL))
                    return mir_collection_transition_error(routine, error_message, 0,
                        "missing-published-receipt");
                continue;
            }
            uint32_t issued_kind = 0, issued_receiver = 0, issued_source = 0;
            if (!ast_call_semantic_collection_effect(inst->expr0,
                    &issued_kind, &issued_receiver, &issued_source)
                || issued_kind != inst->collection_ownership_effect_kind
                || issued_receiver != inst->collection_ownership_receiver_binding_id
                || issued_source != inst->collection_ownership_source_binding_id)
                return mir_collection_transition_error(routine, error_message,
                    inst->collection_ownership_receiver_binding_id, "crosswired-published-receipt");
            fact = mir_routine_collection_ownership_fact(
                routine, inst->collection_ownership_receiver_binding_id);
            bool parameter_receipt = fact == NULL
                && mir_collection_parameter_receipt_ready(routine, inst);
            bool member_receipt = fact == NULL
                && mir_collection_member_receipt_ready(routine, inst);
            /* A MEMBER_MOVE fact alone is not an ownership grant.  The
             * semantic pass records each owned push as an exact call receipt,
             * proves its complete aggregate field path at finalization, and
             * only then seals the collection-effect snapshot.  The snapshot
             * replay above is therefore the existing SoT for this call; MIR
             * may consume it only for the same receiver and effect kind. */
            bool member_move_owned_push = fact != NULL
                && fact->origin == PGY_COLLECTION_ORIGIN_MEMBER_MOVE
                && issued_kind == PGY_COLLECTION_EFFECT_OWNED_STRING_PUSH
                && issued_receiver == fact->binding_syntax_id
                && mir_collection_receipt_shape_ready(
                    inst, fact->binding_syntax_id);
            /* Borrowed literal mutation is an effect receipt, not an owned
             * lifetime transition. It cannot authorize owned insertion/drop. */
            bool borrowed_mutation = false;
            if (fact != NULL && fact->origin == PGY_COLLECTION_ORIGIN_BORROWED_LITERAL) {
                const MIRSourceLocalType *local =
                    mir_routine_source_local_type_fact_by_binding_syntax_id(
                        routine, fact->binding_syntax_id);
                uint32_t kind = 0, binding = 0, source = 0;
                borrowed_mutation = fact->function_syntax_id == routine->source_syntax_id
                    && fact->binding_syntax_id != 0 && fact->origin_syntax_id != 0
                    && fact->source_binding_syntax_id == 0
                    && fact->element_ownership == PGY_STRING_ARRAY_BORROWED_ELEMENTS
                    && (fact->disposition == PGY_COLLECTION_DISPOSITION_LIVE
                        || fact->disposition
                            == PGY_COLLECTION_DISPOSITION_HANDED_OFF)
                    && local != NULL && local->type_name != NULL
                    && strcmp(local->type_name, "Array<String>") == 0
                    && inst->collection_ownership_effect_kind == PGY_COLLECTION_EFFECT_SHALLOW_MUTATION
                    && ast_call_semantic_collection_effect(inst->expr0, &kind, &binding, &source)
                    && kind == PGY_COLLECTION_EFFECT_SHALLOW_MUTATION
                    && binding == fact->binding_syntax_id && source == 0;
            }
            /* Fact validation immediately preceding this pass has already
             * proved the exact identifier move and its one retired source.
             * Preserve a shallow borrowed-element receipt across that move;
             * it does not become an owned-local lifetime transition. */
            bool borrowed_move_mutation = false;
            if (fact != NULL && fact->origin == PGY_COLLECTION_ORIGIN_BINDING) {
                const MIRCollectionOwnershipFact *source_fact =
                    mir_routine_collection_ownership_fact(
                        routine, fact->source_binding_syntax_id);
                uint32_t kind = 0, binding = 0, source = 0;
                borrowed_move_mutation =
                    fact->function_syntax_id == routine->source_syntax_id
                    && fact->binding_syntax_id != 0
                    && fact->source_binding_syntax_id != 0
                    && fact->element_ownership
                        == PGY_STRING_ARRAY_BORROWED_ELEMENTS
                    && (fact->disposition == PGY_COLLECTION_DISPOSITION_LIVE
                        || fact->disposition
                            == PGY_COLLECTION_DISPOSITION_HANDED_OFF)
                    && source_fact != NULL
                    && source_fact->origin
                        == PGY_COLLECTION_ORIGIN_BORROWED_LITERAL
                    && source_fact->element_ownership
                        == PGY_STRING_ARRAY_BORROWED_ELEMENTS
                    && source_fact->disposition
                        == PGY_COLLECTION_DISPOSITION_RETIRED
                    && source_fact->source_binding_syntax_id == 0
                    && inst->collection_ownership_effect_kind
                        == PGY_COLLECTION_EFFECT_SHALLOW_MUTATION
                    && ast_call_semantic_collection_effect(
                        inst->expr0, &kind, &binding, &source)
                    && kind == PGY_COLLECTION_EFFECT_SHALLOW_MUTATION
                    && binding == fact->binding_syntax_id && source == 0;
            }
            /* A call result whose element ownership was never established
             * is not an owned local. A shallow mutation of it inserts no
             * owned element and grants no drop, as for a borrowed literal. */
            bool unestablished_mutation = fact != NULL
                && fact->origin == PGY_COLLECTION_ORIGIN_UNKNOWN
                && fact->element_ownership
                    == PGY_STRING_ARRAY_OWNERSHIP_UNKNOWN
                && (fact->disposition == PGY_COLLECTION_DISPOSITION_LIVE
                    || fact->disposition
                        == PGY_COLLECTION_DISPOSITION_HANDED_OFF)
                && fact->function_syntax_id == routine->source_syntax_id
                && fact->binding_syntax_id != 0
                && fact->source_binding_syntax_id == 0
                && issued_kind == PGY_COLLECTION_EFFECT_SHALLOW_MUTATION
                && issued_receiver == fact->binding_syntax_id
                && issued_source == 0;
            if ((!parameter_receipt && !member_receipt && fact == NULL)
                || (fact != NULL
                    && fact->origin != PGY_COLLECTION_ORIGIN_EMPTY_LITERAL
                    && !pgy_collection_owned_local_fact_tracked(fact)
                    && !borrowed_mutation
                    && !borrowed_move_mutation
                    && !unestablished_mutation
                    && !member_move_owned_push)
                || (fact != NULL
                    && !mir_collection_receipt_shape_ready(
                        inst, fact->binding_syntax_id))) {
                return mir_collection_transition_error(
                    routine, error_message,
                    inst->collection_ownership_receiver_binding_id,
                    "orphan-or-forged-receipt");
            }
        }
    }
    if (!mir_collection_validate_owned_local_transitions(routine, error_message))
        return false;
    for (size_t fact_row = 0;
         fact_row < routine->collection_ownership_fact_count;
         fact_row++) {
        const MIRCollectionOwnershipFact *fact =
            &routine->collection_ownership_facts[fact_row];
        MIRCollectionTransitionState *outputs;
        size_t iteration_limit;
        bool changed = true;

        if (fact->origin != PGY_COLLECTION_ORIGIN_EMPTY_LITERAL)
            continue;
        /* The operation, not the optional receipt, decides whether the state
         * machine is required. Otherwise deleting every receipt would make
         * its own absence invisible. */
        if (!mir_collection_binding_requires_transition_validation(
                routine, fact->binding_syntax_id))
            continue;
        if (routine->block_count == 0 || routine->blocks == NULL
            || routine->entry_block >= routine->block_count) {
            return mir_collection_transition_error(
                routine, error_message, fact->binding_syntax_id,
                "missing-cfg");
        }
        outputs = calloc(routine->block_count, sizeof(*outputs));
        if (outputs == NULL) {
            free(outputs);
            if (error_message != NULL)
                *error_message = pergyra_strdup("out of memory");
            return false;
        }
        iteration_limit = routine->block_count * 8 + 1;
        for (size_t iteration = 0;
             changed && iteration < iteration_limit;
             iteration++) {
            changed = false;
            for (size_t block_id = 0;
                 block_id < routine->block_count;
                 block_id++) {
                const MIRBasicBlock *block = &routine->blocks[block_id];
                MIRCollectionTransitionState joined =
                    block_id == routine->entry_block
                        ? MIR_COLLECTION_STATE_UNBORN
                        : MIR_COLLECTION_STATE_BOTTOM;
                MIRCollectionTransitionState state;

                if (!block->is_reachable)
                    continue;
                for (size_t pred_row = 0;
                     pred_row < block->predecessor_count;
                     pred_row++) {
                    size_t predecessor = block->predecessors[pred_row];
                    if (predecessor >= routine->block_count) {
                        free(outputs);
                        return mir_collection_transition_error(
                            routine, error_message, fact->binding_syntax_id,
                            "predecessor");
                    }
                    if (routine->blocks[predecessor].is_reachable) {
                        MIRCollectionTransitionState incoming = outputs[predecessor];
                        if (incoming != MIR_COLLECTION_STATE_BOTTOM &&
                            mir_loop_collection_cleanup_edge(&routine->blocks[predecessor],
                                fact->binding_syntax_id, block_id))
                            incoming = MIR_COLLECTION_STATE_RETIRED;
                        joined = (MIRCollectionTransitionState)(
                            joined | incoming);
                    }
                }
                if (joined == MIR_COLLECTION_STATE_BOTTOM)
                    continue;
                state = joined;
                for (size_t inst_row = 0;
                     inst_row < block->instruction_count;
                     inst_row++) {
                    const MIRInstruction *inst =
                        &block->instructions[inst_row];
                    if (mir_collection_rebind_source(
                            inst, fact->binding_syntax_id)) {
                        if (!mir_collection_rebind_apply(
                                inst, fact->binding_syntax_id, &state)) {
                            free(outputs);
                            return mir_collection_transition_apply_error(
                                routine, error_message,
                                fact->binding_syntax_id, block_id, inst_row,
                                inst, state, "invalid-rebind");
                        }
                        continue;
                    }
                    if (inst->kind == MIR_INST_DEF
                        && inst->binding_syntax_id == fact->binding_syntax_id) {
                        /* A name declared in a loop is another one on each
                         * turn, and the last one is out of reach. What it
                         * held is the release plan's to answer for. */
                        if (!mir_collection_empty_birth_ready(
                                routine, inst, fact)
                            || ((state & ~(MIR_COLLECTION_STATE_UNBORN
                                           | MIR_COLLECTION_STATE_RETIRED)) != 0
                                && !mir_collection_born_each_turn(
                                    routine, inst, block_id))) {
                            free(outputs);
                            return mir_collection_empty_birth_error(
                                routine, error_message,
                                fact->binding_syntax_id, block_id, inst_row,
                                inst, fact, state);
                        }
                        state = MIR_COLLECTION_STATE_EMPTY;
                        continue;
                    }
                    bool relevant = mir_collection_relevant_call_for_binding(
                        inst, fact->binding_syntax_id);
                    if (inst->has_collection_ownership_receipt
                        && inst->collection_ownership_receiver_binding_id
                            != fact->binding_syntax_id)
                        continue;
                    if (!relevant
                        && !inst->has_collection_ownership_receipt)
                        continue;
                    if (!mir_collection_receipt_shape_ready(
                            inst, fact->binding_syntax_id)) {
                        free(outputs);
                        return mir_collection_transition_error(
                            routine, error_message, fact->binding_syntax_id,
                            relevant ? "missing-or-forged-receipt"
                                     : "cross-binding-receipt");
                    }
                    if (!mir_collection_transition_apply(inst, &state)) {
                        free(outputs);
                        return mir_collection_transition_apply_error(
                            routine, error_message, fact->binding_syntax_id,
                            block_id, inst_row, inst, state,
                            "invalid-state-transition");
                    }
                }
                if (outputs[block_id] != state) {
                    outputs[block_id] = state;
                    changed = true;
                }
            }
        }
        if (changed) {
            free(outputs);
            return mir_collection_transition_error(
                routine, error_message, fact->binding_syntax_id,
                "non-convergent-cfg");
        }
        for (size_t block_id = 0;
             block_id < routine->block_count;
             block_id++) {
            if (routine->blocks[block_id].is_reachable
                && outputs[block_id] == MIR_COLLECTION_STATE_BOTTOM) {
                free(outputs);
                return mir_collection_transition_error(
                    routine, error_message, fact->binding_syntax_id,
                    "unresolved-reachable-block");
            }
        }
        free(outputs);
    }
    return mir_validate_value_releases(routine, error_message);
}

bool
mir_validate_collection_ownership_transitions_with_receipt(
    const MIRRoutine *routine,
    const MIRCollectionEffectEvidenceReceipt *receipt,
    char **error_message)
{
    if (routine == NULL
        || !mir_use_collection_effect_evidence_receipt(
               receipt, routine, error_message)) {
        return false;
    }
    return mir_validate_collection_ownership_transitions_local(
        routine, error_message);
}

bool
mir_validate_collection_ownership_transitions(const MIRRoutine *routine,
                                              char **error_message)
{
    if (routine == NULL)
        return false;
    if (!mir_validate_collection_effect_evidence(routine->program, routine,
                                                  error_message))
        return false;
    return mir_validate_collection_ownership_transitions_local(
        routine, error_message);
}
