#include "mir_branch_collection_transitions_shared.h"

static bool
mir_collection_append_deferred_retirements(
    const MIRRoutine *routine, size_t block_id, size_t instruction_index,
    PgyCollectionTransitionRetirement **rows, size_t *count,
    size_t *capacity, uint32_t *failure_binding, const char **failure_stage)
{
    const MIRBasicBlock *block = &routine->blocks[block_id];
    const MIRInstruction *registration =
        &block->instructions[instruction_index];
    if (!mir_instruction_source_is_defer_stmt(registration)
        || registration->defer_part_index != 0)
        return true;
    size_t parts = registration->defer_part_count;
    if (parts == 0 || parts > block->instruction_count - instruction_index
        || registration->kind != MIR_INST_STMT
        || registration->ast == NULL
        || registration->ast->type != AST_DEFER_STMT
        || registration->expr0 != ast_defer_body(registration->ast)
        || registration->expr0 == NULL
        || registration->expr0->type != AST_BLOCK
        || ast_block_statement_count(registration->expr0) != parts) {
        *failure_stage = "deferred-release-registration";
        return false;
    }
    for (size_t part_index = 0; part_index < parts; part_index++) {
        const MIRInstruction *part_inst =
            &block->instructions[instruction_index + part_index];
        if (!mir_instruction_source_is_defer_stmt(part_inst)
            || part_inst->kind != MIR_INST_STMT
            || part_inst->defer_part_index != part_index
            || part_inst->defer_part_count != parts
            || part_inst->ast != registration->ast
            || part_inst->expr0 != registration->expr0
            || part_inst->source_stable_id != registration->source_stable_id) {
            *failure_stage = "deferred-release-parts";
            return false;
        }
        uint32_t binding = 0;
        if (!mir_collection_deferred_drop_binding(
                routine, part_inst, &binding)) {
            *failure_stage = "deferred-release-receipt";
            return false;
        }
        if (binding == 0)
            continue;
        *failure_binding = binding;
        for (size_t exit = 0; exit < routine->block_count; exit++) {
            const MIRBasicBlock *exit_block = &routine->blocks[exit];
            if (!exit_block->is_reachable || exit_block->is_cleanup
                || !mir_collection_terminal_return_block(exit_block))
                continue;
            int relation = mir_defer_registration_exit_relation(
                routine, registration, exit_block);
            if (relation == 2)
                continue;
            if (relation != 1) {
                *failure_stage = "deferred-release-topology";
                return false;
            }
            if (!mir_collection_retirement_append(rows, count, capacity,
                    (PgyCollectionTransitionRetirement){
                        exit, SIZE_MAX, binding})) {
                *failure_stage = "deferred-release-retirement-allocation";
                return false;
            }
        }
    }
    return true;
}

bool
mir_collection_validate_owned_local_transitions(
    const MIRRoutine *routine, char **error_message)
{
    size_t binding_count = 0, instruction_count = 0, predecessor_count = 0;
    PgyCollectionOwnershipFact *bindings = NULL;
    PgyCollectionTransitionBlock *blocks = NULL;
    PgyCollectionTransitionOperation *operations = NULL;
    PgyCollectionTransitionRetirement *retirements = NULL;
    size_t retirement_capacity = 0;
    size_t *predecessors = NULL;
    bool valid = false;
    const char *failure_stage = "owned-operation-admission";
    char failure_stage_detail[512] = {0};
    uint32_t failure_binding = 0;
    for (size_t row = 0; row < routine->collection_ownership_fact_count; row++)
        if (pgy_collection_owned_local_fact_tracked(&routine->collection_ownership_facts[row]))
            binding_count++;
    if (binding_count == 0) return true;
    if (routine->block_count == 0 || routine->blocks == NULL
        || routine->entry_block >= routine->block_count)
        return mir_collection_transition_error(routine, error_message, 0, "missing-owned-cfg");
    for (size_t b = 0; b < routine->block_count; b++) {
        if (routine->blocks[b].instruction_count > SIZE_MAX - instruction_count
            || routine->blocks[b].predecessor_count > SIZE_MAX - predecessor_count)
            goto done;
        instruction_count += routine->blocks[b].instruction_count;
        predecessor_count += routine->blocks[b].predecessor_count;
    }
    bindings = calloc(binding_count, sizeof(*bindings));
    blocks = calloc(routine->block_count, sizeof(*blocks));
    operations = calloc(instruction_count == 0 ? 1 : instruction_count, sizeof(*operations));
    predecessors = calloc(predecessor_count == 0 ? 1 : predecessor_count, sizeof(*predecessors));
    if (bindings == NULL || blocks == NULL || operations == NULL
        || predecessors == NULL)
        goto done;
    size_t next_binding = 0, next_operation = 0, next_predecessor = 0,
        next_retirement = 0;
    for (size_t row = 0; row < routine->collection_ownership_fact_count; row++)
        if (pgy_collection_owned_local_fact_tracked(&routine->collection_ownership_facts[row]))
            bindings[next_binding++] = routine->collection_ownership_facts[row];
    for (size_t b = 0; b < routine->block_count; b++) {
        const MIRBasicBlock *block = &routine->blocks[b];
        blocks[b].reachable = block->is_reachable;
        blocks[b].terminal = mir_collection_terminal_return_block(block);
        blocks[b].predecessor_start = next_predecessor;
        blocks[b].predecessor_count = block->predecessor_count;
        if ((block->instruction_count != 0 && block->instructions == NULL)
            || (block->predecessor_count != 0 && block->predecessors == NULL))
            goto done;
        for (size_t p = 0; p < block->predecessor_count; p++)
            predecessors[next_predecessor++] = block->predecessors[p];
        blocks[b].operation_start = next_operation;
        for (size_t i = 0; i < block->instruction_count; i++) {
            const MIRInstruction *inst = &block->instructions[i];
            if (!mir_collection_append_deferred_retirements(
                    routine, b, i, &retirements, &next_retirement,
                    &retirement_capacity, &failure_binding,
                    &failure_stage))
                goto done;
            if (inst->kind == MIR_INST_CLEANUP_EDGE &&
                inst->collection_cleanup_kind != 0) {
                /* Scalar backing and records have no String-element
                 * transition state. The shared cleanup validator has already
                 * checked their origin, private views, exact exits, and
                 * carried ABI. */
                if (inst->collection_cleanup_kind >= 3)
                    continue;
                const MIRCollectionOwnershipFact *cleanup_fact =
                    mir_routine_collection_ownership_fact(routine,
                        inst->binding_syntax_id);
                failure_binding = inst->binding_syntax_id;
                failure_stage = "owned-edge-retirement-fact";
                if (cleanup_fact == NULL)
                    goto done;
                /* Empty locals can acquire owned elements through MIR effects
                 * even though their birth fact is not a transition-model
                 * binding. The loop-cleanup owner already validates those
                 * edges; only retirements for bindings represented in this
                 * transition view belong here. */
                if (!pgy_collection_owned_local_fact_tracked(cleanup_fact))
                    continue;
                /* mir_validate_loop_collection_cleanup already owns the
                 * exact shallow/deep choice after applying every MIR effect
                 * receipt. This consumer accepts only its sealed kind instead
                 * of re-deriving it from the birth fact. */
                failure_stage = "owned-edge-retirement-kind";
                if (inst->collection_cleanup_kind != 1
                    && inst->collection_cleanup_kind != 2)
                    goto done;
                failure_stage = "owned-edge-retirement-target";
                if (inst->collection_cleanup_target != SIZE_MAX &&
                    inst->collection_cleanup_target >= routine->block_count)
                    goto done;
                if (!mir_collection_retirement_append(&retirements,
                        &next_retirement, &retirement_capacity,
                        (PgyCollectionTransitionRetirement){
                            b, inst->collection_cleanup_target,
                            inst->binding_syntax_id})) {
                    failure_stage = "owned-edge-retirement-allocation";
                    goto done;
                }
                continue;
            }
            /* `x = value` replaces the value of a tracked x. Straight-line
             * code lowers it to an `assign` with no binding identity; under
             * a branch or loop it is also the SSA version DEF of x. Each is
             * one REBIND of the statement (a DEF next to the `assign` of the
             * same statement is not a second one), after which owned
             * set, pop, drop and moves of x fail. A fresh builtin Clone value
             * is a CLONE_REBIND instead, which keeps a live x owned. A shape
             * fault fails closed. The semantic owner marks the binding
             * rebound at the same statement. A join PHI is not a
             * transition. */
            if (inst->kind == MIR_INST_PHI)
                continue;
            if (inst->ast != NULL && inst->ast->type == AST_ASSIGNMENT) {
                ASTNode *place = ast_assignment_target(inst->ast);
                uint32_t target_id = place != NULL
                        && place->type == AST_IDENTIFIER
                    ? ast_identifier_binding_syntax_id(place) : 0;
                const MIRCollectionOwnershipFact *target_fact =
                    mir_routine_collection_ownership_fact(routine, target_id);
                if (pgy_collection_owned_local_fact_tracked(target_fact)
                    && mir_collection_rebind_source(inst, target_id)) {
                    uint32_t statement_id = ast_node_stable_id(inst->ast);
                    const ASTNode *value =
                        mir_collection_rebind_value(inst, target_id);
                    PgyCollectionTransitionOperationKind kind =
                        hir_collection_rebind_value_is_fresh_clone(value)
                            ? PGY_COLLECTION_TRANSITION_CLONE_REBIND
                            : PGY_COLLECTION_TRANSITION_REBIND;
                    failure_binding = target_id;
                    failure_stage = "owned-rebind-shape";
                    if (statement_id == 0 || value == NULL)
                        goto done;
                    if (next_operation == blocks[b].operation_start
                        || operations[next_operation - 1].kind != kind
                        || operations[next_operation - 1].syntax_id
                            != statement_id)
                        operations[next_operation++] =
                            (PgyCollectionTransitionOperation){
                                kind, target_id, 0, statement_id};
                }
            }
            /* The `assign` still has its evaluated value checked below. */
            if (inst->kind == MIR_INST_DEF
                && inst->source_node_type == AST_ASSIGNMENT)
                continue;
            ASTNode *evaluated_roots[2] = {NULL, NULL};
            failure_stage = "owned-evaluated-expression";
            failure_binding = inst->binding_syntax_id;
            bool roots_ready = mir_collection_evaluated_expression_roots(
                routine, inst, evaluated_roots);
            bool root0_ready = roots_ready
                && mir_collection_owned_nested_calls_ready(
                    routine, evaluated_roots[0]);
            bool root1_ready = roots_ready && root0_ready
                && mir_collection_owned_nested_calls_ready(
                    routine, evaluated_roots[1]);
            if (!roots_ready || !root0_ready || !root1_ready) {
                ASTNode *root0_callee = evaluated_roots[0] != NULL
                        && evaluated_roots[0]->type == AST_CALL
                    ? ast_call_callee(evaluated_roots[0]) : NULL;
                const char *root0_call = root0_callee != NULL
                        && root0_callee->type == AST_IDENTIFIER
                    ? ast_identifier_name(root0_callee) : NULL;
                uint32_t root0_effect = 0, root0_receiver = 0,
                    root0_source = 0;
                bool root0_has_effect = evaluated_roots[0] != NULL
                        && evaluated_roots[0]->type == AST_CALL
                    && ast_call_semantic_collection_effect(
                        evaluated_roots[0], &root0_effect,
                        &root0_receiver, &root0_source);
                snprintf(failure_stage_detail,
                    sizeof(failure_stage_detail),
                    "owned-evaluated-expression:block=%zu:instruction=%zu:"
                    "kind=%u:root0=%u:root1=%u:roots=%u:ready0=%u:ready1=%u:"
                    "call=%s:has-effect=%u:effect=%u:receiver=%u:source=%u",
                    b, i, (unsigned)inst->kind,
                    evaluated_roots[0] != NULL
                        ? (unsigned)evaluated_roots[0]->type : 0u,
                    evaluated_roots[1] != NULL
                        ? (unsigned)evaluated_roots[1]->type : 0u,
                    roots_ready ? 1u : 0u,
                    root0_ready ? 1u : 0u,
                    root1_ready ? 1u : 0u,
                    root0_call != NULL ? root0_call : "<none>",
                    root0_has_effect ? 1u : 0u,
                    root0_effect, root0_receiver, root0_source);
                failure_stage = failure_stage_detail;
                goto done;
            }
            const MIRCollectionOwnershipFact *fact =
                mir_routine_collection_ownership_fact(routine, inst->binding_syntax_id);
            PgyCollectionTransitionOperation op = {0};
            if (pgy_collection_owned_local_fact_tracked(fact)) {
                failure_stage = "owned-definition-identity";
                const char *type = mir_collection_binding_type_name(routine, fact->binding_syntax_id);
                if (inst->kind != MIR_INST_DEF || inst->source_stable_id != fact->binding_syntax_id
                    || type == NULL || strcmp(type, "Array<String>") != 0)
                    goto done;
                op.binding_syntax_id = fact->binding_syntax_id;
                op.syntax_id = fact->binding_syntax_id;
                if (fact->origin == PGY_COLLECTION_ORIGIN_BINDING) {
                    failure_stage = "owned-move-source";
                    if (!mir_collection_binding_move_source_value_matches(
                            routine, inst, fact->source_binding_syntax_id))
                        goto done;
                    op.kind = PGY_COLLECTION_TRANSITION_MOVE;
                    op.source_binding_syntax_id = fact->source_binding_syntax_id;
                } else {
                    failure_stage = "owned-canonical-birth";
                    if (!mir_collection_owned_birth_ready(routine, inst, fact)) goto done;
                    op.kind = PGY_COLLECTION_TRANSITION_BIRTH;
                }
            } else {
                const char *name = mir_collection_call_name(inst);
                ASTNode *receiver = name != NULL ? ast_call_argument(inst->expr0, 0) : NULL;
                uint32_t receiver_id = receiver != NULL && receiver->type == AST_IDENTIFIER
                    ? ast_identifier_binding_syntax_id(receiver) : 0;
                fact = mir_routine_collection_ownership_fact(routine, receiver_id);
                if (pgy_collection_owned_local_fact_tracked(fact)
                    && name != NULL && strcmp(name, "ArrayDropOwnedStrings") == 0) {
                    failure_stage = "owned-drop-receipt";
                    failure_binding = receiver_id;
                    uint32_t effect = 0, issued_receiver = 0, issued_source = 0;
                    if (inst->kind != MIR_INST_STMT || ast_call_arg_count(inst->expr0) != 1
                        || ast_call_semantic_callee_decl_id(inst->expr0) != 0
                        || ast_call_semantic_callee_value_binding_id(inst->expr0) != 0
                        || !ast_call_semantic_collection_effect(inst->expr0,
                            &effect, &issued_receiver, &issued_source)
                        || effect != PGY_COLLECTION_EFFECT_DROP
                        || issued_receiver != receiver_id || issued_source != 0
                        || !mir_collection_receipt_shape_ready(inst, receiver_id)
                        || inst->collection_ownership_effect_kind != PGY_COLLECTION_EFFECT_DROP)
                        goto done;
                    op.kind = PGY_COLLECTION_TRANSITION_DROP;
                    op.binding_syntax_id = receiver_id;
                    op.syntax_id = ast_node_stable_id(inst->expr0);
                } else if (pgy_collection_owned_local_fact_tracked(fact)
                    && name != NULL
                    && (strcmp(name, "ArrayPushOwnedString") == 0
                        || strcmp(name, "ArrayPush") == 0)
                    && inst->has_collection_ownership_receipt) {
                    failure_stage = "owned-string-push-receipt";
                    failure_binding = receiver_id;
                    uint32_t effect = 0, issued_receiver = 0,
                        issued_source = 0;
                    if (inst->kind != MIR_INST_STMT
                        || ast_call_arg_count(inst->expr0) != 2
                        || ast_call_semantic_callee_decl_id(inst->expr0) != 0
                        || ast_call_semantic_callee_value_binding_id(
                            inst->expr0) != 0
                        || !ast_call_semantic_collection_effect(inst->expr0,
                            &effect, &issued_receiver, &issued_source)
                        || effect != PGY_COLLECTION_EFFECT_OWNED_STRING_PUSH
                        || issued_receiver != receiver_id
                        || inst->collection_ownership_source_binding_id
                            != issued_source
                        || (strcmp(name, "ArrayPushOwnedString") == 0
                            ? issued_source != 0 : issued_source == 0)
                        || !mir_collection_receipt_shape_ready(
                            inst, receiver_id)
                        || inst->collection_ownership_effect_kind !=
                            PGY_COLLECTION_EFFECT_OWNED_STRING_PUSH)
                        goto done;
                    op.kind = PGY_COLLECTION_TRANSITION_OWNED_STRING_PUSH;
                    op.binding_syntax_id = receiver_id;
                    op.syntax_id = ast_node_stable_id(inst->expr0);
                } else if (pgy_collection_owned_local_fact_tracked(fact)
                    && name != NULL
                    && strcmp(name, "ArraySetOwnedString") == 0) {
                    failure_stage = "owned-string-set-receipt";
                    failure_binding = receiver_id;
                    uint32_t effect = 0, issued_receiver = 0,
                        issued_source = 0;
                    if (inst->kind != MIR_INST_STMT
                        || ast_call_arg_count(inst->expr0) != 3) {
                        failure_stage = "owned-string-set-statement";
                        goto done;
                    }
                    if (ast_call_semantic_callee_decl_id(inst->expr0) != 0
                        || ast_call_semantic_callee_value_binding_id(
                            inst->expr0) != 0) {
                        failure_stage = "owned-string-set-target";
                        goto done;
                    }
                    if (!ast_call_semantic_collection_effect(inst->expr0,
                            &effect, &issued_receiver, &issued_source)) {
                        failure_stage = "owned-string-set-missing-semantic-receipt";
                        goto done;
                    }
                    if (effect != PGY_COLLECTION_EFFECT_OWNED_STRING_SET) {
                        failure_stage = "owned-string-set-semantic-effect";
                        goto done;
                    }
                    if (issued_receiver != receiver_id) {
                        failure_stage = "owned-string-set-semantic-receiver";
                        goto done;
                    }
                    if (issued_source != 0) {
                        failure_stage = "owned-string-set-semantic-source";
                        goto done;
                    }
                    if (!mir_collection_receipt_shape_ready(inst, receiver_id)) {
                        failure_stage = "owned-string-set-shape";
                        goto done;
                    }
                    if (inst->collection_ownership_effect_kind !=
                            PGY_COLLECTION_EFFECT_OWNED_STRING_SET) {
                        failure_stage = "owned-string-set-mir-receipt";
                        goto done;
                    }
                    op.kind = PGY_COLLECTION_TRANSITION_OWNED_STRING_SET;
                    op.binding_syntax_id = receiver_id;
                    op.syntax_id = ast_node_stable_id(inst->expr0);
                } else if (pgy_collection_owned_local_fact_tracked(fact)
                    && name != NULL && strcmp(name, "ArrayPop") == 0
                    && inst->collection_ownership_effect_kind
                        == PGY_COLLECTION_EFFECT_OWNED_STRING_POP) {
                    failure_stage = "owned-string-pop-receipt";
                    failure_binding = receiver_id;
                    uint32_t effect = 0, issued_receiver = 0,
                        issued_source = 0;
                    if (inst->kind != MIR_INST_STMT
                        || ast_call_arg_count(inst->expr0) != 1
                        || ast_call_semantic_callee_decl_id(inst->expr0) != 0
                        || ast_call_semantic_callee_value_binding_id(
                            inst->expr0) != 0
                        || !ast_call_semantic_collection_effect(inst->expr0,
                            &effect, &issued_receiver, &issued_source)
                        || effect != PGY_COLLECTION_EFFECT_OWNED_STRING_POP
                        || issued_receiver != receiver_id
                        || issued_source != 0
                        || !mir_collection_receipt_shape_ready(
                            inst, receiver_id))
                        goto done;
                    op.kind = PGY_COLLECTION_TRANSITION_OWNED_STRING_POP;
                    op.binding_syntax_id = receiver_id;
                    op.syntax_id = ast_node_stable_id(inst->expr0);
                } else if (inst->has_collection_ownership_receipt
                    && pgy_collection_owned_local_fact_tracked(
                        mir_routine_collection_ownership_fact(routine,
                            inst->collection_ownership_receiver_binding_id)))
                {
                    failure_stage = "owned-orphan-receipt";
                    failure_binding =
                        inst->collection_ownership_receiver_binding_id;
                    goto done;
                }
            }
            if (op.kind != 0) operations[next_operation++] = op;
        }
        blocks[b].operation_count = next_operation - blocks[b].operation_start;
    }
    PgyCollectionTransitionView view = {
        .function_syntax_id = routine->source_syntax_id,
        .bindings = bindings,
        .binding_count = binding_count,
        .blocks = blocks,
        .block_count = routine->block_count,
        .predecessors = predecessors,
        .predecessor_count = predecessor_count,
        .operations = operations,
        .operation_count = next_operation,
        .entry_block = routine->entry_block,
        .retirements = retirements,
        .retirement_count = next_retirement
    };
    valid = pgy_collection_owned_local_transitions_validate(&view, error_message);
done:
    free(bindings); free(blocks); free(operations); free(retirements);
    free(predecessors);
    if (!valid && error_message != NULL && *error_message == NULL)
        return mir_collection_transition_error(routine, error_message, failure_binding, failure_stage);
    return valid;
}
