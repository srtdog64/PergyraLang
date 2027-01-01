#include "array_storage_result_owner_shared.h"

bool
owned_string_call_current(SemanticContext *ctx, const ASTNode *call,
    const ArrayStorageResultVisit *visit)
{
    if (call == NULL || call->type != AST_CALL) return false;
    const ASTNode *source = NULL;
    if (semantic_array_storage_independent_call_result(call, ctx))
        return semantic_array_storage_return_elements_owned((ASTNode *)call, ctx, &source)
            && source == NULL;
    const Type *result = NULL;
    ASTNode *callee = semantic_param_publication_declared_result(ctx, call, &result);
    return callee != NULL && type_is_constructed_named(result, "Array")
        && type_equals(type_get_constructed_arg(result, 0), TYPE_STRING)
        && owned_function_result_current(ctx, callee, result, visit, true, call);
}

static bool
owned_return_elements_current(SemanticContext *ctx, const ArrayStorageOwnedReturn *row,
    const ArrayStorageResultVisit *visit)
{
    const ASTNode *source = NULL;
    if (!semantic_array_storage_return_elements_current(row->value, ctx,
            &row->elements, &source))
        return false;
    if (row->source == ARRAY_RESULT_OWNED_BINDING
        && !semantic_array_storage_pending_owned_elements(ctx,
            row->binding_id, row->sequence)) return false;
    if (source == NULL || (source == row->value && row->source == ARRAY_RESULT_DECLARED_CALL))
        return true;
    return owned_string_call_current(ctx, source, visit);
}

/* A default Array formal owns no descriptor by declaration alone.  The exact
 * call owns the transfer proof: its named actual was exclusive at this call,
 * every earlier handoff preserved it, and the final callee summary says this
 * formal moves.  This is the last consumer of that receipt; it never falls
 * back to the mutable Symbol state left after the call. */
static const ArrayStoragePendingCallReceipt *
default_formal_transfer_current(SemanticContext *ctx,
    const ArrayStorageOwnedReturn *event, const ASTNode *result_call)
{
    ArrayStorageDeferredPreservationStore *storage =
        ctx != NULL ? ctx->array_storage_deferred_preservations : NULL;
    if (storage == NULL || !storage->finalized || event == NULL
        || event->source != ARRAY_RESULT_DEFAULT_FORMAL
        || event->decl == NULL || event->binding_id == 0
        || result_call == NULL || result_call->type != AST_CALL)
        return NULL;
    const ArrayStoragePendingCallReceipt *found = NULL;
    for (size_t i = 0; i < storage->call_count; i++) {
        const ArrayStoragePendingCallReceipt *source = &storage->calls[i].source;
        if (source->payload || source->call != result_call
            || source->callee_decl != event->decl
            || source->formal_id != event->binding_id)
            continue;
        if (found != NULL || !source->source_exclusive
            || source->formal_ordinal >= ast_func_param_count(event->decl)
            || !type_equals(source->binding_type, event->type)
            || !semantic_array_storage_pending_call_current(ctx, source)
            || !semantic_default_aggregate_formal_moves(
                ctx, event->decl, source->formal_ordinal)
            || !semantic_array_storage_pending_preserved(
                ctx, source->binding_id, source->sequence))
            return NULL;
        found = source;
    }
    return found;
}

/* The one actual `call` passes for the formal `formal_id` of `decl`. */
static const ASTNode *
call_actual_for_formal(SemanticContext *ctx, const ASTNode *call,
    const ASTNode *decl, uint32_t formal_id, size_t *formal_out)
{
    size_t formal = SIZE_MAX;
    for (size_t p = 0; p < ast_func_param_count(decl); p++) {
        if (ast_func_param_stable_id(ast_func_param(decl, p)) != formal_id)
            continue;
        if (formal != SIZE_MAX) return NULL;
        formal = p;
    }
    if (formal == SIZE_MAX || call == NULL || call->type != AST_CALL)
        return NULL;
    const ASTNode *found = NULL;
    for (size_t a = 0; a < ast_call_arg_count(call); a++) {
        size_t mapped = 0;
        if (!semantic_param_publication_formal_for_actual(ctx, call, a,
                &mapped)) return NULL;
        if (mapped != formal) continue;
        if (found != NULL) return NULL;
        found = ast_call_argument(call, a);
    }
    *formal_out = formal;
    return found;
}

/* An actual the caller built fresh: an Array literal, or a routine call whose
 * own result proof holds. Its descriptor only; an element facet is never
 * granted here. A landed copy of a named value is not one: a value moved
 * and read again stays with its own call proof. */
static bool
fresh_actual_descriptor_current(SemanticContext *ctx, const ASTNode *actual,
    const ArrayStorageResultVisit *visit)
{
    if (actual == NULL) return false;
    if (actual->type == AST_ARRAY_LITERAL) return true;
    if (actual->type != AST_CALL) return false;
    const Type *result = NULL;
    ASTNode *callee = semantic_param_publication_declared_result(
        ctx, actual, &result);
    if (callee != NULL)
        return owned_function_result_current(ctx, callee, result, visit,
            false, actual);
    return generic_function_result_current(ctx, actual, visit);
}

/* A default formal returned whole hands on its actual, which needs no
 * transfer receipt when the caller built it for this call: a fresh value, or
 * the Clone a landing put in the place of a value read again.
 * The actual is a smaller expression of the caller, so it is judged with the
 * caller's visits and may call the same routine again. */
static bool
default_formal_actual_fresh(SemanticContext *ctx,
    const ArrayStorageOwnedReturn *event, const ASTNode *result_call,
    const ArrayStorageResultVisit *visit)
{
    size_t formal = 0;
    const ASTNode *actual = result_call != NULL
        ? call_actual_for_formal(ctx, result_call, event->decl,
            event->binding_id, &formal) : NULL;
    return actual != NULL
        && (semantic_array_storage_independent_call_result(actual, ctx)
            || fresh_actual_descriptor_current(ctx, actual, visit));
}

static bool
default_formal_elements_current(SemanticContext *ctx,
    const ArrayStoragePendingCallReceipt *source)
{
    return source != NULL && source->elements_captured
        && source->elements.owned
        && semantic_array_storage_pending_owned_elements(
            ctx, source->binding_id, source->sequence)
        && semantic_array_storage_element_use_current(
            source->argument, ctx, &source->elements);
}

bool
owned_function_result_replay(SemanticContext *ctx, ASTNode *decl,
    const Type *result, const ArrayStorageResultVisit *parent, bool elements,
    const ASTNode *result_call, bool prepare,
    ArrayStorageLiteralResultObserver observer, void *user)
{
    ArrayStorageDeferredPreservationStore *storage =
        ctx != NULL ? ctx->array_storage_deferred_preservations : NULL;
    if (storage == NULL || !storage->finalized || decl == NULL || decl->type != AST_FUNC_DECL
        || !type_is_constructed_named(result, "Array")
        || !semantic_param_publication_routine_result_current(ctx, decl, result)) return false;
    for (const ArrayStorageResultVisit *at = parent; at != NULL; at = at->parent)
        if (at->decl == decl) return false;
    SlotFunctionLookup lookup = {ctx, ctx->program_root};
    FunctionParamFlowSummaryStore *flow = prepare
        ? function_param_flow_store_get(&lookup) : ctx->function_param_flow_summaries;
    FunctionParamFlowProgramPointIndex *index = NULL;
    if (flow == NULL || (!prepare && flow->program_point_indexes == NULL)) return false;
    if (prepare) {
        if (!function_param_flow_program_point_index_build(flow, decl, &index)) return false;
    } else {
        size_t at = function_param_flow_program_point_index_find(flow, ast_node_stable_id(decl));
        if (at == SIZE_MAX) return false;
        index = flow->program_point_indexes[at];
    }
    if (index == NULL || (observer != NULL && (index->function_decl != decl
            || !function_param_flow_index_roots_current(index)))
        || !function_param_flow_index_claims_current(ctx, index)) return false;
    /* Claims and projection are heap-owned; recursive callee index growth may
     * relocate the enclosing index vector, never these captured claim rows. */
    const FunctionParamFlowIndexClaims *claims = index->claims;
    if (claims == NULL) return false;
    const ArrayStorageResultVisit visit = {decl, parent};
    size_t reached = 0;
    for (size_t i = 0; i < claims->count; i++) {
        const FunctionParamFlowIndexClaim *claim = &claims->rows[i];
        if (claim->shape == AST_DEFER_STMT || claim->shape == AST_LAMBDA_EXPR ||
            claim->shape == AST_ASYNC_BLOCK || (claim->shape == AST_PARALLEL_BLOCK && !claim->parallel_join) ||
            claim->shape == AST_SPAWN_EXPR || claim->shape == AST_CHANNEL_SEND ||
            claim->shape == AST_TRANSACTION_BLOCK || claim->shape == AST_UNSAFE_BLOCK)
            return false;
        if (claim->shape != AST_RETURN) continue;
        bool reachable = false;
        if (!claim->semantic_promoted || !claim->snapshot_semantic_complete ||
            !claim->execution_present ||
            !semantic_param_publication_execution(ctx, claim->node, &reachable) ||
            claim->reachable != reachable) return false;
        if (!reachable) continue;
        const ArrayStorageOwnedReturn *event = NULL;
        for (size_t r = 0; r < storage->return_count; r++) {
            const ArrayStorageOwnedReturn *candidate = &storage->returns[r];
            if (candidate->decl != decl || candidate->statement != claim->node) continue;
            if (event != NULL) return false;
            event = candidate;
        }
        ASTNode *callee = NULL;
        const Type *callee_result = NULL;
        if (event == NULL || event->decl_id != ast_node_stable_id(decl) ||
            event->elements.function_id != event->decl_id ||
            event->statement_id != claim->id || !type_equals(event->type, result) ||
            !semantic_array_storage_return_source_current(ctx, event, &callee, &callee_result))
            return false;
        const ArrayStoragePendingCallReceipt *default_transfer =
            event->source == ARRAY_RESULT_DEFAULT_FORMAL
                ? default_formal_transfer_current(ctx, event, result_call) : NULL;
        if (event->source == ARRAY_RESULT_DEFAULT_FORMAL
            && default_transfer == NULL
            && !default_formal_actual_fresh(ctx, event, result_call, parent))
            return false;
        if (observer != NULL) {
            const ASTNode *declaration = NULL, *literal = NULL;
            if (elements || callee != NULL
                || !literal_return_current(ctx, claims, event, &declaration, &literal)
                || !observer(ctx, decl, claims, event, declaration, literal, user))
                return false;
        } else if ((callee != NULL && !owned_function_result_current(ctx, callee,
                callee_result, &visit, elements, event->value)) ||
            (elements && (event->source == ARRAY_RESULT_DEFAULT_FORMAL
                ? !default_formal_elements_current(ctx, default_transfer)
                : !owned_return_elements_current(ctx, event, &visit)))) return false;
        reached++;
    }
    if (reached == 0) return false;
    size_t recorded = 0;
    for (size_t r = 0; r < storage->return_count; r++)
        if (storage->returns[r].decl == decl) recorded++;
    return recorded == reached;
}

bool
owned_function_result_current(SemanticContext *ctx, ASTNode *decl,
    const Type *result, const ArrayStorageResultVisit *parent, bool elements,
    const ASTNode *result_call)
{
    return owned_function_result_replay(ctx, decl, result, parent, elements,
        result_call, true, NULL, NULL);
}

/* A generic routine whose declared result is one type parameter returns, on
 * every reachable path, its default formal of that type whole, and does
 * nothing else with it; no other formal, the receiver included, reaches the
 * result. The result of a call is then that call's actual. */
static uint32_t
generic_identity_returned_formal(SemanticContext *ctx, ASTNode *decl,
    const Type *declared)
{
    const char *param_name = type_generic_param_name(declared);
    SlotFunctionLookup lookup = {ctx, ctx->program_root};
    FunctionParamFlowSummaryStore *flow = function_param_flow_store_get(&lookup);
    FunctionParamFlowProgramPointIndex *index = NULL;
    if (param_name == NULL || flow == NULL || flow->failed
        || !function_param_flow_program_point_index_build(flow, decl, &index)
        || index == NULL || !function_param_flow_index_claims_current(ctx, index)
        || index->claims == NULL) return 0;
    const FunctionParamFlowIndexClaims *claims = index->claims;
    uint32_t returned = 0;
    for (size_t i = 0; i < claims->count; i++) {
        const FunctionParamFlowIndexClaim *claim = &claims->rows[i];
        if (claim->shape == AST_DEFER_STMT || claim->shape == AST_LAMBDA_EXPR ||
            claim->shape == AST_ASYNC_BLOCK || (claim->shape == AST_PARALLEL_BLOCK && !claim->parallel_join) ||
            claim->shape == AST_SPAWN_EXPR || claim->shape == AST_CHANNEL_SEND ||
            claim->shape == AST_TRANSACTION_BLOCK || claim->shape == AST_UNSAFE_BLOCK)
            return 0;
        if (claim->shape != AST_RETURN) continue;
        bool reachable = false;
        if (!claim->semantic_promoted || !claim->snapshot_semantic_complete ||
            !claim->execution_present ||
            !semantic_param_publication_execution(ctx, claim->node, &reachable) ||
            claim->reachable != reachable) return 0;
        if (!reachable) continue;
        const ASTNode *value = ast_return_value(claim->node);
        uint32_t binding = value != NULL && value->type == AST_IDENTIFIER
            ? semantic_param_publication_binding(ctx, value) : 0;
        if (binding == 0 || (returned != 0 && binding != returned))
            return 0;
        returned = binding;
    }
    if (returned == 0) return 0;
    bool formal_found = false;
    for (size_t p = 0; p < ast_func_param_count(decl); p++) {
        FuncParam *param = ast_func_param(decl, p);
        unsigned outward = SLOT_PARAM_SUMMARY_NONE;
        if (param == NULL || !function_param_flow_formal_outward_effects_current(
                ctx->function_param_flow_summaries, decl, p, &outward))
            return 0;
        if (ast_func_param_stable_id(param) != returned) {
            if ((outward & SLOT_PARAM_SUMMARY_RETURN_ESCAPE) != 0) return 0;
            continue;
        }
        const char *type_name = param->type != NULL ? ast_type_name(param->type) : NULL;
        if (param->mode != PARAM_MODE_DEFAULT || type_name == NULL
            || strcmp(type_name, param_name) != 0
            || outward != SLOT_PARAM_SUMMARY_RETURN_ESCAPE) return 0;
        formal_found = true;
    }
    return formal_found ? returned : 0;
}

static bool
generic_identity_result_current(SemanticContext *ctx, ASTNode *decl,
    const Type *declared, const ArrayStorageResultVisit *parent,
    const ASTNode *call)
{
    for (const ArrayStorageResultVisit *at = parent; at != NULL; at = at->parent)
        if (at->decl == decl) return false;
    size_t formal = 0;
    uint32_t returned = generic_identity_returned_formal(ctx, decl, declared);
    const ASTNode *actual = returned != 0
        ? call_actual_for_formal(ctx, call, decl, returned, &formal) : NULL;
    return actual != NULL
        && (semantic_array_storage_independent_call_result(actual, ctx)
            || fresh_actual_descriptor_current(ctx, actual, parent));
}

/* A generic routine's body facts hold for its declared result, whichever
 * type a call binds; the call adds only its instantiated Array type. The
 * descriptor is proved; an element facet is never granted for an instance. */
bool
generic_function_result_current(SemanticContext *ctx, const ASTNode *call,
    const ArrayStorageResultVisit *parent)
{
    const Type *declared = NULL, *instance = NULL;
    ASTNode *callee = semantic_param_publication_generic_declared_result(
        ctx, call, &declared, &instance);
    if (callee == NULL || !type_is_constructed_named(instance, "Array"))
        return false;
    if (type_is_constructed_named(declared, "Array"))
        return owned_function_result_replay(ctx, callee, declared, parent,
            false, call, true, NULL, NULL);
    return declared->kind == TYPE_KIND_GENERIC
        && generic_identity_result_current(ctx, callee, declared, parent, call);
}

static bool
result_actual_copy_selected(SemanticContext *ctx, const ASTNode *call,
    const ASTNode *callee, uint32_t formal_id)
{
    size_t formal = 0;
    const ASTNode *actual = call_actual_for_formal(ctx, call, callee,
        formal_id, &formal);
    /* `Same(Same(xs))`: the place is the inner call's argument. */
    if (actual != NULL && actual->type == AST_CALL)
        return semantic_array_storage_select_result_actual_copies(ctx, actual);
    return actual != NULL
        && (actual->type == AST_IDENTIFIER || actual->type == AST_MEMBER_ACCESS
            || actual->type == AST_ARRAY_ACCESS)
        && semantic_loan_copy_landing_select_carrier(ctx, actual)
        && semantic_loan_copy_landing_selected(ctx, actual);
}

/* A result without a transfer proof shares what a named actual still holds
 * when its callee returns that formal whole. The next analysis passes a
 * Clone of the actual. False when none was selected. */
bool
semantic_array_storage_select_result_actual_copies(SemanticContext *ctx,
    const ASTNode *call)
{
    const ArrayStorageDeferredPreservationStore *storage =
        ctx != NULL ? ctx->array_storage_deferred_preservations : NULL;
    if (storage == NULL || call == NULL || call->type != AST_CALL) return false;
    const Type *result = NULL, *instance = NULL;
    ASTNode *callee = semantic_param_publication_declared_result(ctx, call, &result);
    if (callee == NULL) {
        callee = semantic_param_publication_generic_declared_result(
            ctx, call, &result, &instance);
        if (callee != NULL && result->kind == TYPE_KIND_GENERIC)
            return type_is_constructed_named(instance, "Array")
                && result_actual_copy_selected(ctx, call, callee,
                    generic_identity_returned_formal(ctx, callee, result));
    }
    bool selected = false;
    for (size_t r = 0; callee != NULL && r < storage->return_count; r++) {
        const ArrayStorageOwnedReturn *event = &storage->returns[r];
        if (event->decl == callee && event->source == ARRAY_RESULT_DEFAULT_FORMAL
            && result_actual_copy_selected(ctx, call, callee, event->binding_id))
            selected = true;
    }
    return selected;
}

static bool
owned_binding_has_grounded_push(const FunctionParamFlowIndexClaims *claims,
                                uint32_t binding_id)
{
    if (claims == NULL || binding_id == 0)
        return false;
    for (size_t i = 0; i < claims->count; i++) {
        const FunctionParamFlowIndexClaim *row = &claims->rows[i];
        if (row->collection_effect_present
            && row->collection_effect_kind
                == PGY_COLLECTION_EFFECT_OWNED_STRING_PUSH
            && row->collection_effect_receiver == binding_id
            && row->execution_present && row->reachable)
            return true;
    }
    return false;
}

bool
owned_string_result_plan_current(SemanticContext *ctx, ASTNode *decl,
    const Type *result, const ArrayStorageResultVisit *parent,
    const ASTNode *result_call)
{
    ArrayStorageDeferredPreservationStore *storage =
        ctx != NULL ? ctx->array_storage_deferred_preservations : NULL;
    FunctionParamFlowSummaryStore *flow =
        ctx != NULL ? ctx->function_param_flow_summaries : NULL;
    if (storage == NULL || flow == NULL || decl == NULL
        || !owned_function_result_current(
            ctx, decl, result, parent, true, result_call))
        return false;
    for (const ArrayStorageResultVisit *at = parent; at != NULL; at = at->parent)
        if (at->decl == decl)
            return false;
    size_t index_at = function_param_flow_program_point_index_find(
        flow, ast_node_stable_id(decl));
    if (index_at == SIZE_MAX)
        return false;
    FunctionParamFlowIndexClaims *claims =
        flow->program_point_indexes[index_at]->claims;
    if (!function_param_flow_index_claims_current(ctx,
            flow->program_point_indexes[index_at]) || claims == NULL)
        return false;

    const ArrayStorageResultVisit visit = {decl, parent};
    bool grounded = false;
    size_t reached = 0;
    for (size_t i = 0; i < storage->return_count; i++) {
        const ArrayStorageOwnedReturn *event = &storage->returns[i];
        if (event->decl != decl)
            continue;
        reached++;
        ASTNode *callee = NULL;
        const Type *callee_result = NULL;
        if (!semantic_array_storage_return_source_current(
                ctx, event, &callee, &callee_result))
            return false;
        if (event->source == ARRAY_RESULT_INDEPENDENT_CALL) {
            grounded = true;
        } else if (event->source == ARRAY_RESULT_DECLARED_CALL) {
            if (callee == NULL || !owned_string_result_plan_current(
                    ctx, callee, callee_result, &visit, event->value))
                return false;
            grounded = true;
        } else if (event->source == ARRAY_RESULT_LITERAL) {
            if (event->value == NULL || event->value->type != AST_ARRAY_LITERAL)
                return false;
            /* The full return replay above already proved every element's
             * ownership. A nonempty literal grounds that proof; an empty
             * literal alone must not ground an owned-element result cycle. */
            if (ast_array_literal_count(event->value) != 0)
                grounded = true;
        } else if (event->source == ARRAY_RESULT_OWNED_BINDING) {
            const PgyCollectionOwnershipFact *fact =
                semantic_collection_ownership_fact_find(
                    ctx, event->decl_id, event->binding_id);
            if (fact == NULL
                || fact->disposition != PGY_COLLECTION_DISPOSITION_LIVE)
                return false;
            if (fact->origin == PGY_COLLECTION_ORIGIN_MAP_KEYS
                || fact->origin == PGY_COLLECTION_ORIGIN_CLONE
                || owned_binding_has_grounded_push(claims, event->binding_id)) {
                grounded = true;
            } else if (fact->origin != PGY_COLLECTION_ORIGIN_EMPTY_LITERAL) {
                const ASTNode *source = fact->return_elements_source;
                const Type *source_result = NULL;
                ASTNode *source_decl = source != NULL && source->type == AST_CALL
                    ? semantic_param_publication_declared_result(
                        ctx, source, &source_result) : NULL;
                if (source_decl == NULL || !owned_string_result_plan_current(
                        ctx, source_decl, source_result, &visit, source))
                    return false;
                grounded = true;
            }
        } else {
            return false;
        }
    }
    return reached != 0 && grounded;
}

bool
semantic_array_storage_function_result_owned(SemanticContext *ctx,
    ASTNode *decl, const Type *result)
{
    return owned_function_result_current(ctx, decl, result, NULL, false, NULL);
}
