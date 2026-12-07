#include "function_param_flow_summary_shared.h"
#include "function_param_flow_closure_worklist.h"
#include "function_param_array_storage_walk.h"

unsigned
function_param_flow_evaluate_body(FunctionParamFlowSummaryStore *store,
                                  size_t index)
{
    ASTNode *function_decl;
    FuncParam *param;
    FunctionParamFlowProgramPointIndex *program_points;
    ASTNode *const *roots;
    size_t root_count;
    SlotSummaryOrigin origin = {0};
    SlotFunctionLookup lookup;
    unsigned candidate;
    unsigned previous;
    unsigned storage_unproved;
    bool payload_read;
    bool buffer_unkept = false;
    bool timing = getenv("PGY_DEBUG_SEMANTIC_TIMING") != NULL;
    clock_t timing_started = timing ? clock() : 0;
    clock_t timing_mark = timing_started;
    double timing_index = 0.0;
    double timing_slot = 0.0;
    double timing_premises = 0.0;
    double timing_backing = 0.0;
    double timing_reindex = 0.0;
    double timing_storage = 0.0;

    if (store == NULL || index >= store->count)
        return SLOT_PARAM_SUMMARY_ALL;
    if (store->failed)
        return SLOT_PARAM_SUMMARY_ALL;
    if (store->entries[index].state == FUNCTION_PARAM_FLOW_COMPUTING) {
        store->active_had_recursion = true;
        store->recursion_hits++;
        return store->entries[index].mask;
    }
    if (store->entries[index].state == FUNCTION_PARAM_FLOW_EVALUATED
        || store->entries[index].state == FUNCTION_PARAM_FLOW_COMPLETE) {
        if (store->entries[index].state == FUNCTION_PARAM_FLOW_COMPLETE &&
            !function_param_flow_output_current(store, index, false)) return SLOT_PARAM_SUMMARY_ALL;
        return store->entries[index].mask;
    }

    if (store->work_units >= store->work_budget) {
        function_param_flow_fail(store, store->entries[index].function_decl,
            "recursive summary work budget exceeded");
        store->entries[index].mask = SLOT_PARAM_SUMMARY_ALL;
        store->entries[index].state = FUNCTION_PARAM_FLOW_EVALUATED;
        return SLOT_PARAM_SUMMARY_ALL;
    }
    store->work_units++;

    function_decl = store->entries[index].function_decl;
    param = ast_func_param(function_decl, store->entries[index].param_index);
    if (param == NULL || param->name == NULL
        || ast_func_body(function_decl) == NULL) {
        function_param_flow_fail(store, function_decl,
            "function parameter or body identity is missing");
        store->entries[index].mask = SLOT_PARAM_SUMMARY_ALL;
        store->entries[index].state = FUNCTION_PARAM_FLOW_EVALUATED;
        return SLOT_PARAM_SUMMARY_ALL;
    }

    store->entries[index].state = FUNCTION_PARAM_FLOW_COMPUTING;
    origin.function_decl = function_decl;
    origin.param_index = store->entries[index].param_index;
    origin.param_name = param->name;
    lookup.ctx = store->ctx;
    lookup.program_root = store->program_root;
    if (!function_param_flow_program_point_index_build(
            store, function_decl, &program_points)
        || program_points == NULL
        || store->entries[index].param_index >= program_points->param_count) {
        function_param_flow_fail(store, function_decl,
            "parameter program-point index is unavailable or stale");
        store->entries[index].mask = SLOT_PARAM_SUMMARY_ALL;
        store->entries[index].state = FUNCTION_PARAM_FLOW_EVALUATED;
        return SLOT_PARAM_SUMMARY_ALL;
    }
    if (timing) {
        timing_index = (double)(clock() - timing_mark) /
            (double)CLOCKS_PER_SEC;
        timing_mark = clock();
    }
    roots = program_points->roots_by_param[store->entries[index].param_index];
    root_count = program_points->root_counts[store->entries[index].param_index];
    /* The program-point index is formal-specific. Zero roots means this exact
     * formal name does not occur anywhere in the current body, regardless of
     * stores or calls reached by sibling formals. Publish that absence through
     * the existing selector producer instead of asking routine-global backing
     * machinery to classify an input the routine never reads. */
    if (root_count == 0 &&
        function_param_flow_unused_formal_current(program_points,
            store->entries[index].param_index)) {
        size_t output_count = ast_func_param_count(function_decl);
        FunctionParamFlowSummaryEntry *entry = &store->entries[index];
        if (entry->output_dependencies == NULL) {
            entry->output_dependencies = calloc(
                output_count == 0 ? 1 : output_count,
                sizeof(*entry->output_dependencies));
            if (entry->output_dependencies == NULL) {
                function_param_flow_fail(store, function_decl,
                    "unused formal output relation allocation failed");
                entry->mask = SLOT_PARAM_SUMMARY_ALL;
                entry->state = FUNCTION_PARAM_FLOW_EVALUATED;
                return SLOT_PARAM_SUMMARY_ALL;
            }
            entry->output_count = output_count;
            store->changed = true;
        } else if (entry->output_count != output_count) {
            function_param_flow_fail(store, function_decl,
                "unused formal output relation identity changed");
            entry->mask = SLOT_PARAM_SUMMARY_ALL;
            entry->state = FUNCTION_PARAM_FLOW_EVALUATED;
            return SLOT_PARAM_SUMMARY_ALL;
        }
        for (size_t p = 0; p < output_count; p++) {
            if (entry->output_dependencies[p]) {
                function_param_flow_fail(store, function_decl,
                    "unused formal acquired an output dependency");
                entry->mask = SLOT_PARAM_SUMMARY_ALL;
                entry->state = FUNCTION_PARAM_FLOW_EVALUATED;
                return SLOT_PARAM_SUMMARY_ALL;
            }
        }
        if (!entry->output_dependencies_ready ||
            entry->output_producer != FUNCTION_PARAM_FLOW_OUTPUT_CLOSED_SELECTOR ||
            entry->returned_backing_unproved ||
            entry->returned_backing_pending || entry->mask != SLOT_PARAM_SUMMARY_NONE)
            store->changed = true;
        entry->output_dependencies_ready = true;
        entry->output_producer = FUNCTION_PARAM_FLOW_OUTPUT_CLOSED_SELECTOR;
        entry->returned_backing_unproved = false;
        entry->returned_backing_pending = false;
        entry->analysis_unsupported = false;
        entry->result_path_ready = false;
        entry->mask = SLOT_PARAM_SUMMARY_NONE;
        entry->state = FUNCTION_PARAM_FLOW_EVALUATED;
        return SLOT_PARAM_SUMMARY_NONE;
    }
    /* Demands below may grow the index table and move `program_points`. */
    bool private_stores = program_points->private_local_stores;
    bool graph_required = private_stores || program_points->no_store_call_count != 0;
    bool graph_closed = !program_points->mutable_output_required &&
        !program_points->contextual_output_required &&
        (!graph_required || function_param_flow_no_store_graph(store, function_decl));
    bool actual_store = !graph_closed;
    if (private_stores && graph_closed) {
        origin.private_stores_owner = function_decl;
        origin.private_stores_owner_id = ast_node_stable_id(function_decl);
    }
    candidate = slot_param_summary_in_program_points(
        roots, root_count, param->name, &lookup, &origin);
    if (timing) {
        timing_slot = (double)(clock() - timing_mark) /
            (double)CLOCKS_PER_SEC;
        timing_mark = clock();
    }
    storage_unproved = 0;
    bool scalar_return = (candidate & SLOT_PARAM_SUMMARY_RETURN_ESCAPE) != 0 &&
        semantic_param_publication_routine_return_dependency_is_scalar(store->ctx, function_decl);
    bool anchored = false;
    bool source_kind_ready = semantic_param_publication_parameter_is_anchored_handle(
        store->ctx, function_decl, origin.param_index, &anchored);
    bool return_backing_required;
    if (!function_param_flow_backing_required(store, function_decl, origin.param_index, &return_backing_required)) {
        function_param_flow_fail(store, function_decl, "typed return backing classification is missing or stale");
        return SLOT_PARAM_SUMMARY_ALL;
    }
    bool mutable_output = false;
    size_t output_count = ast_func_param_count(function_decl);
    for (size_t p = 0; p < output_count; p++) {
        FuncParam *output = ast_func_param(function_decl, p);
        if (output == NULL) mutable_output = true;
        else if (output->mode == PARAM_MODE_MUT_REF) mutable_output = true;
    }
    mutable_output |= actual_store;
    if ((scalar_return || mutable_output || (private_stores && graph_closed)) && !source_kind_ready) {
        function_param_flow_fail(store, function_decl, "typed parameter source kind is missing or stale");
        return SLOT_PARAM_SUMMARY_ALL;
    }
    bool prior_scalar_return = store->entries[index].output_producer ==
        FUNCTION_PARAM_FLOW_OUTPUT_CLOSED_SCALAR_RETURN;
    bool scalar_join = graph_closed && !mutable_output && !private_stores &&
        source_kind_ready && !anchored &&
        semantic_param_publication_routine_no_output_header_ready(store->ctx, function_decl) &&
        semantic_param_publication_routine_return_dependency_is_scalar(store->ctx, function_decl);
    if (prior_scalar_return && !scalar_join) {
        function_param_flow_fail(store, function_decl, "closed scalar return premise is missing or stale");
        return SLOT_PARAM_SUMMARY_ALL;
    }
    bool closed_scalar_return = (scalar_return || prior_scalar_return) && scalar_join;
    bool backing_projection_ready = false;
    unsigned backing_projection = SLOT_PARAM_SUMMARY_NONE;
    if (timing) {
        timing_premises = (double)(clock() - timing_mark) /
            (double)CLOCKS_PER_SEC;
        timing_mark = clock();
    }
    if (return_backing_required || (!anchored && ((scalar_return && !closed_scalar_return) || mutable_output ||
        (private_stores && graph_closed)))) {
        unsigned backing_effects = SLOT_PARAM_SUMMARY_NONE;
        bool pending = false;
        FunctionParamFlowResultPath backing_result_path = {0};
        bool *outputs = calloc(output_count, sizeof(*outputs));
        if (outputs == NULL) { function_param_flow_fail(store, function_decl, "output relation allocation failed"); return SLOT_PARAM_SUMMARY_ALL; }
        bool complete = function_param_flow_returned_backing_effects(store, function_decl,
            origin.param_index, &backing_effects, outputs, output_count, &pending,
            &backing_result_path, private_stores && graph_closed);
        bool unsupported = !complete && !pending && function_param_flow_backing_unsupported(store, function_decl, origin.param_index);
        store->entries[index].analysis_unsupported = unsupported;
        if (unsupported) { candidate |= SLOT_PARAM_SUMMARY_ALL; storage_unproved = FUNCTION_PARAM_ARRAY_ALL_UNPROVED; }
        buffer_unkept |= unsupported;
        /* A complete frame is the exact owner of outward storage effects.
         * Earlier passes may have published a conservative CALL while one of
         * its callees was unresolved; carrying that bit forever would leave
         * the public entry different from its owner. Access, mutation and
         * release remain monotone below. */
        const unsigned escape_projection =
            SLOT_PARAM_SUMMARY_RETURN_ESCAPE |
            SLOT_PARAM_SUMMARY_CALL_ESCAPE |
            SLOT_PARAM_SUMMARY_CHANNEL_ESCAPE;
        if (complete && !unsupported) {
            backing_projection_ready = true;
            backing_projection = backing_effects & escape_projection;
            candidate = (candidate & ~escape_projection) |
                backing_projection;
        } else {
            candidate |= backing_effects & escape_projection;
        }
        /* A pending frame is proved or failed when its recursive closure
         * converges; a conservative CALL here would outlive that proof. */
        if (!complete && !pending && private_stores && graph_closed)
            candidate |= SLOT_PARAM_SUMMARY_CALL_ESCAPE;
        if (!complete && mutable_output && !pending)
            candidate |= SLOT_PARAM_SUMMARY_CALL_ESCAPE;
        if (store->entries[index].output_dependencies_ready != complete ||
            store->entries[index].returned_backing_pending != pending) store->changed = true;
        store->entries[index].returned_backing_pending = pending;
        store->entries[index].returned_backing_unproved = !complete;
        if (store->entries[index].output_dependencies == NULL) {
            store->entries[index].output_dependencies = outputs;
            store->entries[index].output_count = output_count;
            outputs = NULL;
            if (complete) store->changed = true;
        } else if (outputs != NULL) {
            for (size_t p = 0; p < output_count; p++) if (outputs[p] &&
                !store->entries[index].output_dependencies[p]) {
                store->entries[index].output_dependencies[p] = true;
                store->changed = true;
            }
        }
        store->entries[index].output_dependencies_ready = complete;
        store->entries[index].output_producer = FUNCTION_PARAM_FLOW_OUTPUT_BACKING_FRAME;
        if (store->entries[index].result_path_ready != complete ||
            (complete && !function_param_flow_result_path_equal(
                &store->entries[index].result_path, &backing_result_path)))
            store->changed = true;
        store->entries[index].result_path_ready = complete;
        if (complete) store->entries[index].result_path = backing_result_path;
        free(outputs);
    } else if (source_kind_ready && !anchored &&
        semantic_param_publication_routine_no_output_header_ready(
            store->ctx, function_decl)) {
        /* Closed output storage and a scalar return are independent premises.
         * Only their conjunction can remove RETURN; other effects are kept. */
        if (closed_scalar_return) candidate &= ~SLOT_PARAM_SUMMARY_RETURN_ESCAPE;
        if (store->entries[index].output_dependencies == NULL) {
            store->entries[index].output_dependencies = calloc(output_count, sizeof(bool));
            if (store->entries[index].output_dependencies == NULL) { function_param_flow_fail(store, function_decl, "empty output relation allocation failed"); return SLOT_PARAM_SUMMARY_ALL; }
            store->entries[index].output_count = output_count;
        }
        if (closed_scalar_return && (!store->entries[index].output_dependencies_ready ||
            store->entries[index].returned_backing_pending)) store->changed = true;
        store->entries[index].output_dependencies_ready = store->entries[index].output_dependencies != NULL;
        store->entries[index].output_producer = closed_scalar_return
            ? FUNCTION_PARAM_FLOW_OUTPUT_CLOSED_SCALAR_RETURN : FUNCTION_PARAM_FLOW_OUTPUT_CLOSED_SELECTOR;
        if (closed_scalar_return) {
            store->entries[index].returned_backing_unproved = false;
            store->entries[index].returned_backing_pending = false;
        }
    } else {
        if (store->entries[index].output_dependencies_ready) store->changed = true;
        store->entries[index].output_dependencies_ready = false;
        store->entries[index].output_producer = FUNCTION_PARAM_FLOW_OUTPUT_UNPROVED;
        store->entries[index].result_path_ready = false;
    }
    if (timing) {
        timing_backing = (double)(clock() - timing_mark) /
            (double)CLOCKS_PER_SEC;
        timing_mark = clock();
    }

    /* The storage walk reads the summary the backing frame settled: an alias
     * returned inside a result is the formal's own return once that frame
     * proves it, a getter's loan rather than unproved storage. The frame's
     * demands may have rebuilt the index, so its roots are read again. */
    if (!function_param_flow_program_point_index_build(store, function_decl, &program_points)
        || program_points == NULL || store->entries[index].param_index >= program_points->param_count) {
        function_param_flow_fail(store, function_decl, "parameter program-point index is unavailable or stale");
        store->entries[index].mask = SLOT_PARAM_SUMMARY_ALL;
        store->entries[index].state = FUNCTION_PARAM_FLOW_EVALUATED;
        return SLOT_PARAM_SUMMARY_ALL;
    }
    if (timing) {
        timing_reindex = (double)(clock() - timing_mark) /
            (double)CLOCKS_PER_SEC;
        timing_mark = clock();
    }
    storage_unproved |= function_param_array_storage_unproved_in_program_points(
        program_points->dependency_roots, program_points->dependency_root_count,
        program_points->roots_by_param[store->entries[index].param_index],
        program_points->root_counts[store->entries[index].param_index], &origin, &lookup,
        candidate | store->entries[index].mask, &payload_read, &buffer_unkept);
    if (timing) {
        timing_storage = (double)(clock() - timing_mark) /
            (double)CLOCKS_PER_SEC;
        double timing_total = (double)(clock() - timing_started) /
            (double)CLOCKS_PER_SEC;
        if (timing_total >= 0.02)
            fprintf(stderr,
                "[semantic timing] flow_body routine=%s formal=%zu"
                " total=%.3f index=%.3f slot=%.3f premises=%.3f"
                " backing=%.3f reindex=%.3f storage=%.3f\n",
                ast_declaration_name(function_decl) != NULL
                    ? ast_declaration_name(function_decl) : "<unknown>",
                store->entries[index].param_index,
                timing_total, timing_index, timing_slot, timing_premises,
                timing_backing, timing_reindex, timing_storage);
    }
    /* Recursive demands may grow the entries array, so reacquire by index. */
    previous = store->entries[index].mask;
    if (backing_projection_ready) {
        const unsigned escape_projection =
            SLOT_PARAM_SUMMARY_RETURN_ESCAPE |
            SLOT_PARAM_SUMMARY_CALL_ESCAPE |
            SLOT_PARAM_SUMMARY_CHANNEL_ESCAPE;
        candidate = (candidate | (previous & ~escape_projection)) |
            backing_projection;
    } else {
        candidate |= previous;
    }
    /* INOUT descriptor calls conservatively carry CALL even without an element
     * read. Direct descriptor uses are proved by the two-bit transfer itself. */
    if (getenv("PGY_DEBUG_ARRAY_PRESERVATION") != NULL
        && ((storage_unproved & FUNCTION_PARAM_ARRAY_ELEMENTS_UNPROVED) != 0
            || (payload_read && (candidate &
                (SLOT_PARAM_SUMMARY_RETURN_ESCAPE
                 | SLOT_PARAM_SUMMARY_CALL_ESCAPE
                 | SLOT_PARAM_SUMMARY_CHANNEL_ESCAPE
                 | SLOT_PARAM_SUMMARY_RELEASE)) != 0))) {
        const char *name = ast_declaration_name(function_decl);
        fprintf(stderr,
            "pgy: array-element-summary-unproved owner=%s formal=%zu"
            " walk_elements=%d payload_read=%d mask=%u\n",
            name != NULL ? name : "<unknown>",
            store->entries[index].param_index,
            (storage_unproved & FUNCTION_PARAM_ARRAY_ELEMENTS_UNPROVED) != 0,
            payload_read, candidate);
    }
    if (payload_read && (candidate & (SLOT_PARAM_SUMMARY_RETURN_ESCAPE | SLOT_PARAM_SUMMARY_CALL_ESCAPE
        | SLOT_PARAM_SUMMARY_CHANNEL_ESCAPE | SLOT_PARAM_SUMMARY_RELEASE)))
        storage_unproved |= FUNCTION_PARAM_ARRAY_ELEMENTS_UNPROVED;
    if (candidate != previous) {
        store->entries[index].mask = candidate;
        store->changed = true;
    }
    if ((storage_unproved & FUNCTION_PARAM_ARRAY_DESCRIPTOR_UNPROVED) && !store->entries[index].array_storage_unproved) {
        store->entries[index].array_storage_unproved = true;
        store->changed = true;
    }
    if (buffer_unkept && !store->entries[index].array_buffer_unkept) {
        store->entries[index].array_buffer_unkept = true;
        store->changed = true;
    }
    if ((storage_unproved & FUNCTION_PARAM_ARRAY_ELEMENTS_UNPROVED) && !store->entries[index].array_elements_unproved) {
        store->entries[index].array_elements_unproved = true;
        store->changed = true;
    }
    store->entries[index].state = FUNCTION_PARAM_FLOW_EVALUATED;
    store->body_evaluations++;
    return store->entries[index].mask;
}
