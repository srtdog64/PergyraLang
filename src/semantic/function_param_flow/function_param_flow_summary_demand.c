#include "function_param_flow_summary_shared.h"
#include "function_param_flow_closure_worklist.h"

static bool
function_param_flow_solve_active(FunctionParamFlowSummaryStore *store,
                                 ASTNode *site)
{
    size_t passes = 0;
    store->solving = true;
    store->active_had_recursion = false;
    /* Bound this demand closure, not the lifetime of the compilation. Completed
     * unrelated summaries remain cached; recursive revisits in this episode
     * still share the same cap. Body-evaluation telemetry stays cumulative. */
    store->work_units = 0;
    store->closure_frame_node_visits = 0;
    store->closure_read_count = 0;
    store->evaluating_plus_one = 0;

    /* After the first pass, a pass evaluates only the entries whose routine
     * read an entry that changed after the read. */
    bool marked;
    do {
        store->changed = false;
        for (size_t i = store->active_start; i < store->count; i++) {
            if (passes != 0 && !store->entries[i].dirty) { store->skipped_evaluations++; continue; }
            store->entries[i].state = FUNCTION_PARAM_FLOW_UNSEEN;
            store->entries[i].dirty = false;
        }
        for (size_t i = store->active_start; i < store->count; i++)
            (void)function_param_flow_evaluate(store, i);
        passes++;
        store->fixed_point_passes++;
        marked = false;
        if (store->failed)
            break;
        if (passes > (store->count - store->active_start + 1) * 7 + 1) {
            function_param_flow_fail(store, site,
                "recursive summary fixed point did not converge");
            for (size_t i = store->active_start; i < store->count; i++)
                store->entries[i].mask = SLOT_PARAM_SUMMARY_ALL;
            break;
        }
        for (size_t i = store->active_start; i < store->count; i++) marked |= store->entries[i].dirty;
        /* With no entry marked, every entry's last evaluation read what the
         * entries it read hold now: the closure is at its fixed point. */
        if (!marked) store->changed = false;
        /* Pending recursive backing is an expected provisional state, not a
         * worklist fixed point. Settle it first; if that publishes a new mask
         * or output it marks the closure dirty and the ordinary loop owns the
         * next pass. Only a closure with no newly published fact is eligible
         * for the full-pass worklist verifier. */
        if (!marked && store->active_had_recursion &&
            !function_param_flow_complete_pending_relations(store))
            function_param_flow_fail(store, site,
                "recursive backing relations are incomplete or stale");
        if (!marked && !store->failed)
            for (size_t i = store->active_start; i < store->count; i++)
                marked |= store->entries[i].dirty;
        if (!marked && store->active_had_recursion &&
            !function_param_flow_worklist_verified(store, site))
            function_param_flow_fail(store, site,
                "parameter flow worklist fixed point is incomplete or stale");
    } while (store->active_had_recursion && marked);

    function_param_flow_complete_return_relations(store);
    if (store->closure_frame_node_visits > store->max_closure_frame_node_visits)
        store->max_closure_frame_node_visits = store->closure_frame_node_visits;
    if (store->failed) {
        for (size_t i = store->active_start; i < store->count; i++)
            store->entries[i].mask = SLOT_PARAM_SUMMARY_ALL;
    }
    for (size_t i = store->active_start; i < store->count; i++)
        store->entries[i].state = FUNCTION_PARAM_FLOW_COMPLETE;
    store->solving = false;
    return !store->failed;
}

unsigned
function_param_flow_summary_demand(const SlotFunctionLookup *lookup,
                                   ASTNode *function_decl,
                                   size_t param_index)
{
    FunctionParamFlowSummaryStore *store;
    uint32_t function_id;
    size_t existing;
    size_t root_index;

    if (lookup == NULL || lookup->ctx == NULL || function_decl == NULL
        || function_decl->type != AST_FUNC_DECL
        || param_index >= ast_func_param_count(function_decl)) {
        return SLOT_PARAM_SUMMARY_ALL;
    }
    if (!semantic_param_publication_inputs_ready(lookup->ctx) ||
        !semantic_param_publication_routine_inputs_current(lookup->ctx, function_decl, true)) {
        semantic_error(lookup->ctx, function_decl, "Parameter flow demand requires sealed typed inputs");
        return SLOT_PARAM_SUMMARY_ALL;
    }
    store = function_param_flow_store_get(lookup);
    if (store == NULL)
        return SLOT_PARAM_SUMMARY_ALL;
    if (store->failed)
        return SLOT_PARAM_SUMMARY_ALL;
    if (store->program_root != lookup->program_root) {
        function_param_flow_fail(store, function_decl,
            "summary program owner changed during semantic analysis");
        return SLOT_PARAM_SUMMARY_ALL;
    }

    function_id = ast_node_stable_id(function_decl);
    existing = function_param_flow_find(store, function_id, param_index);
    if (store->validating_current)
        return existing != SIZE_MAX && store->entries[existing].function_decl == function_decl &&
            store->entries[existing].function_id == function_id && store->entries[existing].param_index == param_index &&
            store->entries[existing].state == FUNCTION_PARAM_FLOW_COMPLETE &&
            !store->entries[existing].analysis_unsupported && !store->entries[existing].returned_backing_unproved &&
            !store->entries[existing].returned_backing_pending &&
            function_param_flow_output_current(store, existing, false)
                ? store->entries[existing].mask : SLOT_PARAM_SUMMARY_ALL;
    if (existing != SIZE_MAX) {
        if (store->solving)
            return function_param_flow_demand_index(
                store, function_decl, param_index);
        if (store->entries[existing].state == FUNCTION_PARAM_FLOW_COMPLETE) {
            if (!function_param_flow_output_current(store, existing, false)) return SLOT_PARAM_SUMMARY_ALL;
            store->cache_hits++;
            return store->entries[existing].mask;
        }
    }

    if (store->solving)
        return function_param_flow_demand_index(store, function_decl,
                                                param_index);

    store->active_start = store->count;
    root_index = function_param_flow_add(store, function_decl, param_index);
    if (root_index == SIZE_MAX) {
        function_param_flow_fail(store, function_decl,
            function_id == 0
                ? "function stable identity is missing"
                : "summary hash allocation failed");
        return SLOT_PARAM_SUMMARY_ALL;
    }

    if (!store->publication_demand_active &&
        !function_param_flow_advance_demand_epoch(store, function_decl))
        return SLOT_PARAM_SUMMARY_ALL;
    if (!function_param_flow_solve_active(store, function_decl))
        return SLOT_PARAM_SUMMARY_ALL;
    return store->entries[root_index].mask;
}

unsigned
function_param_flow_summary_for_param(SemanticContext *ctx,
                                      ASTNode *function_decl,
                                      size_t param_index)
{
    SlotFunctionLookup lookup = {ctx, ctx != NULL ? ctx->program_root : NULL};

    return function_param_flow_summary_demand(&lookup, function_decl,
                                              param_index);
}

unsigned function_param_flow_summary_for_call(const SlotFunctionLookup *lookup,
    const ASTNode *call, size_t ordinal)
{
    if (lookup == NULL) return SLOT_PARAM_SUMMARY_ALL;
    ASTNode *decl = semantic_param_publication_callee(lookup->ctx, call, ordinal);
    size_t formal = 0;
    return decl == NULL || !semantic_param_publication_formal_for_actual(
        lookup->ctx, call, ordinal, &formal) ? SLOT_PARAM_SUMMARY_ALL :
        function_param_flow_summary_demand(lookup, decl, formal);
}

bool function_param_flow_output_dependency_for_call(const SlotFunctionLookup *lookup,
    const ASTNode *call, size_t source_ordinal, size_t output_ordinal, bool *dependent)
{
    if (lookup == NULL || dependent == NULL ||
        !semantic_param_publication_checked_argument(lookup->ctx, call, output_ordinal) ||
        !semantic_param_publication_value(lookup->ctx, ast_call_argument(call, source_ordinal)).ok ||
        !semantic_param_publication_value(lookup->ctx, ast_call_argument(call, output_ordinal)).ok) return false;
    ASTNode *decl = semantic_param_publication_callee(lookup->ctx, call, source_ordinal);
    size_t source_formal = 0, output_formal = 0;
    if (decl == NULL || !semantic_param_publication_formal_for_actual(lookup->ctx,
            call, source_ordinal, &source_formal) ||
        !semantic_param_publication_formal_for_actual(lookup->ctx,
            call, output_ordinal, &output_formal)) return false;
    size_t ordinals[2] = {source_ordinal, output_ordinal};
    for (size_t i = 0; i < 2; i++) {
        ASTNode *root = ast_call_argument(call, ordinals[i]);
        while (root != NULL && (root->type == AST_MEMBER_ACCESS || root->type == AST_ARRAY_ACCESS))
            root = root->type == AST_MEMBER_ACCESS ? ast_member_object(root) : ast_array_access_array(root);
        if (root == NULL || !semantic_param_publication_value(lookup->ctx, root).ok) return false;
    }
    (void)function_param_flow_summary_demand(lookup, decl, source_formal);
    FunctionParamFlowSummaryStore *store = lookup->ctx->function_param_flow_summaries;
    if (store == NULL || store->failed) return false;
    size_t index = function_param_flow_find(store, ast_node_stable_id(decl), source_formal);
    if (index == SIZE_MAX || store->entries[index].state == FUNCTION_PARAM_FLOW_COMPUTING ||
        !store->entries[index].output_dependencies_ready ||
        output_formal >= store->entries[index].output_count) return false;
    /* The recursive settlement owner validated every pending edge before it
     * starts rebuilding any frame.  A self-edge may read this provisional
     * output while its frame is building; outside that bounded phase the
     * ordinary currentness replay remains mandatory. */
    bool recursive_snapshot = store->settling_recursive_backing &&
        index >= store->active_start &&
        store->entries[index].state == FUNCTION_PARAM_FLOW_EVALUATED &&
        !store->entries[index].analysis_unsupported &&
        !store->entries[index].returned_backing_unproved &&
        !store->entries[index].returned_backing_pending &&
        store->entries[index].output_dependencies_ready;
    if (!recursive_snapshot &&
        !function_param_flow_output_current(store, index, false)) return false;
    *dependent = store->entries[index].output_dependencies[output_formal];
    return true;
}
