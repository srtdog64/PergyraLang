#include "function_param_flow_summary_shared.h"
#include "function_param_flow_closure_worklist.h"


static bool function_param_flow_output_replay(FunctionParamFlowSummaryStore *store,
    size_t entry_index, bool pending_proof);



void
function_param_flow_fail(FunctionParamFlowSummaryStore *store,
                         ASTNode *site,
                         const char *reason)
{
    if (store == NULL || store->failed)
        return;
    store->failed = true;
    if (getenv("PGY_DEBUG_FUNCTION_PARAM_FLOW") != NULL) {
        const char *function_name = ast_declaration_name(site);
        const char *root_name = store->active_start < store->count
            ? ast_declaration_name(
                store->entries[store->active_start].function_decl)
            : NULL;
        fprintf(stderr,
            "pgy: function-param-flow-fail function=%s line=%u column=%u"
            " root=%s reason=%s prior_error=%d solving=%d work_units=%zu"
            " work_budget=%zu active_start=%zu entries=%zu\n",
            function_name != NULL ? function_name : "<unknown>",
            site != NULL ? site->line : 0,
            site != NULL ? site->column : 0,
            root_name != NULL ? root_name : "<none>",
            reason != NULL ? reason : "unknown owner failure",
            store->ctx->has_error, store->solving, store->work_units,
            store->work_budget, store->active_start, store->count);
    }
    if (store->ctx->has_error) return;
    semantic_error(store->ctx, site,
        "Function parameter flow summary failed closed: %s",
        reason != NULL ? reason : "unknown owner failure");
}

bool
function_param_flow_advance_demand_epoch(FunctionParamFlowSummaryStore *store,
                                         ASTNode *site)
{
    if (store->demand_epoch == SIZE_MAX) {
        function_param_flow_fail(store, site,
            "summary demand identity overflow");
        return false;
    }
    store->demand_epoch++;
    store->admitted_no_store_count = 0;
    return true;
}

bool
function_param_flow_publication_demand_begin(SemanticContext *ctx,
                                             ASTNode *site)
{
    SlotFunctionLookup lookup = {ctx, ctx != NULL ? ctx->program_root : NULL};
    FunctionParamFlowSummaryStore *store = function_param_flow_store_get(&lookup);
    if (store == NULL || site == NULL || store->failed)
        return false;
    if (store->solving || store->publication_demand_active) {
        function_param_flow_fail(store, site,
            "publication summary demand is already active");
        return false;
    }
    if (!function_param_flow_advance_demand_epoch(store, site))
        return false;
    store->publication_demand_active = true;
    return true;
}

bool
function_param_flow_publication_demand_end(SemanticContext *ctx)
{
    FunctionParamFlowSummaryStore *store = ctx != NULL
        ? ctx->function_param_flow_summaries : NULL;
    if (store == NULL || !store->publication_demand_active)
        return false;
    store->publication_demand_active = false;
    /* Reuse is scoped to preparation. A later consumer must replay against
     * current inputs rather than inheriting the batch's successful epoch. */
    if (!function_param_flow_advance_demand_epoch(store, store->program_root))
        return false;
    return !store->failed;
}

/* A completed summary's output rests on sealed typed inputs and on frames
 * that later evaluations in the same demand do not change, so one successful
 * replay serves that demand. A new demand replays again. With
 * PGY_VERIFY_FLOW_CURRENCY_MEMO set, every reuse also replays and a
 * divergence fails the store closed. */
bool function_param_flow_output_current(FunctionParamFlowSummaryStore *store, size_t entry_index, bool pending_proof)
{
    int verify_currency = -1;
    if (entry_index >= store->count) return false;
    if (verify_currency < 0)
        verify_currency = getenv("PGY_VERIFY_FLOW_CURRENCY_MEMO") != NULL;
    bool memo = !pending_proof && store->demand_epoch != 0 &&
        store->entries[entry_index].state == FUNCTION_PARAM_FLOW_COMPLETE;
    bool reused = memo && store->entries[entry_index].output_current_epoch == store->demand_epoch;
    if (reused && !verify_currency) return true;
    bool current = function_param_flow_output_replay(store, entry_index, pending_proof);
    if (reused && !current) {
        function_param_flow_fail(store, store->entries[entry_index].function_decl,
            "completed output currency memo diverged from its replay");
        return false;
    }
    /* The replay may grow the entries array; reacquire by index. */
    if (memo) store->entries[entry_index].output_current_epoch = current ? store->demand_epoch : 0;
    return current;
}

static bool function_param_flow_output_replay(FunctionParamFlowSummaryStore *store,
    size_t entry_index, bool pending_proof)
{
    if (entry_index >= store->count) return false;
    if (store->entries[entry_index].analysis_unsupported) return function_param_flow_unproved_current(store, entry_index);
    ASTNode *decl = store->entries[entry_index].function_decl;
    size_t ordinal = store->entries[entry_index].param_index;
    FunctionParamFlowOutputProducer producer = store->entries[entry_index].output_producer;
    FunctionParamFlowProgramPointIndex *points;
    if (!function_param_flow_program_point_index_read_sealed(
            store, decl, &points) &&
        !function_param_flow_program_point_index_build(store, decl, &points))
        return false;
    bool unused_formal = function_param_flow_unused_formal_current(points,
        ordinal);
    bool return_backing_required;
    if (!function_param_flow_backing_required(store, decl, ordinal, &return_backing_required)) return false;
    bool waiting = pending_proof && store->entries[entry_index].returned_backing_pending;
    if (return_backing_required && !unused_formal &&
        (producer != FUNCTION_PARAM_FLOW_OUTPUT_BACKING_FRAME ||
        (!waiting && !store->entries[entry_index].output_dependencies_ready) ||
        store->entries[entry_index].output_dependencies == NULL ||
        store->entries[entry_index].output_count != ast_func_param_count(decl) ||
        (!waiting && (store->entries[entry_index].returned_backing_unproved ||
        store->entries[entry_index].returned_backing_pending)))) return false;
    if (producer == FUNCTION_PARAM_FLOW_OUTPUT_CLOSED_SCALAR_RETURN) {
        const FunctionParamFlowSummaryEntry *entry = &store->entries[entry_index];
        if (!entry->output_dependencies_ready || entry->output_dependencies == NULL ||
            entry->output_count != ast_func_param_count(decl) ||
            entry->returned_backing_unproved || entry->returned_backing_pending ||
            !semantic_param_publication_routine_return_dependency_is_scalar(store->ctx, decl)) return false;
        for (size_t p = 0; p < entry->output_count; p++)
            if (entry->output_dependencies[p]) return false;
    }
    /* Anchored handles have no descriptor-output receipt, but their cached
     * access/escape summary still depends on the current executed children. */
    if (!waiting && !store->entries[entry_index].output_dependencies_ready)
        return function_param_flow_backing_rows_current(store, decl);
    if (producer == FUNCTION_PARAM_FLOW_OUTPUT_BACKING_FRAME) {
        if (points->backing_frames == NULL || ordinal >= points->backing_frame_count) return false;
        FunctionParamFlowBackingFact *frame = points->backing_frames[ordinal];
        bool effect_facets_current = frame != NULL &&
            function_param_flow_backing_effect_facets_current(frame);
        bool result_path_current = frame != NULL && (waiting ||
            (frame->result_path_ready &&
             store->entries[entry_index].result_path_ready &&
             function_param_flow_result_path_equal(&frame->result_path,
                 &store->entries[entry_index].result_path)));
        bool frame_current = frame != NULL && frame->input_ordinal == ordinal &&
            frame->input_id != 0 &&
            frame->input_id == ast_func_param_stable_id(
                ast_func_param(decl, ordinal)) &&
            frame->origin_count == 1 && frame->origin_words == 1 &&
            effect_facets_current &&
            frame->destination_count == ast_func_param_count(decl) &&
            frame->destination_count <= SIZE_MAX - 63 &&
            frame->destination_words ==
                (frame->destination_count + 63) / 64 &&
            frame->epoch != 0 && !frame->building && frame->complete &&
            (!frame->pending || waiting) && result_path_current;
        if (!frame_current) {
            if (getenv("PGY_DEBUG_FUNCTION_PARAM_FLOW") != NULL) {
                const char *name = ast_declaration_name(decl);
                fprintf(stderr,
                    "pgy: function-param-flow-output-frame-stale function=%s"
                    " ordinal=%zu frame=%d input_ordinal=%zu input_id=%u"
                    " formal_id=%u origins=%zu/%zu destinations=%zu/%zu"
                    " facets=%d epoch=%zu building=%d complete=%d pending=%d"
                    " waiting=%d frame_path=%d entry_path=%d path_equal=%d\n",
                    name != NULL ? name : "<unknown>", ordinal,
                    frame != NULL,
                    frame != NULL ? frame->input_ordinal : SIZE_MAX,
                    frame != NULL ? frame->input_id : 0,
                    ast_func_param_stable_id(ast_func_param(decl, ordinal)),
                    frame != NULL ? frame->origin_count : 0,
                    frame != NULL ? frame->origin_words : 0,
                    frame != NULL ? frame->destination_count : 0,
                    frame != NULL ? frame->destination_words : 0,
                    effect_facets_current,
                    frame != NULL ? frame->epoch : 0,
                    frame != NULL && frame->building,
                    frame != NULL && frame->complete,
                    frame != NULL && frame->pending, waiting,
                    frame != NULL && frame->result_path_ready,
                    store->entries[entry_index].result_path_ready,
                    result_path_current);
            }
            return false;
        }
        if (frame->private_stores_closed &&
            !function_param_flow_no_store_graph(store, decl)) {
            if (getenv("PGY_DEBUG_FUNCTION_PARAM_FLOW") != NULL) {
                const char *name = ast_declaration_name(decl);
                fprintf(stderr,
                    "pgy: function-param-flow-output-private-store-stale"
                    " function=%s ordinal=%zu\n",
                    name != NULL ? name : "<unknown>", ordinal);
            }
            return false;
        }
    } else if (producer == FUNCTION_PARAM_FLOW_OUTPUT_CLOSED_SELECTOR ||
        producer == FUNCTION_PARAM_FLOW_OUTPUT_CLOSED_SCALAR_RETURN) {
        const FunctionParamFlowSummaryEntry *entry =
            &store->entries[entry_index];
        if (producer == FUNCTION_PARAM_FLOW_OUTPUT_CLOSED_SELECTOR &&
            unused_formal) {
            if (entry->output_dependencies == NULL ||
                entry->output_count != ast_func_param_count(decl) ||
                entry->returned_backing_unproved ||
                entry->returned_backing_pending)
                return false;
            for (size_t p = 0; p < entry->output_count; p++)
                if (entry->output_dependencies[p]) return false;
            return true;
        }
        bool anchored = false;
        if (!semantic_param_publication_parameter_is_anchored_handle(store->ctx, decl, ordinal, &anchored) ||
            anchored || points->mutable_output_required || points->private_local_stores ||
            points->contextual_output_required ||
            !semantic_param_publication_routine_no_output_header_ready(
                store->ctx, decl)) return false;
        for (size_t p = 0; p < ast_func_param_count(decl); p++) {
            FuncParam *param = ast_func_param(decl, p);
            if (param == NULL || param->mode == PARAM_MODE_MUT_REF) return false;
        }
        if (!function_param_flow_no_store_graph(store, decl)) return false;
    } else return false;
    bool backing_rows_current = producer ==
            FUNCTION_PARAM_FLOW_OUTPUT_BACKING_FRAME
        ? function_param_flow_backing_frame_current(store, decl, ordinal)
        : function_param_flow_backing_rows_current(store, decl);
    if (!backing_rows_current &&
        getenv("PGY_DEBUG_FUNCTION_PARAM_FLOW") != NULL) {
        const char *name = ast_declaration_name(decl);
        fprintf(stderr,
            "pgy: function-param-flow-output-rows-stale"
            " function=%s ordinal=%zu\n",
            name != NULL ? name : "<unknown>", ordinal);
    }
    return backing_rows_current;
}

unsigned
function_param_flow_demand_index(FunctionParamFlowSummaryStore *store,
                                 ASTNode *function_decl,
                                 size_t param_index)
{
    size_t index = function_param_flow_add(store, function_decl, param_index);
    FunctionParamFlowSummaryState state;

    if (index == SIZE_MAX) {
        function_param_flow_fail(store, function_decl,
            ast_node_stable_id(function_decl) == 0
                ? "function stable identity is missing"
                : "summary hash allocation failed");
        return SLOT_PARAM_SUMMARY_ALL;
    }

    state = store->entries[index].state;
    if (state == FUNCTION_PARAM_FLOW_COMPLETE) {
        if (!function_param_flow_output_current(store, index, false)) return SLOT_PARAM_SUMMARY_ALL;
        store->cache_hits++;
        return store->entries[index].mask;
    }
    unsigned mask;
    if (state == FUNCTION_PARAM_FLOW_COMPUTING) {
        store->active_had_recursion = true;
        store->recursion_hits++;
        mask = store->entries[index].mask;
    } else if (state == FUNCTION_PARAM_FLOW_EVALUATED)
        mask = store->entries[index].mask;
    else mask = function_param_flow_evaluate(store, index);
    return function_param_flow_closure_read(store, index) ? mask : SLOT_PARAM_SUMMARY_ALL;
}
