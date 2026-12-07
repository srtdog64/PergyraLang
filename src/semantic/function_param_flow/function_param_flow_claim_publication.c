#include "function_param_flow_claim_publication_shared.h"

static size_t function_param_flow_claim_node_hash(const ASTNode *node)
{
    uint64_t value = (uint64_t)(uintptr_t)node;
    value ^= value >> 33;
    value *= UINT64_C(0xff51afd7ed558ccd);
    value ^= value >> 33;
    return (size_t)value;
}

static bool function_param_flow_claim_node_index_rebuild(
    FunctionParamFlowIndexClaims *claims, size_t expected_count)
{
    if (claims == NULL || expected_count == 0) return false;
    size_t capacity = claims->node_index_capacity;
    if (capacity != 0 &&
        expected_count <= capacity - capacity / 4)
        return true;
    if (capacity == 0) capacity = 32;
    while (expected_count > capacity - capacity / 4) {
        if (capacity > SIZE_MAX / 2) return false;
        capacity *= 2;
    }
    if (capacity > SIZE_MAX / sizeof(*claims->node_index_slots))
        return false;
    size_t *slots = calloc(capacity, sizeof(*slots));
    if (slots == NULL) return false;
    size_t mask = capacity - 1;
    for (size_t ordinal = 0; ordinal < claims->count; ordinal++) {
        const ASTNode *node = claims->rows[ordinal].node;
        if (node == NULL) {
            free(slots);
            return false;
        }
        size_t slot = function_param_flow_claim_node_hash(node) & mask;
        while (slots[slot] != 0) {
            size_t prior = slots[slot] - 1;
            if (prior >= claims->count || claims->rows[prior].node == node) {
                free(slots);
                return false;
            }
            slot = (slot + 1) & mask;
        }
        slots[slot] = ordinal + 1;
    }
    free(claims->node_index_slots);
    claims->node_index_slots = slots;
    claims->node_index_capacity = capacity;
    return true;
}

bool function_param_flow_claim_find_ordinal(
    const FunctionParamFlowIndexClaims *claims, const ASTNode *node,
    size_t *ordinal)
{
    if (ordinal == NULL) return false;
    *ordinal = SIZE_MAX;
    if (claims == NULL || node == NULL || claims->node_index_capacity == 0 ||
        claims->node_index_slots == NULL)
        return false;
    size_t mask = claims->node_index_capacity - 1;
    size_t slot = function_param_flow_claim_node_hash(node) & mask;
    for (size_t probe = 0; probe < claims->node_index_capacity; probe++) {
        size_t stored = claims->node_index_slots[slot];
        if (stored == 0) return true;
        size_t at = stored - 1;
        if (at >= claims->count) return false;
        if (claims->rows[at].node == node) {
            *ordinal = at;
            return true;
        }
        slot = (slot + 1) & mask;
    }
    return false;
}

bool function_param_flow_claim_capture(SemanticContext *ctx,
    FunctionParamFlowIndexClaims *claims, ASTNode *node, bool semantic)
{
    if (claims == NULL || claims->failed || node == NULL) return false;
    FunctionParamFlowIndexClaim *row = NULL;
    size_t existing = SIZE_MAX;
    if (!function_param_flow_claim_node_index_rebuild(claims,
            claims->count + 1) ||
        !function_param_flow_claim_find_ordinal(claims, node, &existing)) {
        claims->failed = true;
        function_param_flow_fail(ctx->function_param_flow_summaries, node,
            "index claim identity projection is unavailable or stale");
        return false;
    }
    if (existing != SIZE_MAX) {
        row = &claims->rows[existing];
        if (!semantic || row->semantic_promoted) return true;
        goto promote;
    }
    bool supported = false;
    size_t children = function_param_flow_claim_child_count(node, &supported);
    if (!supported) {
        claims->failed = true; function_param_flow_fail(ctx->function_param_flow_summaries, node, "index claim syntax topology is unsupported"); return false;
    }
    if (children > SIZE_MAX / sizeof(ASTNode *)) {
        claims->failed = true; function_param_flow_fail(ctx->function_param_flow_summaries, node, "index claim child storage is missing or its count is not addressable"); return false;
    }
    if (claims->count >= SIZE_MAX / sizeof(*claims->rows)) {
        claims->failed = true; function_param_flow_fail(ctx->function_param_flow_summaries, node, "index claim size overflow"); return false;
    }
    FunctionParamFlowIndexClaim *rows = realloc(claims->rows, (claims->count + 1) * sizeof(*rows));
    if (rows == NULL) { claims->failed = true; function_param_flow_fail(ctx->function_param_flow_summaries, node, "index claim allocation failed"); return false; }
    claims->rows = rows;
    size_t ordinal = claims->count++;
    row = &rows[ordinal];
    claims->generation++;
    *row = (FunctionParamFlowIndexClaim){.node = node, .id = ast_node_stable_id(node), .shape = node->type,
        .child_count = children, .control_step_ordinal = SIZE_MAX, .control_root_ordinal = SIZE_MAX};
    {
        size_t mask = claims->node_index_capacity - 1;
        size_t slot = function_param_flow_claim_node_hash(node) & mask;
        while (claims->node_index_slots[slot] != 0)
            slot = (slot + 1) & mask;
        claims->node_index_slots[slot] = ordinal + 1;
    }
    row->children = children == 0 ? NULL : calloc(children, sizeof(*row->children));
    row->child_ids = children == 0 ? NULL : calloc(children, sizeof(*row->child_ids));
    row->child_claim_ordinals = children == 0 ? NULL : malloc(children * sizeof(*row->child_claim_ordinals));
    if (children != 0 && (row->children == NULL || row->child_ids == NULL || row->child_claim_ordinals == NULL)) {
        claims->failed = true; function_param_flow_fail(ctx->function_param_flow_summaries, node, "index claim edge allocation failed"); return false;
    }
    for (size_t c = 0; c < children; c++) {
        row->children[c] = function_param_flow_claim_child(node, c);
        row->child_ids[c] = ast_node_stable_id(row->children[c]);
        row->child_claim_ordinals[c] = SIZE_MAX;
    }
    if (node->type == AST_IDENTIFIER) row->binding = ast_identifier_binding_syntax_id(node);
    if (node->type == AST_LET_DECL) row->local_alias = ast_let_is_alias(node);
    if (node->type == AST_MATCH_CASE) row->match_family = ast_match_case_semantic_subject_family(node);
    if (node->type == AST_BINARY) row->syntax_operator = node->data.binary.op.type;
    if (node->type == AST_UNARY) row->syntax_operator = node->data.unary.op.type;
    if (node->type == AST_PARALLEL_BLOCK) row->parallel_join = ast_parallel_is_join_form(node);
    if (node->type == AST_BOOLEAN) row->syntax_literal_flags = ast_boolean_value(node);
    if (node->type == AST_NUMBER) {
        row->syntax_number = ast_number_value(node);
        row->syntax_long = ast_number_exact_long_value(node);
        row->syntax_literal_flags = ast_number_is_long(node) | (ast_number_is_float(node) << 1) | (ast_number_is_duration(node) << 2);
    }
    const char *syntax_name = node->type == AST_IDENTIFIER ? ast_identifier_name(node) :
        node->type == AST_MEMBER_ACCESS ? ast_member_name(node) :
        node->type == AST_TYPE ? ast_type_name(node) : node->type == AST_STRING ? ast_string_value(node) : NULL;
    row->syntax_name = syntax_name == NULL ? NULL : pergyra_strdup(syntax_name);
    if (syntax_name != NULL && row->syntax_name == NULL) { claims->failed = true; return false; }
    if (node->type == AST_TYPE || node->type == AST_CALL) {
        GenericParams *args = node->type == AST_TYPE ? ast_type_generic_args(node) : ast_call_generic_args(node);
        row->generic_name_count = args == NULL ? 0 : args->count;
        if (row->generic_name_count > SIZE_MAX / sizeof(*row->generic_names)) { claims->failed = true; return false; }
        row->generic_names = row->generic_name_count == 0 ? NULL : calloc(row->generic_name_count, sizeof(*row->generic_names));
        if (row->generic_name_count != 0 && row->generic_names == NULL) { claims->failed = true; return false; }
        for (size_t p = 0; p < row->generic_name_count; p++) {
            row->generic_names[p] = pergyra_strdup(args->params[p]->name);
            if (row->generic_names[p] == NULL) { claims->failed = true; return false; }
        }
    }
    if (node->type == AST_CAST || node->type == AST_TYPE_TEST) {
        const char *target = node->type == AST_CAST ? ast_cast_target_type(node) : ast_type_test_target_type(node);
        row->cast_target = target == NULL ? NULL : pergyra_strdup(target);
        if (target != NULL && row->cast_target == NULL) { claims->failed = true; return false; }
    }
    if (!semantic) return row->id != 0;
promote:
    claims->generation++;
    row->semantic_promoted = true;
    row->execution_present = semantic_param_publication_execution(ctx, node, &row->reachable);
    row->physical_value = semantic_param_publication_value_is_physical_scalar(ctx, node);
    row->unit_enum_selection = node->type == AST_MEMBER_ACCESS &&
        semantic_param_publication_checked_unit_enum_selection(ctx, node);
    SemanticPublishedValue value = semantic_param_publication_value(ctx, node);
    row->value_ready = value.ok;
    row->value_meta = value.ok && value.meta;
    row->value_origin_ready = value.ok && value.origin_ready;
    row->value_type = value.type;
    row->slot_token_operand = semantic_param_publication_slot_token_operand(ctx, node);
    if (node->type == AST_LET_DECL) row->channel_binding = semantic_param_publication_channel_binding(ctx, node);
    if (node->type == AST_LET_DECL) row->empty_collection_binding = semantic_param_publication_empty_collection_binding(ctx, node);
    if (node->type == AST_LET_DECL || node->type == AST_LET_DESTRUCTURE) {
        SemanticPublishedSlotBirth birth;
        row->owned_slot_binding = semantic_param_publication_owned_slot_binding(ctx, node, &birth);
    }
    if (node->type == AST_CALL) {
        row->call_argument_count = ast_call_arg_count(node);
        if (row->call_argument_count > SIZE_MAX / sizeof(*row->call_arguments)) {
            claims->failed = true;
            function_param_flow_fail(ctx->function_param_flow_summaries, node,
                "call argument claim size overflow");
            return false;
        }
        row->call_arguments = row->call_argument_count == 0 ? NULL :
            calloc(row->call_argument_count, sizeof(*row->call_arguments));
        if (row->call_argument_count != 0 && row->call_arguments == NULL) {
            claims->failed = true;
            function_param_flow_fail(ctx->function_param_flow_summaries, node,
                "call argument claim allocation failed");
            return false;
        }
        for (size_t a = 0; a < row->call_argument_count; a++) {
            ASTNode *actual = ast_call_argument(node, a);
            SemanticPublishedValue actual_value =
                semantic_param_publication_value(ctx, actual);
            FunctionParamFlowCallArgumentClaim *argument =
                &row->call_arguments[a];
            argument->admitted =
                semantic_param_publication_checked_argument(ctx, node, a) &&
                actual_value.ok;
            argument->callee = semantic_param_publication_callee(ctx, node, a);
            argument->formal = SIZE_MAX;
            argument->physical =
                semantic_param_publication_value_is_physical_scalar(ctx, actual);
            if (argument->callee != NULL &&
                !semantic_param_publication_formal_for_actual(
                    ctx, node, a, &argument->formal)) {
                claims->failed = true;
                function_param_flow_fail(ctx->function_param_flow_summaries,
                    node, "call argument formal claim is missing");
                return false;
            }
        }
        row->call_direct_callee =
            semantic_param_publication_direct_callee(ctx, node);
        row->call_receiver_ready =
            semantic_param_publication_instance_receiver(
                ctx, node, &row->call_receiver);
        if (row->call_receiver != NULL) {
            SemanticPublishedValue receiver =
                semantic_param_publication_value(ctx, row->call_receiver);
            row->call_receiver_id = ast_node_stable_id(row->call_receiver);
            row->call_receiver_type =
                receiver.ok && !receiver.meta ? receiver.type : NULL;
        }
        row->call_declared_result = semantic_param_publication_declared_result(
            ctx, node, &row->call_declared_result_type);
        while (function_param_flow_intent_action_callee(
                ctx, node, row->call_intent_action_count) != NULL) {
            if (row->call_intent_action_count == SIZE_MAX) {
                claims->failed = true;
                function_param_flow_fail(ctx->function_param_flow_summaries,
                    node, "intent action claim size overflow");
                return false;
            }
            row->call_intent_action_count++;
        }
        if (row->call_intent_action_count > SIZE_MAX /
                sizeof(*row->call_intent_action_callees)) {
            claims->failed = true;
            function_param_flow_fail(ctx->function_param_flow_summaries,
                node, "intent action claim storage is not addressable");
            return false;
        }
        row->call_intent_action_callees = row->call_intent_action_count == 0
            ? NULL : calloc(row->call_intent_action_count,
                sizeof(*row->call_intent_action_callees));
        row->call_intent_action_callee_ids = row->call_intent_action_count == 0
            ? NULL : calloc(row->call_intent_action_count,
                sizeof(*row->call_intent_action_callee_ids));
        if (row->call_intent_action_count != 0 &&
            (row->call_intent_action_callees == NULL ||
             row->call_intent_action_callee_ids == NULL)) {
            claims->failed = true;
            function_param_flow_fail(ctx->function_param_flow_summaries,
                node, "intent action claim allocation failed");
            return false;
        }
        for (size_t action = 0; action < row->call_intent_action_count;
             action++) {
            ASTNode *callee = function_param_flow_intent_action_callee(
                ctx, node, action);
            uint32_t id = ast_node_stable_id(callee);
            if (callee == NULL || id == 0) {
                claims->failed = true;
                function_param_flow_fail(ctx->function_param_flow_summaries,
                    node, "intent action callee claim is missing");
                return false;
            }
            row->call_intent_action_callees[action] = callee;
            row->call_intent_action_callee_ids[action] = id;
        }
        row->collection_effect_present = ast_call_semantic_collection_effect(node,
            &row->collection_effect_kind, &row->collection_effect_receiver, &row->collection_effect_source);
        row->readfile_result = semantic_param_publication_checked_readfile_independent(ctx, node);
        row->readfile_execution_required = row->readfile_result && row->execution_present && row->reachable;
        if (row->readfile_result) {
            row->readfile_next_plus_one = claims->readfile_first_plus_one;
            claims->readfile_first_plus_one = (size_t)(row - claims->rows) + 1;
        }
        row->readfile_result_projection = row->readfile_result && ast_call_semantic_value_type_name(node) != NULL;
        row->readfile_argument_projection = row->readfile_result && ast_call_argument(node, 0)->type == AST_CALL &&
            ast_call_semantic_value_type_name(ast_call_argument(node, 0)) != NULL;
        row->slot_write = semantic_param_publication_checked_slot_write(ctx, node);
        row->local_owner_constructor = semantic_param_publication_checked_local_owner_constructor(ctx, node);
        row->private_array_push = semantic_param_publication_private_array_push(ctx, node, NULL);
        row->result_relation = semantic_param_publication_checked_result_relation(ctx, node, 0,
            &row->result_depends, &row->external_retains);
        row->backing_relation = semantic_param_publication_checked_backing_relation(ctx, node, 0,
            &row->backing_depends, &row->backing_external_retains);
        if (row->result_relation || row->backing_relation || row->readfile_result) {
            row->result_type_name = pergyra_strdup(row->readfile_result ? "String" : ast_call_semantic_value_type_name(node));
            if (row->result_type_name == NULL) {
                claims->failed = true; function_param_flow_fail(ctx->function_param_flow_summaries, node, "result claim allocation failed"); return false;
            }
        }
    }
    if (node->type == AST_CAST) {
        row->numeric_cast = semantic_param_publication_checked_numeric_cast(ctx, node);
    }
    if (node->type == AST_ASSIGNMENT) {
        ASTNode *target = ast_assignment_target(node);
        row->binding = semantic_param_publication_binding(ctx, target);
        row->assignment_replacement = semantic_param_publication_assignment_replacement(ctx, node);
    }
    return row->id != 0;
}
