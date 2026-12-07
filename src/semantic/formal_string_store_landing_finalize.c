#include "formal_string_store_landing_owner_shared.h"

static bool store_landing_pure_let_transparent(SemanticContext *ctx,
    const FunctionParamFlowIndexClaims *claims, ASTNode *candidate)
{
    if (ctx == NULL || claims == NULL || candidate == NULL
        || candidate->type != AST_LET_DECL)
        return false;
    const FunctionParamFlowIndexClaim *claim =
        store_landing_claim(claims, candidate);
    bool reachable = false;
    bool current_execution = semantic_param_publication_execution(
        ctx, candidate, &reachable);
    return claim != NULL && claim->semantic_promoted
        && claim->snapshot_semantic_complete
        && claim->execution_present && claim->reachable
        && current_execution && reachable
        && store_landing_pure_replay_expression(
            ast_let_initializer(candidate), 0);
}

static const FunctionParamFlowIndexClaim *store_landing_parent_claim(
    const FunctionParamFlowIndexClaims *claims, const ASTNode *child,
    size_t *child_ordinal_out)
{
    const FunctionParamFlowIndexClaim *found = NULL;
    size_t found_child = SIZE_MAX;
    if (claims == NULL || child == NULL || child_ordinal_out == NULL)
        return NULL;
    for (size_t r = 0; r < claims->count; r++) {
        const FunctionParamFlowIndexClaim *row = &claims->rows[r];
        for (size_t c = 0; c < row->child_count; c++) {
            if (row->children[c] != child) continue;
            if (found != NULL) return NULL;
            found = row;
            found_child = c;
        }
    }
    if (found == NULL || found_child == SIZE_MAX) return NULL;
    *child_ordinal_out = found_child;
    return found;
}

static bool store_landing_select_contiguous_formals(SemanticContext *ctx,
    ASTNode *routine, uint32_t seed_id, uint32_t seed_formal_id)
{
    FunctionParamFlowSummaryStore *flow = ctx->function_param_flow_summaries;
    FunctionParamFlowProgramPointIndex *index = NULL;
    /* The flow index is demand-owned.  A routine that no earlier consumer
     * queried legitimately has no row yet; ask its owner to publish the
     * current snapshot instead of silently falling back to one store per
     * whole-program analysis. */
    size_t at = function_param_flow_program_point_index_find(
        flow, ast_node_stable_id(routine));
    if (at == SIZE_MAX) {
        if (!function_param_flow_program_point_index_build(flow, routine, &index)
            || index == NULL) return false;
    } else {
        index = &flow->program_point_indexes[at];
    }
    if (index->function_decl != routine
        || !function_param_flow_index_roots_current(index)
        || !function_param_flow_syntax_claims_current(NULL, index->claims))
        return true;
    const FunctionParamFlowIndexClaim *seed = NULL;
    for (size_t c = 0; c < index->claims->count; c++)
        if (index->claims->rows[c].id == seed_id) {
            if (seed != NULL) return true;
            seed = &index->claims->rows[c];
        }
    if (seed == NULL || seed->node == NULL) return true;
    uint32_t current_seed_formal_id = 0;
    if (!store_landing_batch_candidate(ctx, index->claims, routine,
            seed->node, &current_seed_formal_id)
        || current_seed_formal_id != seed_formal_id)
        return true;
    const ASTNode *child = seed->node;
    const FunctionParamFlowIndexClaim *block = NULL;
    size_t child_ordinal = SIZE_MAX;
    for (size_t depth = 0; depth < index->claims->count; depth++) {
        const FunctionParamFlowIndexClaim *parent =
            store_landing_parent_claim(index->claims, child, &child_ordinal);
        if (parent == NULL) return true;
        if (parent->shape == AST_BLOCK) {
            block = parent;
            break;
        }
        child = parent->node;
    }
    if (block == NULL || child_ordinal >= block->child_count) return true;
    /* Only a straight-line run in the seed's nearest block is replayed.
     * Exact scalar Array stores and side-effect-free scalar/String lets are
     * transparent; a branch, assignment, user call, or other statement ends
     * the snapshot. Every scheduled store is fully checked on replay. */
    for (size_t c = child_ordinal + 1; c < block->child_count; c++) {
        ASTNode *candidate = block->children[c];
        uint32_t candidate_formal_id = 0;
        if (store_landing_batch_candidate(
                ctx, index->claims, routine, candidate,
                &candidate_formal_id)) {
            if (!store_landing_record_for_routine(
                    ctx, candidate, routine, candidate_formal_id))
                return false;
            continue;
        }
        if (store_landing_scalar_store_transparent(
                ctx, index->claims, candidate))
            continue;
        if (store_landing_pure_let_transparent(
                ctx, index->claims, candidate))
            continue;
        break;
    }
    return true;
}

const ASTNode *store_landing_compiler_clone_input(
    const ASTNode *value)
{
    uint32_t builtin = 0;
    return value != NULL && value->type == AST_CALL
        && ast_call_compiler_builtin(value)
        && ast_call_arg_count(value) == 1
        && ast_call_semantic_callee_builtin_kind(value, &builtin)
        && builtin == BUILTIN_CLONE
        && ast_call_semantic_callee_is_stdlib(value)
        && ast_call_semantic_callee_decl_id(value) == 0
        && ast_call_semantic_callee_value_binding_id(value) == 0
        ? ast_call_argument(value, 0) : NULL;
}

/* A direct producer or an earlier fixed-point round can make one push owned
 * before its peers.  If the same fresh local Array still has shallow String
 * pushes, select every one of those shallow calls in the same landing batch.
 * An independent result keeps its exact direct-transfer receipt instead of
 * being copied a second time. */
static bool store_landing_select_mixed_local_receiver_pushes(
    SemanticContext *ctx)
{
    FunctionParamPublicationStore *publication = ctx != NULL
        ? ctx->function_param_publications : NULL;
    if (publication == NULL || !semantic_param_publication_inputs_ready(ctx))
        return false;
    if (publication->node_capacity == 0)
        return true;
    if (publication->node_capacity > SIZE_MAX / sizeof(ASTNode *))
        return false;
    ASTNode **owned_seed = calloc(publication->node_capacity,
        sizeof(*owned_seed));
    ASTNode **shallow_seeds = calloc(publication->node_capacity,
        sizeof(*shallow_seeds));
    uint32_t *shallow_bindings = calloc(publication->node_capacity,
        sizeof(*shallow_bindings));
    unsigned char *typed_owned_seed = calloc(publication->node_capacity,
        sizeof(*typed_owned_seed));
    if (owned_seed == NULL || shallow_seeds == NULL
        || shallow_bindings == NULL || typed_owned_seed == NULL) {
        free(owned_seed);
        free(shallow_seeds);
        free(shallow_bindings);
        free(typed_owned_seed);
        return false;
    }
    size_t shallow_count = 0;
    for (size_t i = 0; i < publication->node_capacity; i++) {
        PublishedNode *seed_row = &publication->nodes[i];
        ASTNode *seed = (ASTNode *)seed_row->node;
        bool general_push = collection_call_is_unshadowed_builtin(
            seed, "ArrayPush");
        bool owned_push = collection_call_is_unshadowed_builtin(
            seed, "ArrayPushOwnedString");
        bool general_set = collection_call_is_unshadowed_builtin(
            seed, "ArraySet");
        if (seed_row->id == 0 || seed == NULL || seed->type != AST_CALL
            || seed_row != publication_result_current(ctx, seed)
            || seed_row->caller == NULL || seed_row->caller_id == 0
            || !seed_row->execution_present || !seed_row->reachable
            || (!general_push && !owned_push && !general_set)
            || ((general_push || owned_push)
                && ast_call_arg_count(seed) != 2)
            || (general_set && ast_call_arg_count(seed) != 3)
            || !semantic_param_publication_checked_call(ctx, seed)
            || !semantic_param_publication_checked_argument(ctx, seed, 0)
            || !semantic_param_publication_checked_argument(ctx, seed,
                general_set ? 2 : 1))
            continue;
        ASTNode *receiver = ast_call_argument(seed, 0);
        uint32_t binding = receiver != NULL
            && receiver->type == AST_IDENTIFIER
            ? semantic_param_publication_binding(ctx, receiver) : 0;
        uint32_t kind = 0, effect_receiver = 0, source = 0;
        PublishedNode *binding_row = binding != 0
            ? publication_node_by_id(publication, binding) : NULL;
        if (binding == 0 || binding >= publication->node_capacity
            || binding_row == NULL
            || binding_row->node == NULL
            || binding_row->node->type != AST_LET_DECL
            || !ast_call_semantic_collection_effect(seed, &kind,
                &effect_receiver, &source)
            || effect_receiver != binding)
            continue;
        bool copied_empty_local =
            kind == PGY_COLLECTION_EFFECT_SHALLOW_MUTATION
            && source == 0
            && general_push
            && store_landing_planned_kind(seed, ctx,
                PGY_STRING_STORE_LANDING_VALUE_COPY)
            && semantic_collection_owned_string_empty_local_origin_for_routine(
                receiver, seed_row->caller, ctx);
        const ASTNode *set_value = general_set
            ? ast_call_argument(seed, 2) : NULL;
        const ASTNode *set_value_path =
            store_landing_compiler_clone_input(set_value);
        if (set_value_path == NULL)
            set_value_path = set_value;
        bool selected_empty_local_set = general_set
            && kind == PGY_COLLECTION_EFFECT_SHALLOW_MUTATION
            && source == 0
            && set_value_path != NULL
            && set_value_path->type == AST_MEMBER_ACCESS
            && (store_landing_planned_kind(seed, ctx,
                    PGY_STRING_STORE_LANDING_VALUE_COPY)
                || store_landing_selected_kind(ctx, seed,
                    PGY_STRING_STORE_LANDING_VALUE_COPY))
            && semantic_collection_owned_string_empty_local_origin_for_routine(
                receiver, seed_row->caller, ctx);
        bool current_owned_push =
            kind == PGY_COLLECTION_EFFECT_OWNED_STRING_PUSH
            && source == 0
            && owned_push
            && semantic_collection_owned_string_push_effect_current(
                seed, receiver, ctx);
        bool planned_owned_push =
            store_landing_planned_kind(seed, ctx,
                PGY_STRING_STORE_LANDING_OWNED_PUSH)
            || store_landing_selected_kind(ctx, seed,
                PGY_STRING_STORE_LANDING_OWNED_PUSH);
        if (kind == PGY_COLLECTION_EFFECT_SHALLOW_MUTATION
            && source == 0 && general_push) {
            if (shallow_count >= publication->node_capacity) {
                free(owned_seed);
                free(shallow_seeds);
                free(shallow_bindings);
                free(typed_owned_seed);
                return false;
            }
            shallow_seeds[shallow_count] = seed;
            shallow_bindings[shallow_count++] = binding;
        }
        if (owned_seed[binding] == NULL
            && (current_owned_push || copied_empty_local
                || planned_owned_push
                || selected_empty_local_set
                || (kind == PGY_COLLECTION_EFFECT_OWNED_STRING_PUSH
                    && source != 0 && general_push)))
            owned_seed[binding] = seed;
        if (current_owned_push)
            typed_owned_seed[binding] = 1;
    }
    bool ok = true;
    for (size_t i = 0; i < shallow_count; i++) {
        uint32_t binding = shallow_bindings[i];
        if (binding == 0 || binding >= publication->node_capacity
            || owned_seed[binding] == NULL)
            continue;
        ASTNode *value = shallow_seeds[i] != NULL
            && ast_call_arg_count(shallow_seeds[i]) == 2
            ? ast_call_argument(shallow_seeds[i], 1) : NULL;
        bool selected = typed_owned_seed[binding] != 0
                || (value != NULL && value->type == AST_STRING)
            ? semantic_formal_string_store_landing_select_owned(
                ctx, shallow_seeds[i])
            : semantic_formal_string_store_landing_select_value_copy(
                ctx, shallow_seeds[i]);
        if (!selected) {
            ok = false;
            break;
        }
    }
    free(owned_seed);
    free(shallow_seeds);
    free(shallow_bindings);
    free(typed_owned_seed);
    if (!ok)
        return false;
    return true;
}

static bool
store_landing_definition_birth_copy_selected(SemanticContext *ctx,
    const ASTNode *value)
{
    const ASTNode *initializer =
        store_landing_unassigned_definition_birth(ctx, value);
    bool selected = false;
    if (initializer == NULL
        || !ast_subtree_intersects_stable_ids(initializer,
            ctx->loan_copy_landing_selected,
            ctx->loan_copy_landing_selected_count, &selected))
        return false;
    return selected;
}

static bool
store_landing_select_projected_owned_sets(SemanticContext *ctx)
{
    FunctionParamPublicationStore *publication = ctx != NULL
        ? ctx->function_param_publications : NULL;
    if (publication == NULL)
        return false;
    for (size_t i = 0; i < publication->node_capacity; i++) {
        PublishedNode *row = &publication->nodes[i];
        ASTNode *call = (ASTNode *)row->node;
        if (row->id == 0 || call == NULL || call->type != AST_CALL
            || row->id != ast_node_stable_id(call)
            || row != publication_result_current(ctx, call)
            || ast_call_arg_count(call) != 3
            || !collection_call_is_unshadowed_builtin(call, "ArraySet")
            || !semantic_param_publication_checked_call(ctx, call)
            || !semantic_param_publication_checked_argument(ctx, call, 0)
            || !semantic_param_publication_checked_argument(ctx, call, 2))
            continue;
        const ASTNode *receiver = ast_call_argument(call, 0);
        uint32_t binding = receiver != NULL
            && receiver->type == AST_IDENTIFIER
            ? semantic_param_publication_binding(ctx, receiver) : 0;
        PublishedNode *binding_row = binding != 0
            ? publication_node_by_id(publication, binding) : NULL;
        const ASTNode *declaration = binding_row != NULL
            ? binding_row->node : NULL;
        const ASTNode *initializer = declaration != NULL
            && declaration->type == AST_LET_DECL
            ? ast_let_initializer(declaration) : NULL;
        if (declaration == NULL || ast_node_stable_id(declaration) != binding
            || initializer == NULL
            || !semantic_loan_copy_landing_selected(ctx, initializer)
            || !semantic_loan_copy_landing_carrier_copies(ctx, initializer)
            || store_landing_kind_for_call(call, ctx)
                != PGY_STRING_STORE_LANDING_OWNED_SET)
            continue;
        /* The next parse wraps this exact receiver initializer in a whole-
         * value Clone.  The typed publication owns both the binding and the
         * checked ArraySet, so project only that selected edge and keep the
         * actual owned-set proof on replay. */
        if (!semantic_formal_store_landing_select_held(ctx, call, 2))
            return false;
    }
    return true;
}

bool semantic_formal_string_store_landing_finalize(SemanticContext *ctx)
{
    if (ctx == NULL || !semantic_param_publication_inputs_ready(ctx))
        return false;
    size_t seed_count = ctx->string_store_landing_selected_count;
    /* Formal-seed expansion consumes the flow index. An owned local literal
     * candidate does not: its exact binding, initializer, source call and
     * all-elements-owned premise are already published by their owners. */
    if (seed_count != 0 && ctx->function_param_flow_summaries == NULL)
        return false;
    for (size_t i = 0; i < seed_count; i++) {
        uint32_t routine_id = ctx->string_store_landing_selected_routines[i];
        uint32_t formal_id = ctx->string_store_landing_selected_formals[i];
        PendingRoutine *routine_row = publication_routine(
            ctx->function_param_publications, routine_id);
        ASTNode *routine = routine_row == NULL ? NULL : routine_row->decl;
        if (routine_id == 0)
            continue;
        if (routine == NULL || routine->type != AST_FUNC_DECL
            || ast_node_stable_id(routine) != routine_id)
            continue;
        if (!store_landing_select_contiguous_formals(ctx, routine,
                ctx->string_store_landing_selected[i], formal_id)) return false;
    }
    size_t candidate_count = ctx->owned_string_array_push_candidate_count;
    const ASTNode **candidate_routines = candidate_count == 0 ? NULL
        : calloc(candidate_count, sizeof(*candidate_routines));
    bool *candidate_current = candidate_count == 0 ? NULL
        : calloc(candidate_count, sizeof(*candidate_current));
    bool *candidate_normalizing = candidate_count == 0 ? NULL
        : calloc(candidate_count, sizeof(*candidate_normalizing));
    if (candidate_count != 0
        && (candidate_routines == NULL || candidate_current == NULL
            || candidate_normalizing == NULL)) {
        free(candidate_routines);
        free(candidate_current);
        free(candidate_normalizing);
        return false;
    }
    /* Validate every candidate against the same sealed generation before
     * publishing any diagnostic.  A rejected literal must not make a later,
     * unrelated returned-Array proof appear stale merely because the context
     * now contains an earlier error. */
    for (size_t i = 0; i < candidate_count; i++) {
        const OwnedStringArrayPushCandidate *candidate =
            &ctx->owned_string_array_push_candidates[i];
        if (candidate->kind ==
                OWNED_STRING_ARRAY_PUSH_CANDIDATE_MEMBER_VALUE_COPY
            && candidate->blocked_by_uncopyable_aggregate_reuse)
            continue;
        if (candidate->kind ==
                OWNED_STRING_ARRAY_PUSH_CANDIDATE_MEMBER_VALUE_COPY
            && store_landing_selected_kind(ctx, candidate->call,
                PGY_STRING_STORE_LANDING_OWNED_PUSH))
            continue;
        candidate_current[i] = candidate->kind ==
                OWNED_STRING_ARRAY_PUSH_CANDIDATE_MEMBER_VALUE_COPY
            ? store_landing_member_value_copy_candidate_current(
                ctx, candidate, &candidate_routines[i])
            : store_landing_owned_array_candidate_current(
                ctx, candidate, &candidate_routines[i],
                &candidate_normalizing[i]);
    }
    for (size_t i = 0; i < candidate_count; i++) {
        const OwnedStringArrayPushCandidate *candidate =
            &ctx->owned_string_array_push_candidates[i];
        if (candidate->kind ==
                OWNED_STRING_ARRAY_PUSH_CANDIDATE_MEMBER_VALUE_COPY
            && candidate->blocked_by_uncopyable_aggregate_reuse)
            continue;
        if (candidate->kind ==
                OWNED_STRING_ARRAY_PUSH_CANDIDATE_MEMBER_VALUE_COPY
            && store_landing_selected_kind(ctx, candidate->call,
                PGY_STRING_STORE_LANDING_OWNED_PUSH))
            continue;
        if (candidate_normalizing[i])
            continue;
        if (!candidate_current[i]) {
            ASTNode *source = candidate->call != NULL
                && ast_call_arg_count(candidate->call) == 2
                ? ast_call_argument(candidate->call, 1) : (ASTNode *)candidate->call;
            semantic_error_with_hints(ctx, PGY_CODE_SEM_BORROW_ESCAPE,
                PGY_CAUSE_BORROW_ESCAPE, PGY_FIX_USE_MOVE_OR_RETAIN_BINDING,
                source,
                candidate->kind ==
                    OWNED_STRING_ARRAY_PUSH_CANDIDATE_MEMBER_VALUE_COPY
                    ? "An aggregate member String copy candidate has no current owned-element path proof"
                    : "An independent String push has no current owned-Array element proof");
            continue;
        }
        if (candidate->kind ==
                OWNED_STRING_ARRAY_PUSH_CANDIDATE_MEMBER_VALUE_COPY
            && semantic_formal_string_store_landing_member_value_copy_selected(
                candidate->call, ctx)
            && !semantic_collection_record_member_value_copy_replay_effect(
                (ASTNode *)candidate->call,
                (ASTNode *)candidate->receiver, ctx)) {
            semantic_error(ctx, candidate->call,
                "Aggregate member String copy replay lost its exact ownership effect");
            continue;
        }
        if (!store_landing_record_for_routine_kind(
                ctx, candidate->call, candidate_routines[i], 0,
                candidate->kind ==
                    OWNED_STRING_ARRAY_PUSH_CANDIDATE_MEMBER_VALUE_COPY
                    ? PGY_STRING_STORE_LANDING_MEMBER_VALUE_COPY
                    : PGY_STRING_STORE_LANDING_OWNED_PUSH))
        {
            free(candidate_routines);
            free(candidate_current);
            free(candidate_normalizing);
            return false;
        }
    }
    free(candidate_routines);
    free(candidate_current);
    free(candidate_normalizing);
    if (!store_landing_select_mixed_local_receiver_pushes(ctx))
        return false;
    if (!store_landing_select_projected_owned_sets(ctx))
        return false;
    /* A copy selected inside a stored expression changes that expression's
     * backing before the next analysis. Do not publish the enclosing store's
     * stale pre-copy verdict. Independent stores remain batched; a store that
     * is still unsafe after the inner copy is selected again on replay. */
    size_t kept = 0;
    for (size_t i = 0; i < ctx->string_store_landing_selected_count; i++) {
        const ASTNode *call = ctx->string_store_landing_selected_nodes[i];
        bool nested_copy = false;
        if (call == NULL || call->type != AST_CALL || ast_call_arg_count(call) == 0
            || ast_node_stable_id(call) != ctx->string_store_landing_selected[i]
            || !ast_subtree_intersects_stable_ids(
                ast_call_argument(call, ast_call_arg_count(call) - 1),
                ctx->loan_copy_landing_selected,
                ctx->loan_copy_landing_selected_count, &nested_copy))
            return false;
        bool producer_copy =
            ctx->string_store_landing_selected_kinds[i]
                == PGY_STRING_STORE_LANDING_OWNED_PUSH
            && ast_call_arg_count(call) == 2
            && store_landing_definition_birth_copy_selected(
                ctx, ast_call_argument(call, 1));
        PgyStringStoreLandingKind selected_kind =
            ctx->string_store_landing_selected_kinds[i];
        bool projected_owned_store =
            (nested_copy || producer_copy)
            && selected_kind != PGY_STRING_STORE_LANDING_VALUE_COPY
            && store_landing_kind_for_call(call, ctx) == selected_kind;
        if ((nested_copy || producer_copy) && !projected_owned_store)
            continue;
        if (kept != i) {
            ctx->string_store_landing_selected[kept] =
                ctx->string_store_landing_selected[i];
            ctx->string_store_landing_selected_kinds[kept] =
                ctx->string_store_landing_selected_kinds[i];
            ctx->string_store_landing_selected_nodes[kept] = call;
            ctx->string_store_landing_selected_routines[kept] =
                ctx->string_store_landing_selected_routines[i];
            ctx->string_store_landing_selected_formals[kept] =
                ctx->string_store_landing_selected_formals[i];
        }
        kept++;
    }
    ctx->string_store_landing_selected_count = kept;
    return true;
}
