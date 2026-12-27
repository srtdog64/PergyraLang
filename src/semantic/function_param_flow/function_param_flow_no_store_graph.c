#include "function_param_flow_program_point_index_owner_shared.h"

bool function_param_flow_no_store_graph_capture(FunctionParamFlowSummaryStore *store,
    ASTNode *decl, FunctionParamFlowInputCapture capture, void *user)
{
    if (store == NULL || decl == NULL || store->failed) return false;
    uint32_t declaration_id = ast_node_stable_id(decl);
    size_t ordinal = function_param_flow_program_point_index_find(
        store, declaration_id);
    bool demand_receipt = capture == NULL && store->solving &&
        store->demand_epoch != 0 && ordinal != SIZE_MAX &&
        ordinal < store->program_point_index_count &&
        store->program_point_indexes[ordinal]->function_decl == decl &&
        store->program_point_indexes[ordinal]->current_no_store_epoch ==
            store->demand_epoch;
    bool sealed_receipt = capture == NULL && !store->solving &&
        ordinal != SIZE_MAX && ordinal < store->program_point_index_count &&
        store->program_point_indexes[ordinal]->function_decl == decl &&
        store->program_point_indexes[ordinal]->no_store_current_at_seal;
    if (demand_receipt || sealed_receipt) {
        if (getenv("PGY_VERIFY_FLOW_CURRENCY_MEMO") == NULL) return true;
        if (!function_param_flow_no_store_graph_replay(
                store, decl, NULL, NULL)) {
            function_param_flow_fail(store, decl,
                "sealed no-store closure receipt diverged from full replay");
            return false;
        }
        return true;
    }

    bool closed = function_param_flow_no_store_graph_replay(
        store, decl, capture, user);
    if (!closed || capture != NULL || store->failed)
        return closed;
    ordinal = function_param_flow_program_point_index_find(
        store, declaration_id);
    if (ordinal != SIZE_MAX && ordinal < store->program_point_index_count &&
        store->program_point_indexes[ordinal]->function_decl == decl) {
        if (store->solving && store->demand_epoch != 0)
            store->program_point_indexes[ordinal]->current_no_store_epoch =
                store->demand_epoch;
        else if (!store->solving)
            store->program_point_indexes[ordinal]->no_store_current_at_seal = true;
    }
    return true;
}

bool function_param_flow_no_store_graph(FunctionParamFlowSummaryStore *store,
    ASTNode *decl)
{
    return function_param_flow_no_store_graph_capture(store, decl, NULL, NULL);
}

bool function_param_flow_backing_required(FunctionParamFlowSummaryStore *store,
    ASTNode *decl, size_t ordinal, bool *required)
{
    if (!semantic_param_publication_return_backing_required(store->ctx, decl, ordinal, required)) return false;
    if (*required) return true;
    bool anchored;
    if (!semantic_param_publication_parameter_is_anchored_handle(store->ctx, decl, ordinal, &anchored)) return false;
    if (!anchored) return true;
    FunctionParamFlowProgramPointIndex *index;
    if (!function_param_flow_program_point_index_build(store, decl, &index)) return false;
    FunctionParamFlowIndexClaims *claims = index->claims;
    if (claims == NULL) return false;
    uint32_t formal = ast_func_param_stable_id(ast_func_param(decl, ordinal));
    for (size_t c = 0; c < claims->count; c++) {
        const FunctionParamFlowIndexClaim *row = &claims->rows[c];
        if (!row->semantic_promoted || row->shape != AST_CALL || row->physical_value ||
            (row->execution_present && !row->reachable) || !row->backing_relation || !row->backing_depends ||
            !row->result_relation || row->result_depends) continue;
        ASTNode *source = ast_call_argument(row->node, 0);
        for (size_t step = 0; source != NULL && step <= claims->count; step++) {
            if (source->type != AST_IDENTIFIER) break;
            uint32_t binding = semantic_param_publication_binding(store->ctx, source);
            if (binding == 0) return false;
            if (binding == formal) { *required = true; return true; }
            ASTNode *alias = NULL;
            for (size_t a = 0; a < claims->count; a++) {
                const FunctionParamFlowIndexClaim *candidate = &claims->rows[a];
                if (candidate->id == binding && candidate->shape == AST_LET_DECL && candidate->local_alias)
                    alias = ast_let_initializer(candidate->node);
            }
            source = alias;
            if (source != NULL && step == claims->count) return false;
        }
    }
    return true;
}

bool function_param_flow_local_replacement(SemanticContext *ctx,
    FunctionParamFlowProgramPointIndex *index, ASTNode *assignment)
{
    if (!semantic_param_publication_assignment_replacement(ctx, assignment)) return false;
    ASTNode *node = ast_assignment_target(assignment);
    if (!function_param_flow_index_claim_record(ctx, index, node)) return false;
    uint32_t binding = semantic_param_publication_binding(ctx, node);
    if (binding == 0 || node->type != AST_IDENTIFIER) return false;
    for (size_t i = 0; i < index->local_count; i++)
        if (binding == index->local_ids[i] && !ast_let_is_alias(index->local_definitions[i]) &&
            binding == ast_node_stable_id(index->local_definitions[i])) return true;
    ASTNode *decl = index->function_decl;
    if (decl == NULL || decl->type != AST_FUNC_DECL || index->function_id == 0 ||
        index->function_id != ast_node_stable_id(decl) ||
        !semantic_param_publication_routine_inputs_current(ctx, decl, true)) return false;
    for (size_t p = 0; p < ast_func_param_count(decl); p++) {
        FuncParam *param = ast_func_param(decl, p);
        if (param == NULL || ast_func_param_stable_id(param) != binding) continue;
        bool anchored;
        /* An own parameter belongs to this call as a by-value one does;
         * reassigning either rebinds local storage, never the caller's. */
        if ((param->mode != PARAM_MODE_DEFAULT && param->mode != PARAM_MODE_OWN) || param->type == NULL ||
            !semantic_param_publication_parameter_is_anchored_handle(ctx, decl, p, &anchored) || anchored)
            return false;
        const Type *type = semantic_type_resolution_lookup_metadata_type_ref(ctx, param->type);
        const char *name = ast_assignment_semantic_binding_type_name(assignment);
        return type != NULL && type != TYPE_UNKNOWN && type->name != NULL && name != NULL &&
            !type_is_slot_handle(type) && !type_is_resource_handle(type) && strcmp(type->name, name) == 0;
    }
    return false;
}
static bool function_param_flow_local_record(FunctionParamFlowProgramPointIndex *index, ASTNode *node)
{
    if (ast_let_is_alias(node)) return true;
    size_t count = index->local_count;
    if (ast_node_stable_id(node) == 0 || count == SIZE_MAX / sizeof(ASTNode *)) return false;
    ASTNode **definitions = realloc(index->local_definitions, (count + 1) * sizeof(*definitions));
    if (definitions == NULL) return false;
    index->local_definitions = definitions;
    uint32_t *ids = realloc(index->local_ids, (count + 1) * sizeof(*ids));
    if (ids == NULL) return false;
    index->local_ids = ids;
    definitions[count] = node;
    ids[count] = ast_node_stable_id(node);
    index->local_count++;
    return true;
}
/* Every local the routine declares, wherever it stands: assigning one rebinds
 * it. The mutable-output walk stops at its first answer, so it records none. */
bool function_param_flow_locals_record(FunctionParamFlowProgramPointIndex *index, ASTNode *node)
{
    if (node == NULL) return true;
    if (node->type == AST_LET_DECL && !function_param_flow_local_record(index, node)) return false;
    bool supported = false;
    size_t count = function_param_flow_claim_child_count(node, &supported);
    for (size_t i = 0; supported && count != SIZE_MAX && i < count; i++)
        if (!function_param_flow_locals_record(index, function_param_flow_claim_child(node, i))) return false;
    return true;
}
/* A HashMap, Set, List or Queue change whose receiver is this routine's own
 * fresh collection: an annotated local whose initializer is the stdlib
 * constructor of its type (the empty collection binding) and that no
 * assignment in the routine rebinds. The change writes storage no caller
 * holds, as a private Array push does. Any later sharing of that local is a
 * call, store or return this walk reaches by itself. Every other actual must
 * be a value the change copies: a physical scalar, or a String the call
 * only borrows. */
static bool function_param_flow_private_collection_change(SemanticContext *ctx,
    const FunctionParamFlowProgramPointIndex *index, ASTNode *call)
{
    size_t stored = 0;
    ASTNode *receiver = ast_call_arg_count(call) == 0 ? NULL : ast_call_argument(call, 0);
    if (!semantic_param_publication_checked_collection_change(ctx, call, &stored) ||
        receiver == NULL || receiver->type != AST_IDENTIFIER || index->claims == NULL ||
        !semantic_param_publication_checked_argument(ctx, call, 0)) return false;
    uint32_t binding = semantic_param_publication_binding(ctx, receiver);
    if (binding == 0 || binding != ast_identifier_binding_syntax_id(receiver)) return false;
    bool fresh = false;
    for (size_t i = 0; i < index->local_count; i++)
        if (index->local_ids[i] == binding && index->local_definitions[i] != NULL &&
            ast_node_stable_id(index->local_definitions[i]) == binding &&
            semantic_param_publication_empty_collection_binding(ctx, index->local_definitions[i])) fresh = true;
    if (!fresh) return false;
    /* The sealed claims cover the whole body. A rebinding anywhere, or an
     * assignment target this rule cannot read, keeps the change a store. */
    for (size_t c = 0; c < index->claims->count; c++) {
        const FunctionParamFlowIndexClaim *row = &index->claims->rows[c];
        if (row->shape != AST_ASSIGNMENT) continue;
        ASTNode *target = row->node == NULL ? NULL : ast_assignment_target(row->node);
        if (target != NULL && (target->type == AST_MEMBER_ACCESS || target->type == AST_ARRAY_ACCESS)) continue;
        if (target == NULL || target->type != AST_IDENTIFIER ||
            ast_identifier_binding_syntax_id(target) == binding) return false;
    }
    for (size_t p = 1; p < ast_call_arg_count(call); p++) {
        ASTNode *arg = ast_call_argument(call, p);
        SemanticPublishedValue value = semantic_param_publication_value(ctx, arg);
        if (!semantic_param_publication_checked_argument(ctx, call, p) || !value.ok || value.meta) return false;
        if (semantic_param_publication_value_is_physical_scalar(ctx, arg)) continue;
        if (!type_equals(value.type, TYPE_STRING) ||
            !semantic_param_publication_argument_borrowed_for_call(ctx, call, p)) return false;
    }
    return true;
}
bool function_param_flow_mutable_output_required(SemanticContext *ctx, ASTNode *decl, FunctionParamFlowProgramPointIndex *index, ASTNode *node)
{
    if (node == NULL) return false;
    if (!function_param_flow_index_claim_record(ctx, index, node)) return true;
    bool reachable;
    if (semantic_param_publication_execution(ctx, node, &reachable) && !reachable) return false;
    switch (node->type) {
    case AST_LET_DECL:
        return function_param_flow_mutable_output_required(ctx, decl, index, ast_let_initializer(node));
    case AST_RETURN: return function_param_flow_mutable_output_required(ctx, decl, index, ast_return_value(node));
    case AST_CALL: {
        ASTNode *receiver = NULL;
        ASTNode *direct = semantic_param_publication_direct_callee(ctx, node);
        if ((direct == NULL && ast_call_semantic_callee_declared_callable(node) &&
             !semantic_param_publication_bodyless_selected_call_current(ctx, node)) ||
            (direct != NULL && !semantic_param_publication_instance_receiver(ctx, node, &receiver))) {
            return true;
        }
        if (receiver != NULL && function_param_flow_mutable_output_required(ctx, decl, index, receiver)) {
            return true;
        }
        if (semantic_param_publication_checked_local_owner_constructor(ctx, node)) {
            for (size_t p = 0; p < ast_call_arg_count(node); p++)
                if (!semantic_param_publication_checked_argument(ctx, node, p) ||
                    function_param_flow_mutable_output_required(ctx, decl, index, ast_call_argument(node, p))) return true;
            return false;
        }
        if (function_param_flow_contextual_array_output_current(
                ctx, index, node)) {
            index->contextual_output_required = true;
            for (size_t p = 0; p < ast_call_arg_count(node); p++)
                if (function_param_flow_mutable_output_required(
                        ctx, decl, index, ast_call_argument(node, p)))
                    return true;
            return false;
        }
        if (semantic_param_publication_private_array_push(ctx, node, decl) ||
            semantic_param_publication_private_physical_array_mutation(ctx, node, decl)) {
            index->private_local_stores = true;
            for (size_t p = 0; p < ast_call_arg_count(node); p++)
                if (!semantic_param_publication_checked_argument(ctx, node, p) ||
                    function_param_flow_mutable_output_required(ctx, decl, index, ast_call_argument(node, p))) return true;
            return false;
        }
        if (function_param_flow_private_collection_change(ctx, index, node)) {
            index->private_local_stores = true;
            for (size_t p = 0; p < ast_call_arg_count(node); p++)
                if (function_param_flow_mutable_output_required(ctx, decl, index, ast_call_argument(node, p))) return true;
            return false;
        }
        if (!semantic_param_publication_value_call_target(ctx, node) &&
            !function_param_flow_no_store_call_append(ctx, index, node)) {
            return true;
        }
        if (ast_call_arg_count(node) == 0)
            return !function_param_flow_no_store_call_append(ctx, index, node);
        for (size_t p = 0; p < ast_call_arg_count(node); p++) {
            if (!semantic_param_publication_checked_argument(ctx, node, p)) {
                return true;
            }
            bool depends = false, retains = true;
            bool relation = semantic_param_publication_checked_result_relation(ctx, node, p, &depends, &retains);
            /* This graph proves that the callee retains no caller storage; it
             * does not prove result independence. A dependent result that the
             * callee does not retain is therefore still a no-store edge. The
             * result-loan owner separately decides whether that dependent
             * result may cross its caller boundary. */
            if (!semantic_param_publication_value_is_physical_scalar(ctx, ast_call_argument(node, p)) &&
                !semantic_indexed_string_independent_result(ast_call_argument(node, p), ctx) &&
                !(relation && !retains) && !semantic_param_publication_argument_borrowed_for_call(ctx, node, p) &&
                !semantic_typed_map_query_receiver_read(ctx, node, p) &&
                !function_param_flow_no_store_call_append(ctx, index, node)) {
                return true;
            }
            if (function_param_flow_mutable_output_required(
                    ctx, decl, index, ast_call_argument(node, p))) {
                return true;
            }
        }
        return false;
    }
    case AST_ASSIGNMENT:
        return !function_param_flow_local_replacement(ctx, index, node) ||
            function_param_flow_mutable_output_required(ctx, decl, index, ast_assignment_value(node));
    case AST_BLOCK:
        for (size_t i = 0; i < ast_block_statement_count(node); i++)
            if (function_param_flow_mutable_output_required(ctx, decl, index, ast_block_statement(node, i))) return true;
        return false;
    case AST_IF_STMT:
        return function_param_flow_mutable_output_required(ctx, decl, index, ast_if_condition(node)) ||
            function_param_flow_mutable_output_required(ctx, decl, index, ast_if_then_branch(node)) ||
            function_param_flow_mutable_output_required(ctx, decl, index, ast_if_else_branch(node));
    case AST_FOR_LOOP:
        return function_param_flow_mutable_output_required(ctx, decl, index, ast_for_range_start(node)) ||
            function_param_flow_mutable_output_required(ctx, decl, index, ast_for_range_end(node)) ||
            function_param_flow_mutable_output_required(ctx, decl, index, ast_for_iterable(node)) ||
            function_param_flow_mutable_output_required(ctx, decl, index, ast_for_body(node));
    case AST_WHILE_LOOP:
        return function_param_flow_mutable_output_required(ctx, decl, index, ast_while_condition(node)) ||
            function_param_flow_mutable_output_required(ctx, decl, index, ast_while_body(node));
    case AST_WITH_STMT: return function_param_flow_mutable_output_required(ctx, decl, index, ast_with_body(node));
    case AST_IDENTIFIER: case AST_STRING: case AST_NUMBER: case AST_BOOLEAN: case AST_BREAK: case AST_CONTINUE: return false;
    case AST_BINARY:
        return function_param_flow_mutable_output_required(ctx, decl, index, ast_binary_left(node)) ||
            function_param_flow_mutable_output_required(ctx, decl, index, ast_binary_right(node));
    case AST_UNARY: return function_param_flow_mutable_output_required(ctx, decl, index, ast_unary_operand(node));
    case AST_CAST:
        return !semantic_param_publication_checked_numeric_cast(ctx, node) ||
            function_param_flow_mutable_output_required(ctx, decl, index, ast_cast_operand(node));
    case AST_MEMBER_ACCESS:
        return !semantic_param_publication_checked_unit_enum_selection(ctx, node) &&
            function_param_flow_mutable_output_required(ctx, decl, index, ast_member_object(node));
    case AST_ARRAY_ACCESS:
        return function_param_flow_mutable_output_required(ctx, decl, index, ast_array_access_array(node)) ||
            function_param_flow_mutable_output_required(ctx, decl, index, ast_array_access_index(node));
    case AST_ARRAY_LITERAL: {
        /* A current literal introduces no store edge of its own. Every element
         * evaluation still belongs to this graph; this is no backing grant. */
        SemanticPublishedValue value = semantic_param_publication_value(ctx, node);
        if (!value.ok || value.meta) return true;
        for (size_t p = 0; p < ast_array_literal_count(node); p++) {
            ASTNode *element = ast_array_literal_element(node, p);
            if (element == NULL || function_param_flow_mutable_output_required(ctx, decl, index, element)) return true;
        }
        return false;
    }
    default: return true;
    }
}
