#include "semantic_shared.h"

SemanticResult *
semantic_analyze_landed(ASTNode *ast, bool emit_advisories,
    const uint32_t *landings, const PgyStringStoreLandingKind *landing_kinds,
    size_t landing_count, const uint32_t *copies, size_t copy_count)
{
    bool timing = getenv("PGY_DEBUG_SEMANTIC_TIMING") != NULL;
    double t_mark = 0.0;
    double t_preload = 0.0;
    double t_type_check = 0.0;
    double t_type_check_program = 0.0;
    double t_string_store_landing = 0.0;
    double t_legacy_slot = 0.0;

    SemanticResult *result = calloc(1, sizeof(SemanticResult));
    if (result == NULL)
        return NULL;

    /* Fresh termination-contract budget per analysis (docs/189 C8); keeps
     * LSP per-request analyses independent of each other. */
    semantic_termination_contract_reset();

    /* Open the Type registry before anything can allocate a Type. It is
     * handed to the result below, and freed by semantic_result_destroy --
     * i.e. after every IR and the backend have stopped reading types. */
    result->owned_types = type_registry_begin();
    if (result->owned_types == NULL) {
        free(result);
        return NULL;
    }

    SemanticContext *ctx = semantic_context_create();
    if (ctx == NULL) {
        type_registry_destroy(result->owned_types);
        free(result);
        return NULL;
    }
    ctx->emit_advisories = emit_advisories;
    ctx->string_store_landing_plan = landings;
    ctx->string_store_landing_plan_kinds = landing_kinds;
    ctx->string_store_landing_plan_count = landing_count;

    if (timing)
        t_mark = semantic_timing_now();
    semantic_preload_stdlib_uses(ast, ctx);
    /* Imports bring independent identity namespaces. Finalize the composed
     * graph before any semantic index or publication generation is admitted. */
    if (!ast_assign_stable_ids(ast))
        semantic_error(ctx, ast, "Syntax node identity space exhausted after import composition");
    /* The selected copies wrap nodes by the identities just assigned, which
     * an earlier analysis of the same sources assigned as well. */
    else if (!ast_wrap_nodes_in_builtin_call(ast, copies, copy_count, "Clone"))
        semantic_error(ctx, ast, "A selected loan copy could not be wrapped in Clone");
    if (timing) {
        t_preload = semantic_timing_now() - t_mark;
        t_mark = semantic_timing_now();
    }

    /* Pass 1 + 2: Symbol collection and type checking */
    type_check_program(ast, ctx);
    if (timing) {
        double t_phase = semantic_timing_now();
        t_type_check_program = t_phase - t_mark;
        t_mark = t_phase;
    }
    /* A refused formal String store leaves an exact call/routine/formal
     * identity.  Type checking has now left the flow owner's replay barrier,
     * so its current per-routine index can select sibling stores before the
     * driver consumes this failed round's landing plan. */
    if (semantic_param_publication_inputs_ready(ctx)
        && !semantic_formal_string_store_landing_finalize(ctx))
        semantic_error(ctx, ast,
            "Formal String store landing finalization failed closed");
    if (timing) {
        double t_phase = semantic_timing_now();
        t_string_store_landing = t_phase - t_mark;
        t_type_check = t_type_check_program + t_string_store_landing;
        t_mark = t_phase;
        fprintf(stderr,
            "[semantic timing] type_check_program_total=%.3f"
            " string_store_landing_finalize=%.3f\n",
            t_type_check_program, t_string_store_landing);
    }

    if (!semantic_param_publication_ready(ctx)) {
        if (!ctx->has_error)
            semantic_error(ctx, ast, "Final parameter facts are not published");
    } else {
        semantic_run_legacy_slot_resource_analysis(ast, ctx);
        /* A failed flow store already reported the responsible declaration.
         * Keep that refusal instead of attributing it to allocation at 0:0. */
        if (!function_param_flow_summary_snapshot(ctx) && !ctx->has_error) {
            semantic_error(ctx, ast,
                "Function parameter flow summary snapshot allocation failed");
        }
    }
    if (ctx->loop_flow_summary_capture_failed) {
        semantic_error(ctx, ast,
            "Loop flow summary snapshot allocation failed");
    }
    PgyRegionEscapeFact *region_escape_facts = NULL;
    size_t region_escape_fact_count = 0;
    if (!ctx->has_error
        && !semantic_region_escape_collect(
            ast,
            semantic_region_retention_summary_for_user_call,
            ctx,
            &region_escape_facts,
            &region_escape_fact_count)) {
        semantic_error(ctx, ast,
            "Semantic region escape fact collection failed closed");
    }
    if (!ctx->has_error && !semantic_string_lifetime_collect(ctx, region_escape_facts,
            region_escape_fact_count, &result->string_lifetime))
        semantic_error(ctx, ast, "Cannot publish String lifetime facts");
    if (timing) {
        t_legacy_slot = semantic_timing_now() - t_mark;
        fprintf(stderr,
                "[semantic timing] stdlib_preload=%.3f type_check=%.3f"
                " legacy_slot_lifecycle=%.3f\n",
                t_preload, t_type_check, t_legacy_slot);
    }

    if (!semantic_snapshot_lifecycle_state_spaces(result)) {
        semantic_error(ctx, ast,
            "Lifecycle state-space fact snapshot allocation failed");
    }

    /* The array-storage finalizer has now sealed declared call results.  Turn
     * only those exact current results into durable collection births before
     * HIR drops the AST-borrowed return premise. */
    if (!ctx->has_error
        && !semantic_collection_ownership_finalize_call_result_births(ctx))
        semantic_error(ctx, ast,
            "Collection call-result birth finalization failed closed");
    /* Decision 2026-11-15: select the hand-offs while the generation can
     * still be queried, mark them only after the take has replayed the live
     * admissions that precede them. */
    PgyCollectionHandoff *handoffs = NULL;
    size_t handoff_count = 0;
    if (!ctx->has_error
        && !semantic_collection_ownership_select_handoffs(ctx, &handoffs,
            &handoff_count, &result->call_handoff_ledger)
        && !ctx->has_error)
        semantic_error(ctx, ast, "Collection hand-off selection failed closed");

    /* Last semantic consumer: claims ownership moves without another AST walk. */
    if (!ctx->has_error && !semantic_collection_effect_snapshot_take(ctx,
            &result->collection_effect_snapshot))
        semantic_error(ctx, ast, "Collection effect snapshot transfer failed closed");
    if (!ctx->has_error
        && !semantic_collection_ownership_apply_handoffs(ctx, handoffs,
            handoff_count))
        semantic_error(ctx, ast, "Collection hand-off application failed closed");
    free(handoffs);

    if (!ctx->has_error && !ctx->loan_copy_landing_has_deferred_error) {
        if (!pgy_nominal_layer_seal(&ctx->nominal_layer_snapshot, ast))
            semantic_error(ctx, ast, "Cannot seal nominal layer capacity facts");
        else {
            result->nominal_layer_snapshot = ctx->nominal_layer_snapshot;
            ctx->nominal_layer_snapshot = NULL;
        }
    }

    if (!ctx->has_error && !ctx->loan_copy_landing_has_deferred_error &&
        !semantic_callable_occurrence_snapshot_take(ctx, result->owned_types,
                                                    &result->callable_occurrences))
        semantic_error(ctx, ast, "Callable occurrence snapshot failed closed");

    if (!ctx->has_error && !ctx->loan_copy_landing_has_deferred_error &&
        !(result->intent_using_snapshot = pgy_using_seal(ast, ctx)))
        semantic_error(ctx, ast, "Cannot seal intent using identity");

    /* Transfer diagnostics to result */
    result->success          = !ctx->has_error &&
        !ctx->loan_copy_landing_has_deferred_error;
    if (result->success) {
        result->intent_using_facts = ctx->intent_using_facts;
        result->intent_using_count = ctx->intent_using_count;
        ctx->intent_using_facts = NULL;
        ctx->intent_using_count = ctx->intent_using_capacity = 0;
    }
    result->string_store_landings = ctx->string_store_landing_selected;
    result->string_store_landing_kinds =
        ctx->string_store_landing_selected_kinds;
    result->string_store_landing_count = ctx->string_store_landing_selected_count;
    ctx->string_store_landing_selected = NULL;
    ctx->string_store_landing_selected_kinds = NULL;
    result->loan_copy_landings = ctx->loan_copy_landing_selected;
    result->loan_copy_landing_count = ctx->loan_copy_landing_selected_count;
    ctx->loan_copy_landing_selected = NULL;
    result->try_rows = ctx->try_rows;
    result->try_row_count = ctx->try_row_count;
    ctx->try_rows = NULL;
    result->annotated_ast    = ast;
    result->diagnostic_count = ctx->diagnostic_count;
    result->diagnostics      = ctx->diagnostics;
    result->type_resolution_metadata_entries =
        ctx->type_resolution_metadata.count;
    result->type_resolution_metadata_hits =
        ctx->type_resolution_metadata_hits;
    result->type_resolution_metadata_dead_ends =
        ctx->type_resolution_metadata_dead_ends;
    result->type_resolution_dag_generic_contract_evidence_count =
        ctx->type_resolution_dag_generic_contract_evidence_count;
    result->type_resolution_dag_ability_consumer_evidence_count =
        ctx->type_resolution_dag_ability_consumer_evidence_count;
    result->boundary_witness_summary = ctx->boundary_witness_summary;
    result->parallel_capture_boundaries =
        ctx->parallel_capture_boundaries;
    result->parallel_capture_boundary_count =
        ctx->parallel_capture_boundary_count;
    result->parallel_capture_boundary_capacity =
        ctx->parallel_capture_boundary_capacity;
    result->resource_flow_facts = ctx->resource_flow_facts;
    result->resource_flow_fact_count = ctx->resource_flow_fact_count;
    result->function_param_flow_facts = ctx->function_param_flow_facts;
    result->function_param_flow_fact_count =
        ctx->function_param_flow_fact_count;
    result->iteration_type_facts = ctx->iteration_type_facts;
    result->iteration_type_fact_count = ctx->iteration_type_fact_count;
    result->destructure_type_facts = ctx->destructure_type_facts;
    result->destructure_type_fact_count = ctx->destructure_type_fact_count;
    result->match_binding_type_facts = ctx->match_binding_type_facts;
    result->match_binding_type_fact_count =
        ctx->match_binding_type_fact_count;
    result->collection_ownership_facts =
        ctx->collection_ownership_facts;
    result->collection_ownership_fact_count =
        ctx->collection_ownership_fact_count;
    result->domain_participant_role_facts =
        ctx->domain_participant_role_facts;
    result->domain_participant_role_fact_count =
        ctx->domain_participant_role_fact_count;
    result->domain_participant_role_fact_capacity =
        ctx->domain_participant_role_fact_capacity;
    result->domain_projection_member_assignment_facts =
        ctx->domain_projection_member_assignment_facts;
    result->domain_projection_member_assignment_fact_count =
        ctx->domain_projection_member_assignment_fact_count;
    result->domain_projection_member_assignment_fact_capacity =
        ctx->domain_projection_member_assignment_fact_capacity;
    result->region_escape_facts = region_escape_facts;
    result->region_escape_fact_count = region_escape_fact_count;
    result->loop_flow_summary_facts = ctx->loop_flow_summary_facts;
    result->loop_flow_summary_fact_count =
        ctx->loop_flow_summary_fact_count;
    result->loop_flow_state_facts = ctx->loop_flow_state_facts;
    result->loop_flow_state_fact_count = ctx->loop_flow_state_fact_count;
    result->program_capabilities = ctx->program_capabilities;
    for (size_t i = 0; i < ctx->diagnostic_count; i++) {
        DiagnosticLevel lvl = ctx->diagnostics[i]->level;
        if (lvl == DIAG_ERROR)
            result->error_count++;
        else if (lvl == DIAG_WARNING)
            result->warning_count++;
        else
            result->advisory_count++;
    }

    /*
     * Transfer ownership of diagnostics array to result.
     * Set ctx pointer to NULL so context_destroy doesn't double-free.
     */
    ctx->diagnostics      = NULL;
    ctx->diagnostic_count = 0;
    ctx->diagnostic_capacity = 0;
    ctx->parallel_capture_boundaries = NULL;
    ctx->parallel_capture_boundary_count = 0;
    ctx->parallel_capture_boundary_capacity = 0;
    ctx->resource_flow_facts = NULL;
    ctx->resource_flow_fact_count = 0;
    ctx->resource_flow_fact_capacity = 0;
    ctx->function_param_flow_facts = NULL;
    ctx->function_param_flow_fact_count = 0;
    ctx->function_param_flow_fact_capacity = 0;
    ctx->iteration_type_facts = NULL;
    ctx->iteration_type_fact_count = 0;
    ctx->iteration_type_fact_capacity = 0;
    ctx->destructure_type_facts = NULL;
    ctx->destructure_type_fact_count = 0;
    ctx->destructure_type_fact_capacity = 0;
    ctx->match_binding_type_facts = NULL;
    ctx->match_binding_type_fact_count = 0;
    ctx->match_binding_type_fact_capacity = 0;
    ctx->collection_ownership_facts = NULL;
    ctx->collection_ownership_fact_count = 0;
    ctx->collection_ownership_fact_capacity = 0;
    ctx->domain_participant_role_facts = NULL;
    ctx->domain_participant_role_fact_count = 0;
    ctx->domain_participant_role_fact_capacity = 0;
    ctx->domain_projection_member_assignment_facts = NULL;
    ctx->domain_projection_member_assignment_fact_count = 0;
    ctx->domain_projection_member_assignment_fact_capacity = 0;
    ctx->loop_flow_summary_facts = NULL;
    ctx->loop_flow_summary_fact_count = 0;
    ctx->loop_flow_summary_fact_capacity = 0;
    ctx->loop_flow_state_facts = NULL;
    ctx->loop_flow_state_fact_count = 0;
    ctx->loop_flow_state_fact_capacity = 0;

    semantic_context_destroy(ctx);
    /* Close the registry: types created from here on (there should be none)
     * would have no owner. The result keeps the list itself. */
    type_registry_end(result->owned_types);
    return result;
}

void
semantic_result_destroy(SemanticResult *result)
{
    if (result == NULL)
        return;

    for (size_t i = 0; i < result->diagnostic_count; i++) {
        free(result->diagnostics[i]->message);
        diag_payload_snapshot_destroy(result->diagnostics[i]->payload);
        free(result->diagnostics[i]);
    }
    free(result->diagnostics);
    pgy_nominal_layer_destroy(result->nominal_layer_snapshot);
    free(result->string_store_landings);
    free(result->string_store_landing_kinds);
    free(result->loan_copy_landings);
    free(result->try_rows);
    free(result->lifecycle_state_spaces);
    pgy_call_handoff_ledger_clear(&result->call_handoff_ledger);
    semantic_parallel_capture_facts_clear(
        result->parallel_capture_boundaries,
        result->parallel_capture_boundary_capacity);
    pgy_using_drop(result->intent_using_snapshot);
    free(result->intent_using_facts);
    pgy_resource_flow_facts_destroy(
        result->resource_flow_facts,
        result->resource_flow_fact_count);
    pgy_function_param_flow_facts_destroy(
        result->function_param_flow_facts);
    pgy_iteration_type_facts_destroy(
        result->iteration_type_facts,
        result->iteration_type_fact_count);
    pgy_destructure_type_facts_destroy(
        result->destructure_type_facts,
        result->destructure_type_fact_count);
    pgy_match_binding_type_facts_destroy(
        result->match_binding_type_facts,
        result->match_binding_type_fact_count);
    pgy_collection_ownership_facts_destroy(
        result->collection_ownership_facts,
        result->collection_ownership_fact_count);
    semantic_collection_effect_snapshot_destroy(result->collection_effect_snapshot);
    pgy_domain_participant_role_facts_destroy(
        result->domain_participant_role_facts,
        result->domain_participant_role_fact_count);
    pgy_domain_projection_member_assignment_facts_destroy(
        result->domain_projection_member_assignment_facts,
        result->domain_projection_member_assignment_fact_count);
    free(result->loop_flow_summary_facts);
    free(result->loop_flow_state_facts);
    free(result->string_lifetime.sites);
    semantic_region_escape_facts_free(result->region_escape_facts);
    /* Last: the IRs and the backend borrow Type* from here, and the driver
     * destroys them before this result. */
    semantic_callable_occurrence_snapshot_destroy(result->callable_occurrences);
    type_registry_destroy(result->owned_types);
    free(result);
}

size_t
semantic_result_type_resolution_metadata_entries(
        const SemanticResult *result)
{
    return result != NULL ? result->type_resolution_metadata_entries : 0;
}

size_t
semantic_result_type_resolution_metadata_hits(
        const SemanticResult *result)
{
    return result != NULL ? result->type_resolution_metadata_hits : 0;
}

size_t
semantic_result_type_resolution_metadata_dead_ends(
        const SemanticResult *result)
{
    return result != NULL ? result->type_resolution_metadata_dead_ends : 0;
}

size_t
semantic_result_dag_generic_contract_evidence_count(
        const SemanticResult *result)
{
    return result != NULL
        ? result->type_resolution_dag_generic_contract_evidence_count
        : 0;
}

size_t
semantic_result_dag_ability_consumer_evidence_count(
        const SemanticResult *result)
{
    return result != NULL
        ? result->type_resolution_dag_ability_consumer_evidence_count
        : 0;
}

size_t
semantic_result_lifecycle_state_space_count(const SemanticResult *result)
{
    return result != NULL ? result->lifecycle_state_space_count : 0;
}

const LcSpec *
semantic_result_lifecycle_state_space_at(const SemanticResult *result,
                                         size_t index)
{
    if (result == NULL || index >= result->lifecycle_state_space_count)
        return NULL;
    return &result->lifecycle_state_spaces[index];
}

size_t
semantic_result_parallel_capture_boundary_count(const SemanticResult *result)
{
    return result != NULL ? result->parallel_capture_boundary_count : 0;
}

const SemanticParallelCaptureBoundaryFact *
semantic_result_parallel_capture_boundary_at(const SemanticResult *result,
                                             size_t index)
{
    if (result == NULL || result->parallel_capture_boundary_count >
            result->parallel_capture_boundary_capacity ||
        (result->parallel_capture_boundary_capacity != 0 &&
            result->parallel_capture_boundaries == NULL) ||
        (result->parallel_capture_boundary_capacity == 0 &&
            result->parallel_capture_boundaries != NULL) ||
        index >= result->parallel_capture_boundary_count)
        return NULL;
    const SemanticParallelCaptureBoundaryFact *boundary =
        &result->parallel_capture_boundaries[index];
    if (boundary->row_count > boundary->row_capacity ||
        (boundary->rows == NULL) != (boundary->row_capacity == 0))
        return NULL;
    return boundary;
}

void
semantic_result_print(const SemanticResult *result)
{
    if (result == NULL)
        return;

    for (size_t i = 0; i < result->diagnostic_count; i++) {
        Diagnostic *d = result->diagnostics[i];
        const char *level = (d->level == DIAG_ERROR) ? "ERROR" : "WARNING";
        fprintf(stderr, "[%s] %u:%u - %s\n",
                level, d->line, d->col, d->message);
    }

    fprintf(stderr, "\n%zu error(s), %zu warning(s)\n",
            result->error_count, result->warning_count);
}
