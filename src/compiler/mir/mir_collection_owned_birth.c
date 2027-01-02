#include "mir_branch_collection_transitions_shared.h"

bool
mir_collection_empty_birth_error(const MIRRoutine *routine,
                                 char **error_message,
                                 uint32_t binding_syntax_id,
                                 size_t block_id,
                                 size_t instruction_id,
                                 const MIRInstruction *inst,
                                 const MIRCollectionOwnershipFact *fact,
                                 MIRCollectionTransitionState state)
{
    if (error_message != NULL) {
        const MIRSourceLocalType *local =
            mir_routine_source_local_type_fact_by_binding_syntax_id(
                routine, binding_syntax_id);
        const ASTNode *declaration = inst != NULL ? inst->ast : NULL;
        const ASTNode *initializer = inst != NULL ? inst->expr0 : NULL;
        const ASTNode *decl_initializer = declaration != NULL
            && declaration->type == AST_LET_DECL
            ? ast_let_initializer(declaration) : NULL;
        const ASTNode *decl_type = declaration != NULL
            && declaration->type == AST_LET_DECL
            ? ast_let_type(declaration) : NULL;
        const ASTNode *site = initializer != NULL
            ? initializer : declaration;
        char detail[1024];
        snprintf(detail, sizeof(detail),
            "MIR collection ownership transition is invalid "
            "(routine=%s binding=%u local=%s stage=invalid-empty-birth"
            " block=%zu instruction=%zu state=%u inst_kind=%u decl_emit=%u"
            " inst_binding=%u source=%u fact_origin=%u fact_source=%u"
            " local_type=%s ast_kind=%u ast_id=%u initializer_same=%u"
            " type_same=%u initializer_kind=%u initializer_count=%zu"
            " initializer_id=%u line=%u column=%u path=%s)",
            routine != NULL && routine->name != NULL
                ? routine->name : "<unknown>",
            binding_syntax_id,
            local != NULL && local->name != NULL
                ? local->name : "<unknown>",
            block_id, instruction_id, (unsigned)state,
            inst != NULL ? (unsigned)inst->kind : 0,
            inst != NULL && inst->requires_source_local_decl_emit ? 1u : 0u,
            inst != NULL ? inst->binding_syntax_id : 0,
            inst != NULL ? inst->source_stable_id : 0,
            fact != NULL ? (unsigned)fact->origin : 0,
            fact != NULL ? fact->origin_syntax_id : 0,
            local != NULL && local->type_name != NULL
                ? local->type_name : "<unknown>",
            declaration != NULL ? (unsigned)declaration->type : 0,
            declaration != NULL ? ast_node_stable_id(declaration) : 0,
            initializer != NULL && initializer == decl_initializer ? 1u : 0u,
            inst != NULL && inst->expr1 != NULL
                && inst->expr1 == decl_type ? 1u : 0u,
            initializer != NULL ? (unsigned)initializer->type : 0,
            initializer != NULL && initializer->type == AST_ARRAY_LITERAL
                ? ast_array_literal_count(initializer) : 0,
            initializer != NULL ? ast_node_stable_id(initializer) : 0,
            site != NULL ? site->line : 0,
            site != NULL ? site->column : 0,
            site != NULL && site->origin_path != NULL
                ? site->origin_path : "<unknown>");
        *error_message = pergyra_strdup(detail);
    }
    return false;
}

bool
mir_collection_born_each_turn(const MIRRoutine *routine, const MIRInstruction *birth, size_t block_id)
{
    for (size_t b = 0; b < routine->block_count; b++)
        for (size_t i = 0; i < routine->blocks[b].instruction_count; i++) {
            const MIRInstruction *other = &routine->blocks[b].instructions[i];
            if (other != birth && other->kind == MIR_INST_DEF && other->ast == birth->ast)
                return false;
        }
    bool *seen = calloc(routine->block_count, sizeof(*seen));
    bool repeats = false;
    if (seen == NULL)
        return false;
    for (bool grew = true; grew && !repeats;) {
        grew = false;
        for (size_t b = 0; b < routine->block_count; b++) {
            const MIRBasicBlock *block = &routine->blocks[b];
            const size_t next[2] = {block->succ_true, block->succ_false};
            const bool has[2] = {block->has_succ_true, block->has_succ_false};
            if (b != block_id && !seen[b])
                continue;
            for (size_t k = 0; k < 2; k++) {
                if (!has[k] || next[k] >= routine->block_count)
                    continue;
                repeats |= next[k] == block_id;
                grew |= !seen[next[k]];
                seen[next[k]] = true;
            }
        }
    }
    free(seen);
    return repeats;
}

bool
mir_collection_owned_birth_ready(const MIRRoutine *routine, const MIRInstruction *inst,
                                const MIRCollectionOwnershipFact *fact)
{
    ASTNode *call = inst != NULL ? inst->expr0 : NULL;
    const MIRSourceLocalType *target = fact != NULL
        ? mir_routine_source_local_type_fact_by_binding_syntax_id(routine, fact->binding_syntax_id) : NULL;
    if (inst == NULL || fact == NULL || inst->kind != MIR_INST_DEF
        || inst->source_stable_id != fact->binding_syntax_id
        || inst->binding_syntax_id != fact->binding_syntax_id
        || call == NULL || target == NULL)
        return false;
    if (fact->origin == PGY_COLLECTION_ORIGIN_OWNED_LITERAL) {
        return call->type == AST_ARRAY_LITERAL
            && ast_array_literal_count(call) != 0
            && ast_node_stable_id(call) == fact->origin_syntax_id
            && target->type_name != NULL
            && strcmp(target->type_name, "Array<String>") == 0
            && target->initializer_collection_producer == 0
            && target->initializer_call_syntax_id == 0
            && target->initializer_call_value_type_name == NULL;
    }
    if (fact->origin == PGY_COLLECTION_ORIGIN_CALL_RESULT) {
        if (call->type != AST_CALL
            || !ast_call_semantic_callee_declared_callable(call)
            || ast_call_semantic_callee_decl_id(call)
                != fact->origin_syntax_id
            || ast_call_semantic_callee_value_binding_id(call) != 0
            || target->initializer_collection_producer != 3
            || target->initializer_call_syntax_id
                != ast_node_stable_id(call)
            || target->initializer_call_value_type_name == NULL
            || strcmp(target->initializer_call_value_type_name,
                "Array<String>") != 0)
            return false;
        MIRJsonExpressionGraph graph = {0};
        int root = mir_json_expression_graph_build_for_routine(
            &graph, call, routine);
        int call_row = root;
        while (call_row >= 0 && (size_t)call_row < graph.count
            && strcmp(graph.nodes[call_row].kind, "call_argument") == 0)
            call_row = graph.nodes[call_row].left;
        bool ready = call_row >= 0 && (size_t)call_row < graph.count
            && strcmp(graph.nodes[call_row].kind, "call") == 0
            && strcmp(graph.nodes[call_row].call_target_kind,
                ast_call_callee(call)->type == AST_MEMBER_ACCESS
                    ? "member" : "direct") == 0
            && graph.nodes[call_row].call_target_syntax_id
                == fact->origin_syntax_id;
        mir_json_expression_graph_dispose(&graph);
        return ready;
    }
    if (target->initializer_call_syntax_id != fact->origin_syntax_id
        || ast_node_stable_id(call) != target->initializer_call_syntax_id
        || target->initializer_call_value_type_name == NULL
        || strcmp(target->initializer_call_value_type_name, "Array<String>") != 0)
        return false;
    uint32_t producer = fact->origin == PGY_COLLECTION_ORIGIN_MAP_KEYS ? 1 : 2;
    if (target->initializer_collection_producer != producer) return false;
    MIRJsonExpressionGraph graph = {0};
    int root = mir_json_expression_graph_build_for_routine(&graph, call, routine);
    bool ready = false;
    if (root >= 0 && (size_t)root < graph.count
        && strcmp(graph.nodes[root].kind, "call_argument") == 0) {
        int call_row = graph.nodes[root].left;
        if (call_row >= 0 && (size_t)call_row < graph.count) {
            const MIRJsonExpressionGraphNode *node = &graph.nodes[call_row];
            int callee_row = node->left;
            while (callee_row >= 0 && (size_t)callee_row < graph.count
                && strcmp(graph.nodes[callee_row].kind, "generic_callee") == 0)
                callee_row = graph.nodes[callee_row].left;
            ready = strcmp(node->kind, "call") == 0
                && strcmp(node->call_target_kind, "direct") == 0
                && node->call_target_syntax_id == 0
                && strcmp(node->call_target_name, producer == 1 ? "MapKeys" : "Clone") == 0
                && callee_row >= 0 && (size_t)callee_row < graph.count
                && graph.nodes[callee_row].binding_syntax_id == 0
                && strcmp(graph.nodes[callee_row].binding_kind, "none") == 0;
        }
    }
    mir_json_expression_graph_dispose(&graph);
    return ready;
}

/* The existing wire has one receipt per statement. Walk only children that
 * the expression evaluates now: a lambda body, for example, belongs to its
 * later invocation. Collection-effect facts are the call-identity owner, so
 * expression-graph serialization coverage is not a safety prerequisite. */
static bool
mir_collection_owned_evaluated_calls_ready(const MIRRoutine *routine,
                                            ASTNode *expression,
                                            bool root_call)
{
    if (expression == NULL)
        return true;
    switch (expression->type) {
    case AST_CALL: {
        ASTNode *callee = ast_call_callee(expression);
        uint32_t effect = 0, receiver = 0, source = 0;
        bool has_effect = ast_call_semantic_collection_effect(
            expression, &effect, &receiver, &source);
        bool named_owned_drop = callee != NULL
            && callee->type == AST_IDENTIFIER
            && ast_identifier_name(callee) != NULL
            && strcmp(ast_identifier_name(callee),
                "ArrayDropOwnedStrings") == 0
            && !ast_call_semantic_callee_declared_callable(expression)
            && ast_call_semantic_callee_value_binding_id(expression) == 0;
        if (named_owned_drop
            && (!has_effect || effect != PGY_COLLECTION_EFFECT_DROP
                || receiver == 0 || source != 0))
            return false;
        if (has_effect && effect == PGY_COLLECTION_EFFECT_DROP) {
            const MIRCollectionOwnershipFact *fact =
                mir_routine_collection_ownership_fact(routine, receiver);
            if (receiver == 0 || source != 0
                || (pgy_collection_owned_local_fact_tracked(fact)
                    && !root_call))
                return false;
        }
        if (!mir_collection_owned_evaluated_calls_ready(
                routine, callee, false))
            return false;
        for (size_t i = 0; i < ast_call_arg_count(expression); i++)
            if (!mir_collection_owned_evaluated_calls_ready(
                    routine, ast_call_argument(expression, i), false))
                return false;
        return true;
    }
    case AST_BINARY:
        return mir_collection_owned_evaluated_calls_ready(
                routine, ast_binary_left(expression), false)
            && mir_collection_owned_evaluated_calls_ready(
                routine, ast_binary_right(expression), false);
    case AST_UNARY:
        return mir_collection_owned_evaluated_calls_ready(
            routine, ast_unary_operand(expression), false);
    case AST_MEMBER_ACCESS:
        return mir_collection_owned_evaluated_calls_ready(
            routine, ast_member_object(expression), false);
    case AST_ARRAY_ACCESS:
        return mir_collection_owned_evaluated_calls_ready(
                routine, ast_array_access_array(expression), false)
            && mir_collection_owned_evaluated_calls_ready(
                routine, ast_array_access_index(expression), false);
    case AST_ARRAY_LITERAL:
        for (size_t i = 0; i < ast_array_literal_count(expression); i++)
            if (!mir_collection_owned_evaluated_calls_ready(
                    routine, ast_array_literal_element(expression, i), false))
                return false;
        return true;
    case AST_TUPLE_LITERAL:
        for (size_t i = 0; i < ast_tuple_literal_count(expression); i++)
            if (!mir_collection_owned_evaluated_calls_ready(
                    routine, ast_tuple_literal_element(expression, i), false))
                return false;
        return true;
    case AST_MAP_LITERAL:
        for (size_t i = 0; i < ast_map_literal_count(expression); i++)
            if (!mir_collection_owned_evaluated_calls_ready(
                    routine, ast_map_literal_key(expression, i), false)
                || !mir_collection_owned_evaluated_calls_ready(
                    routine, ast_map_literal_value(expression, i), false))
                return false;
        return true;
    case AST_SET_LITERAL:
        for (size_t i = 0; i < ast_set_literal_count(expression); i++)
            if (!mir_collection_owned_evaluated_calls_ready(
                    routine, ast_set_literal_element(expression, i), false))
                return false;
        return true;
    case AST_CAST:
        return mir_collection_owned_evaluated_calls_ready(
            routine, ast_cast_operand(expression), false);
    case AST_TYPE_TEST:
        return mir_collection_owned_evaluated_calls_ready(
            routine, ast_type_test_operand(expression), false);
    case AST_ASSIGNMENT:
        return mir_collection_owned_evaluated_calls_ready(
                routine, ast_assignment_target(expression), false)
            && mir_collection_owned_evaluated_calls_ready(
                routine, ast_assignment_value(expression), false);
    case AST_AWAIT_EXPR:
        return mir_collection_owned_evaluated_calls_ready(
            routine, ast_await_expression(expression), false);
    case AST_CHANNEL_SEND:
        return mir_collection_owned_evaluated_calls_ready(
                routine, ast_channel_send_channel(expression), false)
            && mir_collection_owned_evaluated_calls_ready(
                routine, ast_channel_send_value(expression), false);
    case AST_CHANNEL_RECV:
        return mir_collection_owned_evaluated_calls_ready(
            routine, ast_channel_recv_channel(expression), false);
    case AST_SPAWN_EXPR:
        if (!mir_collection_owned_evaluated_calls_ready(
                routine, ast_spawn_function(expression), false))
            return false;
        for (size_t i = 0; i < ast_spawn_arg_count(expression); i++)
            if (!mir_collection_owned_evaluated_calls_ready(
                    routine, ast_spawn_argument(expression, i), false))
                return false;
        return true;
    case AST_EVENT_SUBSCRIBE:
    case AST_EVENT_UNSUBSCRIBE:
        return mir_collection_owned_evaluated_calls_ready(
                routine, ast_event_op_event(expression), false)
            && mir_collection_owned_evaluated_calls_ready(
                routine, ast_event_op_handler(expression), false);
    case AST_EVENT_INVOKE:
        if (!mir_collection_owned_evaluated_calls_ready(
                routine, ast_event_invoke_event(expression), false))
            return false;
        for (size_t i = 0; i < ast_event_invoke_arg_count(expression); i++)
            if (!mir_collection_owned_evaluated_calls_ready(
                    routine, ast_event_invoke_argument(expression, i), false))
                return false;
        return true;
    case AST_LAMBDA_EXPR:
        return true; /* Constructing a closure does not execute its body. */
    case AST_IDENTIFIER:
    case AST_NUMBER:
    case AST_STRING:
    case AST_BOOLEAN:
        return true;
    default:
        return false;
    }
}

bool
mir_collection_owned_nested_calls_ready(const MIRRoutine *routine,
                                         ASTNode *expression)
{
    return mir_collection_owned_evaluated_calls_ready(
        routine, expression, true);
}

bool
mir_collection_evaluated_expression_roots(const MIRRoutine *routine,
                                          const MIRInstruction *inst,
                                          ASTNode *roots[2])
{
    if (!mir_instruction_evaluation_roots(routine, inst, roots))
        return false;
    if (!mir_instruction_source_is_defer_stmt(inst))
        return true;

    roots[0] = NULL;
    roots[1] = NULL;
    if (inst->arg0 == NULL)
        return false;
    if (strcmp(inst->arg0, "Assign") == 0) {
        roots[0] = mir_defer_assignment_value_fact(inst);
        roots[1] = mir_defer_assignment_target_fact(inst);
        return roots[0] != NULL && roots[1] != NULL;
    }
    if (strcmp(inst->arg0, "Log") == 0) {
        roots[0] = mir_defer_log_expression_fact(inst);
        return roots[0] != NULL;
    }
    if (strcmp(inst->arg0, "Call") == 0) {
        roots[0] = mir_defer_call_expression_fact(inst);
        return roots[0] != NULL;
    }
    return false;
}

bool
mir_collection_terminal_return_block(const MIRBasicBlock *block)
{
    bool normal_return = false;
    if (block == NULL)
        return false;
    for (size_t i = 0; i < block->instruction_count; i++)
        normal_return |= block->instructions[i].kind == MIR_INST_RETURN;
    return !block->has_succ_true && !block->has_succ_false
        && !block->has_cleanup_succ && !block->has_rollback_succ
        && !block->has_invalidation_succ && normal_return;
}

bool
mir_collection_retirement_append(
    PgyCollectionTransitionRetirement **rows, size_t *count,
    size_t *capacity, PgyCollectionTransitionRetirement row)
{
    if (*count == *capacity) {
        size_t next = *capacity == 0 ? 8 : *capacity * 2;
        if (next < *capacity || next > SIZE_MAX / sizeof(**rows))
            return false;
        void *grown = realloc(*rows, next * sizeof(**rows));
        if (grown == NULL)
            return false;
        *rows = grown;
        *capacity = next;
    }
    (*rows)[(*count)++] = row;
    return true;
}

bool
mir_collection_deferred_drop_binding(const MIRRoutine *routine,
                                     const MIRInstruction *part_inst,
                                     uint32_t *binding_out)
{
    ASTNode *call = mir_defer_call_expression_fact(part_inst);
    uint32_t kind = 0, receipt_binding = 0, source = 0;
    *binding_out = 0;
    if (call == NULL)
        return true;
    ASTNode *callee = ast_call_callee(call);
    ASTNode *receiver = ast_call_arg_count(call) > 0
        ? ast_call_argument(call, 0) : NULL;
    uint32_t receiver_binding = receiver != NULL
            && receiver->type == AST_IDENTIFIER
        ? ast_identifier_binding_syntax_id(receiver) : 0;
    bool release_call = callee != NULL && callee->type == AST_IDENTIFIER
        && ast_identifier_binding_syntax_id(callee) == 0
        && ast_call_semantic_callee_is_stdlib(call)
        && ast_call_semantic_callee_decl_id(call) == 0
        && ast_call_semantic_callee_value_binding_id(call) == 0
        && !ast_call_semantic_callee_declared_callable(call)
        && ast_call_arg_count(call) == 1
        && strcmp(ast_identifier_name(callee),
            "ArrayDropOwnedStrings") == 0;
    bool receipt = ast_call_semantic_collection_effect(
        call, &kind, &receipt_binding, &source);
    const MIRCollectionOwnershipFact *receiver_fact =
        mir_routine_collection_ownership_fact(routine, receiver_binding);
    const MIRCollectionOwnershipFact *receipt_fact = receipt
        ? mir_routine_collection_ownership_fact(routine, receipt_binding)
        : NULL;
    if (!release_call
        && !pgy_collection_owned_local_fact_tracked(receipt_fact))
        return true;
    if (!pgy_collection_owned_local_fact_tracked(receiver_fact)
        || receipt_fact != receiver_fact || !release_call || !receipt
        || kind != PGY_COLLECTION_EFFECT_DROP
        || receipt_binding != receiver_binding || source != 0
        || receiver_fact->disposition
            != PGY_COLLECTION_DISPOSITION_RETIRED
        || ast_node_stable_id(call) == 0)
        return false;
    *binding_out = receiver_binding;
    return true;
}
