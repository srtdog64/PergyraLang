#include "formal_string_store_landing_owner_shared.h"

bool store_landing_owned_array_candidate_current(
    SemanticContext *ctx, const OwnedStringArrayPushCandidate *candidate,
    const ASTNode **routine_out, bool *normalizing_out)
{
    if (routine_out == NULL || normalizing_out == NULL) return false;
    *routine_out = NULL;
    *normalizing_out = false;
    const ASTNode *call = candidate == NULL ? NULL : candidate->call;
    PublishedNode *row = call == NULL ? NULL
        : publication_result_current(ctx, call);
    const ASTNode *routine = row == NULL ? NULL : row->caller;
    const ASTNode *receiver = call != NULL && ast_call_arg_count(call) == 2
        ? ast_call_argument(call, 0) : NULL;
    ASTNode *source = call != NULL && ast_call_arg_count(call) == 2
        ? ast_call_argument(call, 1) : NULL;
    uint32_t routine_id = routine == NULL ? 0 : ast_node_stable_id(routine);
    uint32_t binding_id = receiver != NULL && receiver->type == AST_IDENTIFIER
        ? ast_identifier_binding_syntax_id(receiver) : 0;
    PublishedNode *binding_row = publication_node_by_id(
        ctx->function_param_publications, binding_id);
    const ASTNode *binding_decl = binding_row == NULL ? NULL : binding_row->node;
    const ASTNode *initializer = binding_decl != NULL
        && binding_decl->type == AST_LET_DECL
        ? ast_let_initializer(binding_decl) : NULL;
    const PgyCollectionOwnershipFact *fact =
        semantic_collection_ownership_fact_find(ctx, routine_id, binding_id);
    uint32_t producer_id = 0, string_source = UINT32_MAX;
    if (candidate == NULL
        || candidate->kind !=
            OWNED_STRING_ARRAY_PUSH_CANDIDATE_RETURNED_ARRAY
        || call == NULL || call->type != AST_CALL
        || candidate->call_id == 0
        || candidate->call_id != ast_node_stable_id(call)
        || candidate->routine_id == 0
        || candidate->routine_id != routine_id
        || candidate->routine != routine
        || candidate->receiver != receiver
        || candidate->receiver_id == 0
        || candidate->receiver_id != ast_node_stable_id(receiver)
        || candidate->receiver_binding_id == 0
        || candidate->receiver_binding_id != binding_id
        || candidate->initializer == NULL
        || candidate->initializer != initializer
        || candidate->initializer_id == 0
        || candidate->initializer_id != ast_node_stable_id(initializer)
        || row == NULL || row->node != call || row->id != candidate->call_id
        || routine == NULL || routine->type != AST_FUNC_DECL
        || row->caller_id != routine_id || routine_id == 0
        || !semantic_param_publication_checked_call(ctx, call)
        || !semantic_param_publication_checked_argument(ctx, call, 0)
        || !semantic_param_publication_checked_argument(ctx, call, 1)
        || !collection_call_is_unshadowed_builtin(call, "ArrayPush")
        || receiver == NULL || binding_id == 0
        || source == NULL || source->type != AST_CALL
        || binding_decl == NULL || ast_node_stable_id(binding_decl) != binding_id
        || ast_let_is_alias(binding_decl)
        || initializer == NULL
        || (initializer->type != AST_CALL
            && initializer->type != AST_ARRAY_LITERAL)
        || fact == NULL
        || fact->function_syntax_id != routine_id
        || fact->binding_syntax_id != binding_id
        || fact->disposition != PGY_COLLECTION_DISPOSITION_LIVE
        || fact->origin != PGY_COLLECTION_ORIGIN_UNKNOWN
        || fact->element_ownership != PGY_STRING_ARRAY_OWNERSHIP_UNKNOWN
        || (!semantic_collection_owned_string_push_effect_current(
                call, receiver, ctx)
            && !store_landing_owned_array_candidate_recorded(ctx, call))
        || !semantic_collection_owned_string_call_result(
            source, ctx, &producer_id) || producer_id == 0
        || !semantic_indexed_string_borrow_source_current(
            source, ctx, &string_source) || string_source != 0)
        return false;
    if (!store_landing_owned_array_initializer_current(ctx, initializer)) {
        if (!store_landing_owned_array_literal_normalization_select(
                ctx, initializer))
            return false;
        *normalizing_out = true;
        return false;
    }
    if (!fact->return_elements_owned
        || fact->return_elements_source != initializer
        || fact->return_elements_source_id == 0
        || fact->return_elements_source_id != ast_node_stable_id(initializer)
        || !semantic_formal_string_store_landing_select_owned(
            ctx, (ASTNode *)call))
        return false;
    *routine_out = routine;
    return true;
}

bool store_landing_member_value_copy_candidate_current(
    SemanticContext *ctx, const OwnedStringArrayPushCandidate *candidate,
    const ASTNode **routine_out)
{
    if (routine_out == NULL) return false;
    *routine_out = NULL;
    const ASTNode *call = candidate != NULL ? candidate->call : NULL;
    PublishedNode *row = call != NULL
        ? publication_result_current(ctx, call) : NULL;
    const ASTNode *routine = row != NULL ? row->caller : NULL;
    const ASTNode *receiver = call != NULL && ast_call_arg_count(call) == 2
        ? ast_call_argument(call, 0) : NULL;
    if (candidate == NULL
        || candidate->kind !=
            OWNED_STRING_ARRAY_PUSH_CANDIDATE_MEMBER_VALUE_COPY
        || candidate->blocked_by_uncopyable_aggregate_reuse
        || call == NULL || call->type != AST_CALL
        || candidate->call_id == 0
        || candidate->call_id != ast_node_stable_id(call)
        || candidate->routine == NULL
        || candidate->routine != routine
        || candidate->routine_id == 0
        || candidate->routine_id != ast_node_stable_id(routine)
        || candidate->receiver == NULL
        || candidate->receiver != receiver
        || candidate->receiver_id == 0
        || candidate->receiver_id != ast_node_stable_id(receiver)
        || row == NULL || row->node != call || row->id != candidate->call_id
        || row->caller_id != candidate->routine_id
        || !semantic_collection_member_value_copy_replay_ready(
            (ASTNode *)call, (ASTNode *)receiver, ctx))
        return false;
    *routine_out = routine;
    return true;
}

bool store_landing_owned_array_candidate_recorded(
    const SemanticContext *ctx, const ASTNode *call)
{
    uint32_t call_id = call != NULL ? ast_node_stable_id(call) : 0;
    if (ctx == NULL || call == NULL || call_id == 0) return false;
    for (size_t i = 0;
         i < ctx->owned_string_array_push_candidate_count; i++) {
        OwnedStringArrayPushCandidate *candidate =
            &ctx->owned_string_array_push_candidates[i];
        if (candidate->kind ==
                OWNED_STRING_ARRAY_PUSH_CANDIDATE_RETURNED_ARRAY
            && candidate->call_id == call_id)
            return candidate->call == call;
    }
    return false;
}

bool semantic_formal_string_store_landing_select_owned_set(
    SemanticContext *ctx, const ASTNode *call)
{
    if (call == NULL || ctx == NULL || ast_call_arg_count(call) != 3
        || ast_node_stable_id(call) == 0
        || !type_equals(store_landing_receiver_element(
            ast_call_argument(call, 0), ctx), TYPE_STRING)
        || !semantic_collection_owned_string_set_required(
            ast_call_argument(call, 0), ctx)) return false;
    return store_landing_record_for_routine_kind(ctx, call,
        ctx->current_function_decl,
        store_landing_value_formal_id(ast_call_argument(call, 2), ctx),
        PGY_STRING_STORE_LANDING_OWNED_SET);
}

bool semantic_formal_store_landing_select_held(SemanticContext *ctx,
    const ASTNode *call, size_t value_ordinal)
{
    if (ctx == NULL || call == NULL || value_ordinal >= ast_call_arg_count(call) ||
        ast_node_stable_id(call) == 0) return false;
    SemanticPublishedValue value = semantic_param_publication_value(ctx, ast_call_argument(call, value_ordinal));
    if (!value.ok) return false;
    if (value.meta || publication_physical_scalar(value.type) ||
        !semantic_param_publication_clone_independent(ctx, value.type)) return true;
    ASTNode *stored = (ASTNode *)ast_call_argument(call, value_ordinal);
    if (store_landing_kind_for_call(call, ctx)
            == PGY_STRING_STORE_LANDING_OWNED_PUSH
        && store_landing_definition_birth_independent(ctx, stored))
        return true;
    const ASTNode *routine = ctx->current_function_decl;
    if (routine == NULL) {
        PublishedNode *call_row = publication_result_current(ctx, call);
        if (call_row != NULL && call_row->caller != NULL
            && call_row->caller->type == AST_FUNC_DECL
            && call_row->caller_id != 0
            && call_row->caller_id
                == ast_node_stable_id(call_row->caller))
            routine = call_row->caller;
    }
    return store_landing_record_for_routine_kind(ctx, call,
        routine, 0,
        store_landing_kind_for_call(call, ctx));
}

bool semantic_formal_store_landing_selects_value(const SemanticContext *ctx, const ASTNode *call,
    const ASTNode *value)
{
    /* Every store this owner selects (ArrayPush, ArraySet, MapSet) takes
     * its value last. */
    uint32_t id = call != NULL && call->type == AST_CALL && ast_call_arg_count(call) != 0 &&
        ast_call_argument(call, ast_call_arg_count(call) - 1) == value ? ast_node_stable_id(call) : 0;
    for (size_t i = 0; ctx != NULL && id != 0 && i < ctx->string_store_landing_selected_count; i++)
        if (ctx->string_store_landing_selected[i] == id) return true;
    return false;
}

bool semantic_formal_store_landing_value_selected(
    const SemanticContext *ctx, const ASTNode *value)
{
    for (size_t i = 0; ctx != NULL && value != NULL
        && i < ctx->string_store_landing_selected_count; i++) {
        const ASTNode *call = ctx->string_store_landing_selected_nodes[i];
        if (call == NULL || call->type != AST_CALL
            || ast_node_stable_id(call) == 0
            || ast_node_stable_id(call)
                != ctx->string_store_landing_selected[i]
            || ast_call_arg_count(call) == 0)
            continue;
        if (ast_call_argument(call,
                ast_call_arg_count(call) - 1) == value)
            return true;
    }
    return false;
}

bool semantic_formal_store_landing_select_assigned(SemanticContext *ctx, const ASTNode *routine,
    uint32_t input, const ASTNode *target, const ASTNode *value)
{
    while (target != NULL && (target->type == AST_MEMBER_ACCESS || target->type == AST_ARRAY_ACCESS))
        target = target->type == AST_MEMBER_ACCESS ? ast_member_object(target) : ast_array_access_array(target);
    uint32_t root = target != NULL && target->type == AST_IDENTIFIER
        ? semantic_param_publication_binding(ctx, target) : 0;
    /* A local assigned back, as `out.names = names` after pushes into
     * `names`, got the formal's backing from a store into it: that store is
     * where a copy stands, and copying the local would end the write-back. */
    uint32_t local = value != NULL && value->type == AST_IDENTIFIER
        ? semantic_param_publication_binding(ctx, value) : 0;
    bool output = false;
    for (size_t p = 0; root != 0 && p < ast_func_param_count(routine); p++) {
        FuncParam *param = ast_func_param(routine, p);
        if (param == NULL) continue;
        output |= param->mode == PARAM_MODE_MUT_REF && ast_func_param_stable_id(param) == root && root != input;
        if (ast_func_param_stable_id(param) == local) local = 0;
    }
    return !output || local != 0 || semantic_loan_copy_landing_select_carrier(ctx, value);
}

bool semantic_formal_string_store_landing_select_checked(SemanticContext *ctx, ASTNode *call,
    size_t value_ordinal)
{
    ASTNode *value = call == NULL || value_ordinal >= ast_call_arg_count(call) ? NULL
        : ast_call_argument(call, value_ordinal);
    if (ctx == NULL || value == NULL || ast_node_stable_id(call) == 0)
        return false;

    uint32_t formal_id = store_landing_value_formal_id(value, ctx);
    bool exact_local_string = formal_id == 0 &&
        store_landing_value_exact_local_string_path(value, ctx);
    /* The selected ArraySet is not admitted here.  A later analysis must
     * still prove that the exact receiver is an owned-String Array before it
     * rewrites the call to ArraySetOwnedString.  Recording an exact local
     * String therefore extends the existing copy boundary without treating
     * the local's borrowed descriptor as independently owned. */
    if (formal_id == 0 && !exact_local_string)
        return true;
    return store_landing_record_for_routine(ctx, call,
        ctx->current_function_decl, formal_id);
}

const FunctionParamFlowIndexClaim *store_landing_claim(
    const FunctionParamFlowIndexClaims *claims, const ASTNode *node)
{
    const FunctionParamFlowIndexClaim *found = NULL;
    if (claims == NULL || node == NULL) return NULL;
    for (size_t i = 0; i < claims->count; i++) {
        if (claims->rows[i].node != node) continue;
        if (found != NULL) return NULL;
        found = &claims->rows[i];
    }
    return found;
}

static const Type *store_landing_published_formal_path_type(
    SemanticContext *ctx, const PendingRoutine *routine,
    const ASTNode *value, uint32_t formal_id)
{
    if (routine == NULL || value == NULL) return NULL;
    if (value->type == AST_IDENTIFIER) {
        if (ast_identifier_binding_syntax_id(value) != formal_id)
            return NULL;
        for (size_t p = 0; p < routine->count; p++) {
            FuncParam *formal = ast_func_param(routine->decl, p);
            if (formal != NULL && ast_func_param_stable_id(formal) == formal_id
                && routine->formals[p].id == formal_id
                && (formal->mode == PARAM_MODE_DEFAULT
                    || formal->mode == PARAM_MODE_REF))
                return routine->types[p];
        }
        return NULL;
    }
    if (value->type == AST_ARRAY_ACCESS) {
        const Type *array = store_landing_published_formal_path_type(
            ctx, routine, ast_array_access_array(value), formal_id);
        return type_is_constructed_named(array, "Array")
            ? type_get_constructed_arg(array, 0) : NULL;
    }
    if (value->type != AST_MEMBER_ACCESS
        || ast_member_name(value) == NULL) return NULL;
    const Type *object = store_landing_published_formal_path_type(
        ctx, routine, ast_member_object(value), formal_id);
    ASTNode *decl = object == NULL || object->kind != TYPE_KIND_CLASS
        ? NULL : semantic_host_decl_for_type(ctx, object);
    if (decl == NULL || decl->type != AST_CLASS_DECL) return NULL;
    for (size_t i = 0;; i++) {
        const char *name = NULL;
        Type *field = constructor_decl_field_resolved_type_at(
            decl, i, &name, ctx);
        if (name == NULL) return NULL;
        if (strcmp(name, ast_member_name(value)) == 0) return field;
    }
}

static bool store_landing_receiver_lineage_replayable(
    const PgyCollectionOwnershipFact *fact, uint32_t routine_id,
    uint32_t binding_id)
{
    if (fact == NULL || routine_id == 0 || binding_id == 0
        || fact->function_syntax_id != routine_id
        || fact->binding_syntax_id != binding_id)
        return false;
    if (fact->element_ownership == PGY_STRING_ARRAY_OWNED_ELEMENTS
        || fact->element_ownership == PGY_STRING_ARRAY_MAP_KEYS_SNAPSHOT)
        return true;
    /* A moved field's end-of-routine row may already be retired or released
     * even though the indexed call site precedes that transition. Its
     * complete stored source identity is enough to schedule a replay, never
     * to admit the mutation: the next analysis reconstructs the live
     * symbol/birth and re-runs the ordinary owned-push checks. */
    return fact->origin == PGY_COLLECTION_ORIGIN_MEMBER_MOVE
        && fact->source_binding_syntax_id != 0
        && fact->source_binding_syntax_id != binding_id
        && fact->origin_syntax_id != 0
        && fact->source_birth_serial != 0
        && fact->member_move_source != NULL
        && fact->member_move_source_id != 0
        && ast_node_stable_id(fact->member_move_source)
            == fact->member_move_source_id;
}

bool store_landing_batch_candidate(SemanticContext *ctx,
    const FunctionParamFlowIndexClaims *claims, ASTNode *routine,
    ASTNode *candidate, uint32_t *formal_id_out)
{
    size_t value_ordinal = 0;
    if (formal_id_out == NULL || candidate == NULL
        || candidate->type != AST_CALL
        || !ast_call_semantic_callee_is_stdlib(candidate)
        || ast_call_semantic_callee_declared_callable(candidate)
        || ast_call_semantic_callee_decl_id(candidate) != 0
        || ast_call_semantic_callee_value_binding_id(candidate) != 0)
        return false;
    ASTNode *callee = ast_call_callee(candidate);
    ASTNode *receiver = ast_call_argument(candidate, 0);
    if (callee == NULL || callee->type != AST_IDENTIFIER
        || ast_identifier_binding_syntax_id(callee) != 0
        || ast_identifier_name(callee) == NULL
        || receiver == NULL || receiver->type != AST_IDENTIFIER)
        return false;
    if (strcmp(ast_identifier_name(callee), "ArrayPush") == 0
        && ast_call_arg_count(candidate) == 2)
        value_ordinal = 1;
    else if (strcmp(ast_identifier_name(callee), "ArraySet") == 0
        && ast_call_arg_count(candidate) == 3)
        value_ordinal = 2;
    else
        return false;
    ASTNode *value = ast_call_argument(candidate, value_ordinal);
    uint32_t routine_id = ast_node_stable_id(routine);

    const FunctionParamFlowIndexClaim *call_claim =
        store_landing_claim(claims, candidate);
    const FunctionParamFlowIndexClaim *receiver_claim =
        store_landing_claim(claims, receiver);
    const FunctionParamFlowIndexClaim *value_claim =
        store_landing_claim(claims, value);
    const PendingRoutine *published_routine = publication_routine(
        ctx->function_param_publications, routine_id);
    bool reachable = false;
    bool current_execution = semantic_param_publication_execution(
        ctx, candidate, &reachable);
    const ASTNode *root = value;
    while (root != NULL && (root->type == AST_MEMBER_ACCESS
            || root->type == AST_ARRAY_ACCESS))
        root = root->type == AST_MEMBER_ACCESS
            ? ast_member_object(root) : ast_array_access_array(root);
    uint32_t formal_id = root != NULL && root->type == AST_IDENTIFIER
        ? ast_identifier_binding_syntax_id(root) : 0;
    const Type *formal_path_type = formal_id != 0
        ? store_landing_published_formal_path_type(
            ctx, published_routine, value, formal_id)
        : NULL;
    if (call_claim == NULL || receiver_claim == NULL || value_claim == NULL
        || !call_claim->semantic_promoted
        || !call_claim->snapshot_semantic_complete
        || !call_claim->execution_present || !call_claim->reachable
        || !current_execution
        || !reachable || !receiver_claim->value_ready
        || receiver_claim->value_meta
        || !type_is_constructed_named(receiver_claim->value_type, "Array")
        || !type_equals(type_get_constructed_arg(receiver_claim->value_type, 0),
            TYPE_STRING)
        || !value_claim->snapshot_complete)
        return false;
    if (formal_id != 0 && type_equals(formal_path_type, TYPE_STRING)) {
        *formal_id_out = formal_id;
        return true;
    }
    /* A local/literal String has no formal id. It can still be selected
     * without guessing when the collection owner already records that this
     * exact receiver is a live owned-String snapshot: ordinary mutation is
     * forbidden there, and the planned owned store is the existing repair. */
    const PgyCollectionOwnershipFact *receiver_fact =
        semantic_collection_ownership_fact_find(ctx, routine_id,
            receiver_claim->binding);
    /* The earlier refusal may leave later value expressions untyped.  The
     * exact Array<String> receiver fixes the builtin's expected value type;
     * a ready value must already agree, while an unready value is only
     * scheduled.  Replay type-checks it and the ownership admission again. */
    bool value_expected_string = !value_claim->value_ready
        || (!value_claim->value_meta
            && type_equals(value_claim->value_type, TYPE_STRING));
    if (!value_expected_string
        || !store_landing_receiver_lineage_replayable(
            receiver_fact, routine_id, receiver_claim->binding))
        return false;
    *formal_id_out = 0;
    return true;
}

bool semantic_formal_string_store_landing_select_return_dependency(
    SemanticContext *ctx, ASTNode *routine, uint32_t formal_id,
    bool *selected_out)
{
    FunctionParamFlowProgramPointIndex *index = NULL;
    if (selected_out == NULL) return false;
    *selected_out = false;
    if (ctx == NULL || routine == NULL || routine->type != AST_FUNC_DECL
        || formal_id == 0 || ctx->function_param_flow_summaries == NULL
        || !semantic_param_publication_inputs_ready(ctx)
        || !function_param_flow_program_point_index_build(
            ctx->function_param_flow_summaries, routine, &index)
        || index == NULL)
        return false;

    for (size_t i = 0; i < index->claims->count; i++) {
        ASTNode *candidate = index->claims->rows[i].node;
        uint32_t candidate_formal = 0;
        if (!store_landing_batch_candidate(ctx, index->claims, routine,
                candidate, &candidate_formal)
            || candidate_formal != formal_id)
            continue;
        if (!store_landing_record_for_routine(
                ctx, candidate, routine, formal_id))
            return false;
        *selected_out = true;
    }
    return true;
}

bool store_landing_scalar_store_transparent(SemanticContext *ctx,
    const FunctionParamFlowIndexClaims *claims, ASTNode *candidate)
{
    if (ctx == NULL || claims == NULL || candidate == NULL
        || candidate->type != AST_CALL
        || !ast_call_semantic_callee_is_stdlib(candidate)
        || ast_call_semantic_callee_declared_callable(candidate)
        || ast_call_semantic_callee_decl_id(candidate) != 0
        || ast_call_semantic_callee_value_binding_id(candidate) != 0)
        return false;
    ASTNode *callee = ast_call_callee(candidate);
    ASTNode *receiver = ast_call_argument(candidate, 0);
    const char *name = callee != NULL && callee->type == AST_IDENTIFIER
        ? ast_identifier_name(callee) : NULL;
    if (name == NULL || ast_identifier_binding_syntax_id(callee) != 0
        || receiver == NULL || receiver->type != AST_IDENTIFIER
        || !((strcmp(name, "ArrayPush") == 0
                && ast_call_arg_count(candidate) == 2)
            || (strcmp(name, "ArraySet") == 0
                && ast_call_arg_count(candidate) == 3)))
        return false;
    const FunctionParamFlowIndexClaim *call_claim =
        store_landing_claim(claims, candidate);
    const FunctionParamFlowIndexClaim *receiver_claim =
        store_landing_claim(claims, receiver);
    bool reachable = false;
    bool current_execution = semantic_param_publication_execution(
        ctx, candidate, &reachable);
    const Type *element = receiver_claim != NULL
        && receiver_claim->value_ready && !receiver_claim->value_meta
        && type_is_constructed_named(receiver_claim->value_type, "Array")
        ? type_get_constructed_arg(receiver_claim->value_type, 0) : NULL;
    return call_claim != NULL && receiver_claim != NULL
        && call_claim->semantic_promoted
        && call_claim->snapshot_semantic_complete
        && call_claim->execution_present && call_claim->reachable
        && current_execution && reachable
        && publication_physical_scalar(element);
}

bool store_landing_pure_replay_expression(const ASTNode *node,
    size_t depth)
{
    if (node == NULL || depth > 64) return false;
    if (node->type == AST_IDENTIFIER || node->type == AST_NUMBER
        || node->type == AST_STRING || node->type == AST_BOOLEAN)
        return true;
    if (node->type != AST_CALL
        || !ast_call_semantic_callee_is_stdlib(node)
        || ast_call_semantic_callee_declared_callable(node)
        || ast_call_semantic_callee_decl_id(node) != 0
        || ast_call_semantic_callee_value_binding_id(node) != 0)
        return false;
    const ASTNode *callee = ast_call_callee(node);
    const char *name = callee != NULL && callee->type == AST_IDENTIFIER
        ? ast_identifier_name(callee) : NULL;
    bool pure = name != NULL && ast_identifier_binding_syntax_id(callee) == 0
        && (strcmp(name, "ArrayLength") == 0
            || strcmp(name, "Concat") == 0
            || strcmp(name, "StringConcat") == 0
            || strcmp(name, "ToString") == 0
            || strcmp(name, "ToInt") == 0);
    if (!pure) return false;
    for (size_t i = 0; i < ast_call_arg_count(node); i++)
        if (!store_landing_pure_replay_expression(
                ast_call_argument(node, i), depth + 1))
            return false;
    return true;
}
