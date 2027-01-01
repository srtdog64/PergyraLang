#include "array_storage_result_owner_shared.h"

bool
semantic_array_storage_default_formal_result_current(
    SemanticContext *ctx, ASTNode *decl, uint32_t formal_id)
{
    ArrayStorageDeferredPreservationStore *storage =
        ctx != NULL ? ctx->array_storage_deferred_preservations : NULL;
    FunctionParamFlowSummaryStore *flow =
        ctx != NULL ? ctx->function_param_flow_summaries : NULL;
    if (storage == NULL || decl == NULL || decl->type != AST_FUNC_DECL
        || formal_id == 0 || flow == NULL || flow->failed
        || !semantic_param_publication_inputs_ready(ctx))
        return false;
    size_t formal_matches = 0;
    for (size_t p = 0; p < ast_func_param_count(decl); p++) {
        FuncParam *formal = ast_func_param(decl, p);
        if (formal != NULL && ast_func_param_stable_id(formal) == formal_id
            && formal->mode == PARAM_MODE_DEFAULT
            && semantic_default_aggregate_formal_moves(ctx, decl, p))
            formal_matches++;
    }
    size_t index_at = function_param_flow_program_point_index_find(
        flow, ast_node_stable_id(decl));
    if (formal_matches != 1 || index_at == SIZE_MAX)
        return false;
    FunctionParamFlowProgramPointIndex *index =
        flow->program_point_indexes[index_at];
    if (!function_param_flow_index_claims_current(ctx, index)
        || index->claims == NULL)
        return false;
    size_t reached = 0, recorded = 0;
    for (size_t i = 0; i < index->claims->count; i++) {
        const FunctionParamFlowIndexClaim *claim = &index->claims->rows[i];
        if (claim->shape != AST_RETURN)
            continue;
        bool reachable = false;
        if (!claim->semantic_promoted || !claim->snapshot_semantic_complete
            || !claim->execution_present
            || !semantic_param_publication_execution(
                ctx, claim->node, &reachable)
            || claim->reachable != reachable)
            return false;
        if (!reachable)
            continue;
        const ArrayStorageOwnedReturn *event = NULL;
        for (size_t r = 0; r < storage->return_count; r++) {
            const ArrayStorageOwnedReturn *candidate = &storage->returns[r];
            if (candidate->decl != decl
                || candidate->statement != claim->node)
                continue;
            if (event != NULL)
                return false;
            event = candidate;
        }
        if (event == NULL || event->decl_id != ast_node_stable_id(decl)
            || event->statement_id != claim->id
            || event->source != ARRAY_RESULT_DEFAULT_FORMAL
            || event->binding_id != formal_id)
            return false;
        reached++;
    }
    for (size_t r = 0; r < storage->return_count; r++)
        if (storage->returns[r].decl == decl)
            recorded++;
    return reached != 0 && recorded == reached;
}

/* Declaration admission for a default formal moved into a returned Array as
 * one element (`return [value]`, `return [Clone(value)]`). Every reachable
 * Array return is a literal, which gives the result a fresh descriptor; the
 * formal is that literal's only element, whole, and nothing else in it. The
 * element's storage is the argument's, which the caller's move owner copies
 * or refuses at a later use (2026-10-18_default_aggregate_move). A returned
 * field, alias or call result of the formal is no such element. */
bool
semantic_array_storage_default_formal_element_result_current(
    SemanticContext *ctx, ASTNode *decl, uint32_t formal_id)
{
    ArrayStorageDeferredPreservationStore *storage =
        ctx != NULL ? ctx->array_storage_deferred_preservations : NULL;
    FunctionParamFlowSummaryStore *flow =
        ctx != NULL ? ctx->function_param_flow_summaries : NULL;
    if (storage == NULL || decl == NULL || decl->type != AST_FUNC_DECL
        || formal_id == 0 || flow == NULL || flow->failed
        || !semantic_param_publication_inputs_ready(ctx))
        return false;
    size_t index_at = function_param_flow_program_point_index_find(
        flow, ast_node_stable_id(decl));
    if (index_at == SIZE_MAX)
        return false;
    FunctionParamFlowProgramPointIndex *index =
        flow->program_point_indexes[index_at];
    if (!function_param_flow_index_claims_current(ctx, index)
        || index->claims == NULL)
        return false;
    size_t reached = 0, recorded = 0, elements = 0;
    for (size_t i = 0; i < index->claims->count; i++) {
        const FunctionParamFlowIndexClaim *claim = &index->claims->rows[i];
        if (claim->shape != AST_RETURN)
            continue;
        bool reachable = false;
        if (!claim->semantic_promoted || !claim->snapshot_semantic_complete
            || !claim->execution_present
            || !semantic_param_publication_execution(
                ctx, claim->node, &reachable)
            || claim->reachable != reachable)
            return false;
        if (!reachable)
            continue;
        const ArrayStorageOwnedReturn *event = NULL;
        for (size_t r = 0; r < storage->return_count; r++) {
            const ArrayStorageOwnedReturn *candidate = &storage->returns[r];
            if (candidate->decl != decl
                || candidate->statement != claim->node)
                continue;
            if (event != NULL)
                return false;
            event = candidate;
        }
        if (event == NULL || event->decl_id != ast_node_stable_id(decl)
            || event->statement_id != claim->id
            || event->source != ARRAY_RESULT_LITERAL || event->value == NULL
            || event->value->type != AST_ARRAY_LITERAL)
            return false;
        size_t count = ast_array_literal_count(event->value);
        if (count > 1)
            return false;
        if (count == 1) {
            ASTNode *element = ast_array_literal_element(event->value, 0);
            uint32_t builtin = 0;
            if (element != NULL && element->type == AST_CALL
                && ast_call_semantic_callee_builtin_kind(element, &builtin)
                && builtin == BUILTIN_CLONE && ast_call_arg_count(element) == 1)
                element = ast_call_argument(element, 0);
            if (element == NULL || element->type != AST_IDENTIFIER
                || semantic_param_publication_binding(ctx, element)
                    != formal_id)
                return false;
            elements++;
        }
        reached++;
    }
    for (size_t r = 0; r < storage->return_count; r++)
        if (storage->returns[r].decl == decl)
            recorded++;
    return reached != 0 && elements != 0 && recorded == reached;
}

/* Whether an argument of `call`, or of a call inside one, names `formal_id`. */
static bool
array_result_call_passes_formal(const ASTNode *call, uint32_t formal_id)
{
    if (call == NULL || call->type != AST_CALL) return false;
    for (size_t a = 0; a < ast_call_arg_count(call); a++) {
        const ASTNode *actual = ast_call_argument(call, a);
        const ASTNode *root = actual;
        while (root != NULL && (root->type == AST_MEMBER_ACCESS || root->type == AST_ARRAY_ACCESS))
            root = root->type == AST_MEMBER_ACCESS
                ? ast_member_object(root) : ast_array_access_array(root);
        if (root != NULL && root->type == AST_IDENTIFIER
            && ast_identifier_binding_syntax_id(root) == formal_id) return true;
        if (array_result_call_passes_formal(actual, formal_id)) return true;
    }
    return false;
}

/* A returned local that a call built from the formal: that call takes a Clone
 * of its argument, so the local starts with storage of its own. */
static bool
array_result_local_born_from_formal(SemanticContext *ctx,
    const ArrayStorageDeferredPreservationStore *storage,
    const ArrayStorageOwnedReturn *event, uint32_t formal_id)
{
    if (formal_id == 0 || event->source != ARRAY_RESULT_OWNED_BINDING) return false;
    for (size_t i = 0; i < storage->result_count; i++) {
        const ASTNode *call = storage->results[i].birth.call;
        if (storage->results[i].birth.binding_id == event->binding_id
            && array_result_call_passes_formal(call, formal_id)
            && semantic_array_storage_select_result_actual_copies(ctx, call))
            return true;
    }
    return false;
}

bool
semantic_array_storage_select_return_copies(
    SemanticContext *ctx, ASTNode *decl, uint32_t formal_id,
    bool *selected_out)
{
    ArrayStorageDeferredPreservationStore *storage =
        ctx != NULL ? ctx->array_storage_deferred_preservations : NULL;
    FunctionParamFlowSummaryStore *flow =
        ctx != NULL ? ctx->function_param_flow_summaries : NULL;
    if (selected_out == NULL)
        return false;
    *selected_out = false;
    if (storage == NULL || decl == NULL || decl->type != AST_FUNC_DECL
        || flow == NULL
        || flow->failed || !semantic_param_publication_inputs_ready(ctx))
        return false;

    size_t formal_matches = 0;
    for (size_t p = 0; p < ast_func_param_count(decl); p++) {
        FuncParam *formal = ast_func_param(decl, p);
        if (formal != NULL && ast_func_param_stable_id(formal) == formal_id
            && (formal->mode == PARAM_MODE_DEFAULT
                || formal->mode == PARAM_MODE_MUT_REF))
            formal_matches++;
    }
    size_t index_at = function_param_flow_program_point_index_find(
        flow, ast_node_stable_id(decl));
    if ((formal_id != 0 && formal_matches != 1) || index_at == SIZE_MAX)
        return false;
    FunctionParamFlowProgramPointIndex *index =
        flow->program_point_indexes[index_at];
    if (!function_param_flow_index_claims_current(ctx, index)
        || index->claims == NULL)
        return false;

    size_t selected = 0;
    for (size_t i = 0; i < index->claims->count; i++) {
        const FunctionParamFlowIndexClaim *claim = &index->claims->rows[i];
        if (claim->shape != AST_RETURN)
            continue;
        bool reachable = false;
        if (!claim->semantic_promoted || !claim->snapshot_semantic_complete
            || !claim->execution_present
            || !semantic_param_publication_execution(
                ctx, claim->node, &reachable)
            || claim->reachable != reachable)
            return false;
        if (!reachable)
            continue;

        const ArrayStorageOwnedReturn *event = NULL;
        for (size_t r = 0; r < storage->return_count; r++) {
            const ArrayStorageOwnedReturn *candidate = &storage->returns[r];
            if (candidate->decl != decl
                || candidate->statement != claim->node)
                continue;
            if (event != NULL)
                return false;
            event = candidate;
        }
        if (event == NULL || event->decl_id != ast_node_stable_id(decl)
            || event->statement_id != claim->id)
            return false;
        bool kept = event->source == ARRAY_RESULT_CALLER_STORAGE
            && (formal_id == 0 || event->binding_id == formal_id);
        /* A call result that carries the formal, or a place without a proof
         * of its own, is copied as a whole. */
        bool handed_on = formal_id != 0
            && ((event->source == ARRAY_RESULT_DECLARED_CALL
                    && array_result_call_passes_formal(event->value, formal_id))
                || (event->source == ARRAY_RESULT_UNPROVED && event->value != NULL
                    && (event->value->type == AST_IDENTIFIER
                        || event->value->type == AST_MEMBER_ACCESS
                        || event->value->type == AST_ARRAY_ACCESS)));
        if (array_result_local_born_from_formal(ctx, storage, event, formal_id)) {
            selected++;
            continue;
        }
        if (!kept && !handed_on && (event->source != ARRAY_RESULT_DEFAULT_FORMAL
            || event->binding_id != formal_id))
            continue;

        ASTNode *callee = NULL;
        const Type *callee_result = NULL;
        if (event->value == NULL || ast_node_stable_id(event->value) == 0
            || !type_is_constructed_named(event->type, "Array")
            || (!kept && !handed_on && (!semantic_array_storage_return_source_current(
                    ctx, event, &callee, &callee_result)
                || callee != NULL || callee_result != NULL))
            || !semantic_loan_copy_landing_select_typed_carrier(
                ctx, event->value, event->type))
            return false;
        selected++;
    }
    *selected_out = selected != 0;
    return true;
}

bool
semantic_array_storage_default_formal_call_result_consumed_current(
    SemanticContext *ctx, const ArrayStoragePendingCallReceipt *source)
{
    FunctionParamFlowSummaryStore *flow =
        ctx != NULL ? ctx->function_param_flow_summaries : NULL;
    if (flow == NULL || flow->failed || source == NULL || source->payload
        || source->call == NULL || source->call->type != AST_CALL
        || source->caller_decl == NULL || source->callee_decl == NULL
        || source->call_id == 0
        || source->call_id != ast_node_stable_id(source->call)
        || source->formal_id == 0
        || !semantic_array_storage_default_formal_result_current(
            ctx, source->callee_decl, source->formal_id))
        return false;
    return function_param_flow_call_result_consumed_current(flow,
        source->caller_decl, source->call);
}

bool
semantic_array_storage_owned_result_current(SemanticContext *ctx, const ASTNode *call)
{
    ArrayStorageDeferredPreservationStore *storage =
        ctx != NULL ? ctx->array_storage_deferred_preservations : NULL;
    if (storage == NULL || !storage->finalized || call == NULL || call->type != AST_CALL)
        return false;
    if (semantic_array_storage_independent_call_result(call, ctx)) return true;
    const Type *result = NULL;
    ASTNode *callee = semantic_param_publication_declared_result(ctx, call, &result);
    if (callee != NULL)
        return owned_function_result_current(ctx, callee, result, NULL, false, call);
    return generic_function_result_current(ctx, call, NULL);
}

bool
semantic_array_storage_owned_string_result_current(SemanticContext *ctx,
    const ASTNode *call)
{
    return owned_string_call_current(ctx, call, NULL);
}

bool
semantic_array_storage_fresh_owned_string_result_current(
    SemanticContext *ctx, const ASTNode *call)
{
    if (call == NULL || call->type != AST_CALL)
        return false;
    if (semantic_array_storage_independent_call_result(call, ctx))
        return true;
    const Type *result = NULL;
    ASTNode *decl = semantic_param_publication_declared_result(
        ctx, call, &result);
    return decl != NULL && owned_string_result_plan_current(
        ctx, decl, result, NULL, call);
}

/* A literal's bytes are permanent, but its Array descriptor and element
 * cleanup rights are separate. This facet never changes elements.owned. */
static bool
literal_array_children_current(SemanticContext *ctx,
    const FunctionParamFlowIndexClaims *claims, const ASTNode *literal,
    const Type *type)
{
    if (literal == NULL || literal->type != AST_ARRAY_LITERAL || claims == NULL
        || ast_array_literal_count(literal) == 0 || ast_node_stable_id(literal) == 0
        || !type_is_constructed_named(type, "Array")
        || !type_equals(type_get_constructed_arg(type, 0), TYPE_STRING)) return false;
    SemanticPublishedValue array = semantic_param_publication_value(ctx, literal);
    if (!array.ok || array.meta || !type_equals(array.type, type)) return false;
    const FunctionParamFlowIndexClaim *parent = NULL;
    for (size_t r = 0; r < claims->count; r++)
        if (claims->rows[r].node == literal) {
            if (parent != NULL) return false;
            parent = &claims->rows[r];
        }
    if (parent == NULL || parent->shape != AST_ARRAY_LITERAL
        || parent->id != ast_node_stable_id(literal)
        || parent->child_count != ast_array_literal_count(literal)) return false;
    for (size_t i = 0; i < parent->child_count; i++) {
        ASTNode *child = ast_array_literal_element(literal, i);
        SemanticPublishedValue value = semantic_param_publication_value(ctx, child);
        size_t seen = 0;
        if (child == NULL || child->type != AST_STRING
            || parent->children[i] != child || parent->child_ids[i] == 0
            || parent->child_ids[i] != ast_node_stable_id(child)
            || !value.ok || value.meta || !type_equals(value.type, TYPE_STRING)) return false;
        for (size_t r = 0; r < claims->count; r++)
            if (claims->rows[r].node == child && claims->rows[r].shape == AST_STRING
                && claims->rows[r].id == ast_node_stable_id(child)) seen++;
        if (seen != 1) return false;
    }
    return true;
}

/* Every reference to this binding must be an exact RETURN of its descriptor.
 * Calls, aliases, indexed writes, captures and replacements have other parent
 * roles and cannot silently preserve this literal-only lifetime property. */
static bool
literal_local_uses_current(SemanticContext *ctx,
    const FunctionParamFlowIndexClaims *claims,
    const ArrayStorageOwnedReturn *event)
{
    size_t uses = 0;
    bool selected_return = false;
    for (size_t r = 0; r < claims->count; r++) {
        const FunctionParamFlowIndexClaim *reference = &claims->rows[r];
        if (reference->shape != AST_IDENTIFIER
            || reference->binding != event->binding_id)
            continue;
        SemanticPublishedValue value = semantic_param_publication_value(ctx, reference->node);
        if (reference->id == 0 || reference->id != ast_node_stable_id(reference->node)
            || semantic_param_publication_binding(ctx, reference->node) != event->binding_id
            || !value.ok || value.meta || !type_is_constructed_named(value.type, "Array")
            || !type_equals(type_get_constructed_arg(value.type, 0), TYPE_STRING)) return false;
        size_t parents = 0;
        for (size_t p = 0; p < claims->count; p++) {
            const FunctionParamFlowIndexClaim *parent = &claims->rows[p];
            for (size_t c = 0; c < parent->child_count; c++)
                if (parent->children[c] == reference->node) {
                    if (parent->shape != AST_RETURN
                        || ast_return_value(parent->node) != reference->node
                        || parent->child_ids[c] != reference->id) return false;
                    if (reference->node == event->value
                        && parent->node == event->statement) selected_return = true;
                    parents++;
                }
        }
        if (parents != 1) return false;
        uses++;
    }
    return uses != 0 && selected_return;
}

bool
literal_return_current(SemanticContext *ctx,
    const FunctionParamFlowIndexClaims *claims, const ArrayStorageOwnedReturn *event,
    const ASTNode **declaration_out, const ASTNode **literal_out)
{
    const ASTNode *declaration = NULL, *literal = NULL;
    if (event == NULL || event->elements.owned || event->elements.dependency_call != NULL
        || event->elements.dependency_call_id != 0) return false;
    if (event->source == ARRAY_RESULT_LITERAL) {
        literal = event->value;
    } else if (event->source == ARRAY_RESULT_OWNED_BINDING) {
        if (event->binding_id == 0 || event->value->type != AST_IDENTIFIER
            || ast_identifier_binding_syntax_id(event->value) != event->binding_id)
            return false;
        for (size_t r = 0; r < claims->count; r++)
            if (claims->rows[r].id == event->binding_id) {
                if (declaration != NULL || claims->rows[r].shape != AST_LET_DECL)
                    return false;
                declaration = claims->rows[r].node;
            }
        if (declaration == NULL || ast_let_is_mutable(declaration)
            || ast_let_is_alias(declaration)) return false;
        literal = ast_let_initializer(declaration);
        const PgyCollectionOwnershipFact *fact = semantic_collection_ownership_fact_find(
            ctx, event->decl_id, event->binding_id);
        if (fact == NULL || fact->function_syntax_id != event->decl_id
            || fact->binding_syntax_id != event->binding_id
            || fact->origin != PGY_COLLECTION_ORIGIN_BORROWED_LITERAL
            || fact->element_ownership != PGY_STRING_ARRAY_BORROWED_ELEMENTS
            || fact->source_binding_syntax_id != 0
            || fact->disposition != PGY_COLLECTION_DISPOSITION_LIVE
            || literal == NULL || fact->origin_syntax_id != ast_node_stable_id(literal)
            || !literal_local_uses_current(ctx, claims, event)) return false;
    } else return false;
    if (!literal_array_children_current(ctx, claims, literal, event->type)) return false;
    *declaration_out = declaration;
    *literal_out = literal;
    return true;
}

static bool
literal_result_replay(SemanticContext *ctx, const ASTNode *result_call,
    ArrayStorageLiteralResultObserver observer, void *user, bool prepare)
{
    ArrayStorageDeferredPreservationStore *storage =
        ctx != NULL ? ctx->array_storage_deferred_preservations : NULL;
    if (storage == NULL || !storage->finalized || ctx->has_error || observer == NULL
        || result_call == NULL || result_call->type != AST_CALL
        || ast_node_stable_id(result_call) == 0
        || !ast_call_semantic_callee_declared_callable(result_call)
        || ast_call_semantic_callee_value_binding_id(result_call) != 0)
        return false;
    const Type *result = NULL;
    ASTNode *decl = semantic_param_publication_declared_result(ctx, result_call, &result);
    if (decl == NULL || ast_node_stable_id(decl) == 0
        || ast_call_semantic_callee_decl_id(result_call) != ast_node_stable_id(decl)
        || !type_is_constructed_named(result, "Array")
        || !type_equals(type_get_constructed_arg(result, 0), TYPE_STRING)
        || (!prepare && ctx->function_param_flow_summaries == NULL)) return false;
    return owned_function_result_replay(ctx, decl, result, NULL, false,
        result_call, prepare, observer, user);
}

bool
semantic_array_storage_literal_result_prepare(SemanticContext *ctx,
    const ASTNode *result_call, ArrayStorageLiteralResultObserver observer,
    void *user)
{
    if (ctx == NULL || (ctx->function_param_flow_summaries != NULL
        && ctx->function_param_flow_summaries->validating_current)) return false;
    return literal_result_replay(ctx, result_call, observer, user, true);
}

bool
semantic_array_storage_literal_result_current(SemanticContext *ctx,
    const ASTNode *result_call, ArrayStorageLiteralResultObserver observer,
    void *user)
{
    bool previous = false;
    if (!function_param_flow_current_begin(ctx, &previous)) return false;
    bool current = literal_result_replay(ctx, result_call, observer, user, false);
    function_param_flow_current_end(ctx, previous);
    return current;
}
