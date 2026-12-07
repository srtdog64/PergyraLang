#include "function_param_flow_input_claims_shared.h"
bool function_param_flow_control_expands(ASTNodeType shape)
{
    return shape == AST_BLOCK || shape == AST_IF_STMT || shape == AST_WHILE_LOOP ||
        shape == AST_FOR_LOOP || shape == AST_WITH_STMT || shape == AST_DEFER_STMT;
}
static bool function_param_flow_claim_snapshot(SemanticContext *ctx,
    FunctionParamFlowIndexClaims *claims, ASTNode *node, bool eager,
    FunctionParamFlowControlProjection *projection, size_t root, bool project, bool body_roots,
    size_t *claim_out)
{
    if (node == NULL) { if (claim_out != NULL) *claim_out = SIZE_MAX; return !body_roots; }
    if (node->type == AST_TYPE || node->type == AST_CHANNEL_TYPE || node->type == AST_FUTURE_TYPE ||
        node->type == AST_FUNC_DECL || node->type == AST_TYPE_ALIAS || node->type == AST_EVENT_HANDLER_TYPE) eager = false;
    if (!function_param_flow_claim_capture(ctx, claims, node, eager)) return false;
    size_t at = 0;
    while (at < claims->count && claims->rows[at].node != node) at++;
    if (at == claims->count ||
        claims->rows[at].snapshot_active ||
        (project && claims->rows[at].control_projection_active)) {
        claims->failed = true; return false;
    }
    if (claim_out != NULL) *claim_out = at;
    bool snapshot_done = claims->rows[at].snapshot_complete &&
        (!eager || claims->rows[at].snapshot_semantic_complete);
    bool project_needed = project && !claims->rows[at].control_projected;
    if (snapshot_done && !project_needed && !body_roots) return true;
    if (!snapshot_done) claims->rows[at].snapshot_active = true;
    if (project_needed) {
        if (projection == NULL || root >= projection->root_count ||
            projection->projected_claim_count == SIZE_MAX) { claims->failed = true; return false; }
        claims->rows[at].control_projection_active = true;
        claims->rows[at].control_root_ordinal = root;
        if (!function_param_flow_control_expands(node->type) &&
            node->type != AST_BREAK && node->type != AST_CONTINUE) {
            if (!function_param_flow_control_append(ctx, projection, node, at, root)) {
                claims->failed = true; return false;
            }
            claims->rows[at].control_step_ordinal = projection->step_count - 1;
        }
    }
    bool descendants_eager = eager;
    if (eager && claims->rows[at].execution_present && !claims->rows[at].reachable) descendants_eager = false;
    if (node->type == AST_LAMBDA_EXPR || node->type == AST_ASYNC_BLOCK || node->type == AST_SPAWN_EXPR ||
        node->type == AST_EVENT_SUBSCRIBE || node->type == AST_EVENT_UNSUBSCRIBE || node->type == AST_EVENT_INVOKE)
        descendants_eager = false;
    size_t children = claims->rows[at].child_count;
    if (body_roots && (projection == NULL || node->type != AST_BLOCK ||
        children != projection->root_count)) { claims->failed = true; return false; }
    bool visit_children = !snapshot_done || body_roots ||
        (project_needed && descendants_eager && function_param_flow_control_expands(node->type));
    for (size_t c = 0; c < children && visit_children; c++) {
        ASTNode *child = claims->rows[at].children[c];
        if (child == NULL && (node->type == AST_ARRAY_LITERAL || node->type == AST_TUPLE_LITERAL ||
            node->type == AST_SET_LITERAL || node->type == AST_MAP_LITERAL ||
            (node->type == AST_TRANSACTION_BLOCK && c != 0) ||
            (node->type == AST_EVENT_HANDLER_TYPE && c != 0))) {
            claims->failed = true; return false;
        }
        /* The function body wrapper is not a C root; each statement starts
         * with its own publication/currentness, regardless of body metadata. */
        bool child_eager = body_roots || descendants_eager;
        if (node->type == AST_MEMBER_ACCESS && c == 0 &&
            claims->rows[at].unit_enum_selection) child_eager = false;
        if (node->type == AST_CALL && c > ast_call_arg_count(node)) child_eager = false;
        if ((node->type == AST_LET_DECL && c == 1) || (node->type == AST_WITH_STMT && c == 0) ||
            node->type == AST_CONTEXT_ACCESS) child_eager = false;
        if (node->type == AST_MATCH_CASE && (c == 0 || c >= 3) &&
            ast_match_case_semantic_subject_family(node) != PGY_MATCH_SUBJECT_UNKNOWN) child_eager = false;
        bool child_project = body_roots || (project_needed && descendants_eager &&
            function_param_flow_control_expands(node->type) &&
            (node->type != AST_WITH_STMT || c == 1));
        if (body_roots) projection->root_offsets[c] = projection->step_count;
        if (body_roots && (child == NULL || ast_node_stable_id(child) == 0)) { claims->failed = true; return false; }
        size_t child_at = SIZE_MAX;
        if ((!snapshot_done || child_project) && !function_param_flow_claim_snapshot(ctx, claims, child,
            child_eager, projection, body_roots ? c : root, child_project, false, &child_at)) {
            claims->failed = true; return false;
        }
        if (child != NULL && child_at != SIZE_MAX) claims->rows[at].child_claim_ordinals[c] = child_at;
        if (child_project && child != NULL && (child_at == SIZE_MAX || child_at >= claims->count)) {
            claims->failed = true; return false;
        }
        if (project_needed && child_project && child != NULL) {
            if (claims->rows[at].control_outgoing_count == SIZE_MAX ||
                claims->rows[child_at].control_incoming_count == SIZE_MAX) { claims->failed = true; return false; }
            claims->rows[at].control_outgoing_count++;
            claims->rows[child_at].control_incoming_count++;
        }
        if (body_roots) {
            if (claims->rows[child_at].control_incoming_count == SIZE_MAX) { claims->failed = true; return false; }
            claims->rows[child_at].control_incoming_count++;
            projection->root_claim_ordinals[c] = child_at;
        }
        if (body_roots) projection->root_offsets[c + 1] = projection->step_count;
    }
    if (!snapshot_done) {
        claims->rows[at].snapshot_active = false;
        claims->rows[at].snapshot_complete = true;
        claims->rows[at].snapshot_semantic_complete |= eager;
    }
    claims->rows[at].consumer_empty =
        function_param_flow_consumer_empty_derive(ctx, claims, at);
    if (project_needed) {
        claims->rows[at].control_projection_active = false;
        claims->rows[at].control_projected = true;
        projection->projected_claim_count++;
    }
    return true;
}
bool function_param_flow_index_claims_snapshot(SemanticContext *ctx,
    FunctionParamFlowProgramPointIndex *index, ASTNode *node)
{
    if (ctx == NULL || index == NULL || node == NULL || node != index->dependency_body || ast_node_stable_id(node) != index->dependency_body_id) return false;
    if (index->claims == NULL) index->claims = calloc(1, sizeof(*index->claims));
    if (index->control_projection == NULL) index->control_projection = calloc(1, sizeof(*index->control_projection));
    if (index->claims == NULL || index->control_projection == NULL ||
        index->dependency_root_count == SIZE_MAX ||
        index->dependency_root_count + 1 > SIZE_MAX / sizeof(size_t)) return false;
    FunctionParamFlowControlProjection *projection = index->control_projection;
    if (projection->ready || projection->root_offsets != NULL) return false;
    projection->root_count = index->dependency_root_count;
    projection->root_offsets = calloc(projection->root_count + 1, sizeof(*projection->root_offsets));
    projection->root_claim_ordinals = projection->root_count == 0 ? NULL :
        calloc(projection->root_count, sizeof(*projection->root_claim_ordinals));
    if (projection->root_offsets == NULL ||
        (projection->root_count != 0 && projection->root_claim_ordinals == NULL)) return false;
    bool body_roots = node != NULL && node->type == AST_BLOCK;
    size_t body_claim = SIZE_MAX;
    bool ok = function_param_flow_claim_snapshot(ctx, index->claims, node, true,
        projection, 0, !body_roots, body_roots, &body_claim);
    if (!body_roots && ok) {
        if (body_claim == SIZE_MAX || index->claims->rows[body_claim].control_incoming_count == SIZE_MAX) return false;
        index->claims->rows[body_claim].control_incoming_count++;
        projection->root_claim_ordinals[0] = body_claim;
        projection->root_offsets[1] = projection->step_count;
    }
    projection->ready = ok;
    return ok;
}
bool function_param_flow_syntax_claims_snapshot(SemanticContext *ctx,
    FunctionParamFlowIndexClaims **claims, ASTNode *node)
{
    if (ctx == NULL || claims == NULL || node == NULL) return false;
    if (*claims == NULL) *claims = calloc(1, sizeof(**claims));
    return *claims != NULL && function_param_flow_claim_snapshot(ctx, *claims, node, false,
        NULL, SIZE_MAX, false, false, NULL);
}

static bool function_param_flow_claim_current_failure(
    const FunctionParamFlowIndexClaim *row, size_t ordinal,
    const char *reason)
{
    if (getenv("PGY_DEBUG_FUNCTION_PARAM_FLOW") != NULL) {
        fprintf(stderr,
            "pgy: function-param-flow-claim-stale row=%zu shape=%d"
            " id=%u line=%u column=%u reason=%s\n",
            ordinal, row != NULL ? (int)row->shape : -1,
            row != NULL ? row->id : 0,
            row != NULL && row->node != NULL ? row->node->line : 0,
            row != NULL && row->node != NULL ? row->node->column : 0,
            reason);
    }
    return false;
}

bool function_param_flow_claims_current(const SemanticContext *ctx,
    const FunctionParamFlowIndexClaims *claims, bool semantic)
{
    if (claims == NULL || claims->failed || claims->count == 0 || claims->rows == NULL) return false;
    for (size_t i = 0; i < claims->count; i++) {
        const FunctionParamFlowIndexClaim *row = &claims->rows[i];
        bool supported = false;
        size_t children = row->node == NULL ? 0 : function_param_flow_claim_child_count(row->node, &supported);
        if (row->node == NULL || (row->child_count != 0 && (row->children == NULL || row->child_ids == NULL)) ||
            row->shape != row->node->type || row->id != ast_node_stable_id(row->node) ||
            !supported || row->child_count != children)
            return function_param_flow_claim_current_failure(row, i,
                "syntax identity or child count changed");
        if (semantic && row->snapshot_complete && row->child_count != 0 &&
            row->child_claim_ordinals == NULL)
            return function_param_flow_claim_current_failure(row, i,
                "sealed child ordinals are missing");
        for (size_t c = 0; c < row->child_count; c++) {
            if (row->children[c] != function_param_flow_claim_child(row->node, c) ||
                row->child_ids[c] != ast_node_stable_id(row->children[c])) return false;
            if (semantic && row->snapshot_complete) {
                size_t child = row->child_claim_ordinals[c];
                if (row->children[c] == NULL ? child != SIZE_MAX :
                    child >= claims->count || claims->rows[child].node != row->children[c] ||
                    claims->rows[child].id != row->child_ids[c] ||
                    !claims->rows[child].snapshot_complete || claims->rows[child].snapshot_active)
                    return function_param_flow_claim_current_failure(row, i,
                        "child identity or snapshot changed");
            }
        }
        if (row->shape == AST_IDENTIFIER && row->binding != ast_identifier_binding_syntax_id(row->node))
            return function_param_flow_claim_current_failure(row, i, "identifier binding changed");
        if (row->shape == AST_LET_DECL && row->local_alias != ast_let_is_alias(row->node))
            return function_param_flow_claim_current_failure(row, i, "local alias classification changed");
        if (row->shape == AST_MATCH_CASE && row->match_family != ast_match_case_semantic_subject_family(row->node))
            return function_param_flow_claim_current_failure(row, i, "match family changed");
        if (row->shape == AST_BINARY && row->syntax_operator != (int)row->node->data.binary.op.type)
            return function_param_flow_claim_current_failure(row, i, "binary operator changed");
        if (row->shape == AST_UNARY && row->syntax_operator != (int)row->node->data.unary.op.type)
            return function_param_flow_claim_current_failure(row, i, "unary operator changed");
        if (row->shape == AST_PARALLEL_BLOCK && row->parallel_join != ast_parallel_is_join_form(row->node)) return false;
        if (row->shape == AST_BOOLEAN && row->syntax_literal_flags != (unsigned)ast_boolean_value(row->node)) return false;
        if (row->shape == AST_NUMBER && (row->syntax_number != ast_number_value(row->node) ||
            row->syntax_long != ast_number_exact_long_value(row->node) || row->syntax_literal_flags !=
            (unsigned)(ast_number_is_long(row->node) | (ast_number_is_float(row->node) << 1) | (ast_number_is_duration(row->node) << 2)))) return false;
        const char *syntax_name = row->shape == AST_IDENTIFIER ? ast_identifier_name(row->node) :
            row->shape == AST_MEMBER_ACCESS ? ast_member_name(row->node) :
            row->shape == AST_TYPE ? ast_type_name(row->node) : row->shape == AST_STRING ? ast_string_value(row->node) : NULL;
        if ((syntax_name == NULL) != (row->syntax_name == NULL) ||
            (syntax_name != NULL && strcmp(syntax_name, row->syntax_name) != 0))
            return function_param_flow_claim_current_failure(row, i, "syntax name changed");
        if (row->shape == AST_TYPE || row->shape == AST_CALL) {
            GenericParams *args = row->shape == AST_TYPE ? ast_type_generic_args(row->node) : ast_call_generic_args(row->node);
            size_t count = args == NULL ? 0 : args->count;
            if (count != row->generic_name_count || (count != 0 && row->generic_names == NULL))
                return function_param_flow_claim_current_failure(row, i, "generic arity changed");
            for (size_t p = 0; p < count; p++)
                if (row->generic_names[p] == NULL || strcmp(row->generic_names[p], args->params[p]->name) != 0)
                    return function_param_flow_claim_current_failure(row, i, "generic argument changed");
        }
        if (row->shape == AST_CAST || row->shape == AST_TYPE_TEST) {
            const char *target = row->shape == AST_CAST ? ast_cast_target_type(row->node) : ast_type_test_target_type(row->node);
            if ((target == NULL) != (row->cast_target == NULL) ||
                (target != NULL && strcmp(target, row->cast_target) != 0))
                return function_param_flow_claim_current_failure(row, i, "cast target changed");
        }
        if (row->readfile_result && !function_param_flow_readfile_claim_current(NULL, claims, row))
            return function_param_flow_claim_current_failure(row, i, "ReadFile syntax receipt changed");
        if (!semantic || !row->semantic_promoted) continue;
        bool reachable = false;
        bool execution_present = semantic_param_publication_execution(ctx, row->node, &reachable);
        if (row->execution_present != execution_present ||
            (execution_present && row->reachable != reachable))
            return function_param_flow_claim_current_failure(row, i, "execution reachability changed");
        if (row->unit_enum_selection != (row->shape == AST_MEMBER_ACCESS &&
            semantic_param_publication_checked_unit_enum_selection(ctx, row->node)))
            return function_param_flow_claim_current_failure(row, i, "unit enum classification changed");
        if (execution_present && !reachable) continue;
        if (row->shape == AST_LET_DECL && row->channel_binding != semantic_param_publication_channel_binding(ctx, row->node)) return false;
        if (row->shape == AST_LET_DECL && row->empty_collection_binding != semantic_param_publication_empty_collection_binding(ctx, row->node)) return false;
        if (row->shape == AST_LET_DECL || row->shape == AST_LET_DESTRUCTURE) {
            SemanticPublishedSlotBirth birth;
            if (row->owned_slot_binding != semantic_param_publication_owned_slot_binding(ctx, row->node, &birth)) return false;
        }
        SemanticPublishedValue value = semantic_param_publication_value(ctx, row->node);
        if (row->value_ready != value.ok || row->value_meta != (value.ok && value.meta) ||
            row->value_origin_ready != (value.ok && value.origin_ready) || row->value_type != value.type)
            return function_param_flow_claim_current_failure(row, i, "published value changed");
        if (row->physical_value != semantic_param_publication_value_is_physical_scalar(ctx, row->node))
            return function_param_flow_claim_current_failure(row, i, "physical scalar classification changed");
        if (row->slot_token_operand != semantic_param_publication_slot_token_operand(ctx, row->node))
            return function_param_flow_claim_current_failure(row, i, "slot-token classification changed");
        if (row->shape == AST_ARRAY_LITERAL) {
            /* Replay the same current typed premise as the no-output selector.
             * Child count/identity above seal every element evaluation. */
            if (!value.ok || value.meta)
                return function_param_flow_claim_current_failure(row, i, "array literal value is no longer concrete");
        }
        if (row->shape == AST_CALL) {
            if (row->readfile_result != semantic_param_publication_checked_readfile_independent(ctx, row->node) ||
                (row->readfile_result && !function_param_flow_readfile_claim_current(ctx, claims, row)))
                return function_param_flow_claim_current_failure(row, i, "ReadFile semantic receipt changed");
            if (row->call_argument_count != ast_call_arg_count(row->node) ||
                (row->call_argument_count != 0 && row->call_arguments == NULL))
                return function_param_flow_claim_current_failure(row, i,
                    "call argument claim shape changed");
            for (size_t a = 0; a < row->call_argument_count; a++) {
                ASTNode *actual = ast_call_argument(row->node, a);
                SemanticPublishedValue actual_value =
                    semantic_param_publication_value(ctx, actual);
                bool admitted = semantic_param_publication_checked_argument(
                    ctx, row->node, a) && actual_value.ok;
                ASTNode *callee = semantic_param_publication_callee(
                    ctx, row->node, a);
                size_t formal = SIZE_MAX;
                bool formal_ready = callee == NULL ||
                    semantic_param_publication_formal_for_actual(
                        ctx, row->node, a, &formal);
                bool physical =
                    semantic_param_publication_value_is_physical_scalar(
                        ctx, actual);
                const FunctionParamFlowCallArgumentClaim *saved =
                    &row->call_arguments[a];
                if (!formal_ready || saved->admitted != admitted ||
                    saved->callee != callee || saved->formal != formal ||
                    saved->physical != physical)
                    return function_param_flow_claim_current_failure(row, i,
                        "call argument relation changed");
            }
            ASTNode *direct = semantic_param_publication_direct_callee(
                ctx, row->node);
            ASTNode *receiver_node = NULL;
            bool receiver_ready = semantic_param_publication_instance_receiver(
                ctx, row->node, &receiver_node);
            SemanticPublishedValue receiver_value =
                semantic_param_publication_value(ctx, receiver_node);
            uint32_t receiver_id = receiver_node == NULL ? 0 :
                ast_node_stable_id(receiver_node);
            const Type *receiver_type = receiver_value.ok &&
                !receiver_value.meta ? receiver_value.type : NULL;
            const Type *declared_type = NULL;
            ASTNode *declared = semantic_param_publication_declared_result(
                ctx, row->node, &declared_type);
            if (row->call_direct_callee != direct ||
                row->call_receiver_ready != receiver_ready ||
                row->call_receiver != receiver_node ||
                row->call_receiver_id != receiver_id ||
                row->call_receiver_type != receiver_type ||
                row->call_declared_result != declared ||
                row->call_declared_result_type != declared_type)
                return function_param_flow_claim_current_failure(row, i,
                    "call owner projection changed");
            size_t intent_actions = 0;
            while (function_param_flow_intent_action_callee(
                    ctx, row->node, intent_actions) != NULL) {
                if (intent_actions == SIZE_MAX)
                    return function_param_flow_claim_current_failure(row, i,
                        "intent action projection overflowed");
                intent_actions++;
            }
            if (row->call_intent_action_count != intent_actions ||
                (intent_actions != 0 &&
                 (row->call_intent_action_callees == NULL ||
                  row->call_intent_action_callee_ids == NULL)))
                return function_param_flow_claim_current_failure(row, i,
                    "intent action projection shape changed");
            for (size_t action = 0; action < intent_actions; action++) {
                ASTNode *callee = function_param_flow_intent_action_callee(
                    ctx, row->node, action);
                if (row->call_intent_action_callees[action] != callee ||
                    row->call_intent_action_callee_ids[action] == 0 ||
                    row->call_intent_action_callee_ids[action] !=
                        ast_node_stable_id(callee))
                    return function_param_flow_claim_current_failure(row, i,
                        "intent action callee projection changed");
            }
            uint32_t kind = 0, effect_receiver = 0, source = 0;
            bool present = ast_call_semantic_collection_effect(
                row->node, &kind, &effect_receiver, &source);
            if (present != row->collection_effect_present || kind != row->collection_effect_kind ||
                effect_receiver != row->collection_effect_receiver ||
                source != row->collection_effect_source)
                return function_param_flow_claim_current_failure(row, i, "collection effect changed");
            if (row->slot_write != semantic_param_publication_checked_slot_write(ctx, row->node))
                return function_param_flow_claim_current_failure(row, i, "slot write classification changed");
            if (row->local_owner_constructor != semantic_param_publication_checked_local_owner_constructor(ctx, row->node))
                return function_param_flow_claim_current_failure(row, i, "local owner constructor changed");
            if (!semantic_param_publication_checked_call(ctx, row->node))
                return function_param_flow_claim_current_failure(row, i, "call receipt is missing");
            if (row->private_array_push != semantic_param_publication_private_array_push(ctx, row->node, NULL))
                return function_param_flow_claim_current_failure(row, i, "private push classification changed");
            bool depends = false, retains = false;
            bool relation = semantic_param_publication_checked_result_relation(ctx, row->node, 0, &depends, &retains);
            if (row->result_relation != relation || (relation &&
                (row->result_depends != depends || row->external_retains != retains)))
                return function_param_flow_claim_current_failure(row, i, "result relation changed");
            bool backing = semantic_param_publication_checked_backing_relation(ctx, row->node, 0, &depends, &retains);
            if (row->backing_relation != backing || (backing &&
                (row->backing_depends != depends || row->backing_external_retains != retains)))
                return function_param_flow_claim_current_failure(row, i, "backing relation changed");
            if ((relation || backing) && (row->result_type_name == NULL ||
                ast_call_semantic_value_type_name(row->node) == NULL ||
                strcmp(row->result_type_name, ast_call_semantic_value_type_name(row->node)) != 0))
                return function_param_flow_claim_current_failure(row, i, "result type projection changed");
        }
        if (row->shape == AST_CAST) {
            const char *target = ast_cast_target_type(row->node);
            if ((target == NULL) != (row->cast_target == NULL) ||
                (target != NULL && strcmp(target, row->cast_target) != 0) ||
                row->numeric_cast != semantic_param_publication_checked_numeric_cast(ctx, row->node)) return false;
        }
        if (row->shape == AST_ASSIGNMENT && ast_assignment_target(row->node) != NULL &&
            ast_assignment_target(row->node)->type == AST_IDENTIFIER &&
            row->binding != semantic_param_publication_binding(ctx, ast_assignment_target(row->node))) return false;
        if (row->shape == AST_ASSIGNMENT && row->assignment_replacement !=
            semantic_param_publication_assignment_replacement(ctx, row->node)) return false;
    }
    return true;
}
bool function_param_flow_syntax_claims_current(const SemanticContext *ctx,
    const FunctionParamFlowIndexClaims *claims)
{
    if (claims == NULL || claims->failed || claims->rows == NULL) return false;
    for (size_t i = 0; i < claims->count; i++)
        if (!claims->rows[i].snapshot_complete || claims->rows[i].snapshot_active) return false;
    return function_param_flow_claims_current(ctx, claims, false);
}
/* Each synchronous validation owns its reached declaration set. Shared DAG
 * descendants and cycles replay once here, never across separate queries. */
void function_param_flow_claims_destroy(FunctionParamFlowIndexClaims *claims)
{
    if (claims == NULL) return;
    for (size_t c = 0; c < claims->count; c++) {
        free(claims->rows[c].children); free(claims->rows[c].child_ids);
        free(claims->rows[c].child_claim_ordinals);
        free(claims->rows[c].cast_target); free(claims->rows[c].syntax_name);
        for (size_t p = 0; claims->rows[c].generic_names != NULL && p < claims->rows[c].generic_name_count; p++)
            free(claims->rows[c].generic_names[p]);
        free(claims->rows[c].generic_names);
        free(claims->rows[c].result_type_name);
        free(claims->rows[c].call_arguments);
        free(claims->rows[c].call_intent_action_callees);
        free(claims->rows[c].call_intent_action_callee_ids);
    }
    free(claims->rows);
    free(claims->node_index_slots);
    free(claims->declaration_index_ids);
    free(claims->order_parent); free(claims);
}
