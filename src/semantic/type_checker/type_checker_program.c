#include "type_checker_program_shared.h"

static double
program_timing_now(void)
{
    return (double)clock() / (double)CLOCKS_PER_SEC;
}

Type *
program_lookup_dag_type_ref_or_unknown(ASTNode *type_node,
                                       SemanticContext *ctx)
{
    Type *resolved;

    /* Top-level placeholders must consume precollected DAG metadata only. */
    resolved = semantic_type_resolution_lookup_metadata_type_ref(ctx,
                                                                type_node);
    return resolved != NULL ? resolved : TYPE_UNKNOWN;
}

Type *
program_lookup_dag_func_return_type_or_void(ASTNode *func_decl,
                                            SemanticContext *ctx)
{
    if (func_decl == NULL || func_decl->type != AST_FUNC_DECL
        || ast_func_return_type(func_decl) == NULL) {
        return TYPE_VOID;
    }
    return program_lookup_dag_type_ref_or_unknown(
        ast_func_return_type(func_decl), ctx);
}

Type *
program_lookup_dag_intent_binding_type_or_unknown(ASTNode *binding,
                                                  SemanticContext *ctx)
{
    if (binding == NULL)
        return TYPE_UNKNOWN;
    if (binding->type == AST_INTENT_INVOLVES)
        return program_lookup_dag_type_ref_or_unknown(
            ast_intent_involves_subject_type(binding), ctx);
    if (binding->type == AST_INTENT_VALUE)
        return program_lookup_dag_type_ref_or_unknown(
            ast_intent_value_type(binding), ctx);
    return TYPE_UNKNOWN;
}

bool
program_report_resolution_oom(SemanticContext *ctx,
                              ASTNode *site,
                              const char *what)
{
    semantic_error_with_hints(ctx,
        PGY_CODE_SEM_UNKNOWN_TYPE,
        PGY_CAUSE_RESOLUTION_OOM,
        PGY_FIX_REDUCE_SCOPE_OR_RETRY,
        site,
        "Type-resolution prepass could not allocate metadata for %s.\n"
        "Reason:\n"
        "- graph-backed declaration prepass ran out of memory while building stable placeholder types\n"
        "Fix:\n"
        "- reduce this compilation unit size and retry\n"
        "- or report the input if this happens on a small program",
        what != NULL ? what : "a declaration");
    return false;
}

/* The entrypoint's result is the process exit status
 * (docs/truth/decisions/2026-11-15_main_int_result_is_exit_status.md), so
 * it returns Void, Never or Int. The entrypoint is the top-level Main, or
 * the top-level main when there is no Main, as MIR selects it. */
static void
program_check_entrypoint_result(ASTNode *program, SemanticContext *ctx)
{
    ASTNode *upper = NULL;
    ASTNode *lower = NULL;
    for (size_t i = 0; i < ast_program_statement_count(program); i++) {
        ASTNode *stmt = ast_program_statement(program, i);
        const char *name = stmt != NULL && stmt->type == AST_FUNC_DECL
            ? ast_declaration_name(stmt) : NULL;
        if (name != NULL && strcmp(name, "Main") == 0 && upper == NULL)
            upper = stmt;
        else if (name != NULL && strcmp(name, "main") == 0 && lower == NULL)
            lower = stmt;
    }
    ASTNode *entry = upper != NULL ? upper : lower;
    if (entry == NULL)
        return;
    Type *result = program_lookup_dag_func_return_type_or_void(entry, ctx);
    if (result == TYPE_UNKNOWN || type_equals(result, TYPE_VOID)
        || type_equals(result, TYPE_NEVER) || type_equals(result, TYPE_INT))
        return;
    semantic_error_with_hints(ctx,
        PGY_CODE_SEM_TYPE_MISMATCH,
        PGY_CAUSE_ENTRYPOINT_RESULT_TYPE,
        PGY_FIX_RETURN_INT_OR_VOID_FROM_MAIN,
        entry,
        "Entrypoint '%s' returns '%s', which is not a process exit status.\n"
        "Reason:\n"
        "- the value the entrypoint returns becomes the process exit status\n"
        "- only Void (status 0), Int (the status) and Never are admitted\n"
        "Fix:\n"
        "- return Int and use it as the exit status\n"
        "- or return Void and end the process with Exit(code) for another status",
        ast_declaration_name(entry),
        result->name != NULL ? result->name : "<unknown>");
}

/* The names a type reference can name. */
static bool
program_predeclare_nominal_name(ASTNode *stmt, SemanticContext *ctx)
{
    switch (stmt->type) {
    case AST_TYPE_ALIAS:
        return program_predeclare_type_alias(stmt, ctx);
    case AST_CLASS_DECL:
        return program_predeclare_class(stmt, ctx);
    case AST_ABILITY_DECL:
        return program_predeclare_ability(stmt, ctx);
    case AST_ENUM_DECL:
        return program_predeclare_enum_type(stmt, ctx);
    case AST_PARTY_DECL: case AST_ROSTER_DECL: case AST_WORLD_DECL:
    case AST_RELATION_DECL: case AST_EFFECT_DECL: case AST_ZONE_DECL:
        return program_predeclare_domain(stmt, ctx);
    default:
        return true;
    }
}

/* The placeholders that read type metadata; every nominal name is known. */
static bool
program_predeclare_signature(ASTNode *stmt, SemanticContext *ctx)
{
    switch (stmt->type) {
    case AST_FUNC_DECL:
        return program_predeclare_function(stmt, ctx);
    case AST_EVENT_DECL:
        return program_predeclare_event(stmt, ctx);
    case AST_ENUM_DECL:
        return program_predeclare_enum_variants(stmt, ctx);
    case AST_EXTERN_BLOCK:
        return program_predeclare_extern_block(stmt, ctx);
    case AST_INTENT_DECL:
        return program_predeclare_intent(stmt, ctx);
    default:
        return true;
    }
}

bool
type_check_program(ASTNode *program, SemanticContext *ctx)
{
    size_t *topo_order = NULL;
    size_t topo_count = 0;
    size_t validated_node_count = 0;
    size_t validated_edge_count = 0;
    bool timing = getenv("PGY_DEBUG_SEMANTIC_TIMING") != NULL
        || getenv("PGY_DEBUG_SEMANTIC_PHASE_TIMING") != NULL;
    double t_mark = 0.0;
    double t_identity_host_index = 0.0;
    double t_precollect = 0.0;
    double t_pass1 = 0.0;
    double t_topo = 0.0;
    double t_worklist = 0.0;
    double t_pass2 = 0.0;

    if (program == NULL || program->type != AST_PROGRAM)
        return false;
    if (!capability_builtin_registry_ready()) {
        semantic_error(ctx, program,
            "Builtin capability policy registry is invalid");
        return false;
    }
    if (timing)
        t_mark = program_timing_now();

    /* Parsed/imported programs arrive finalized. Programmatic AST callers
     * enter through the same AST-owned identity assignment boundary here. */
    if (ast_node_stable_id(program) == 0
        && !ast_assign_stable_ids(program)) {
        semantic_error(ctx, program,
            "Syntax node identity space exhausted before semantic analysis");
        return false;
    }

    ctx->program_root = program;
    if (!ast_program_private_decl_names_seal(program)) {
        semantic_error(ctx, program, "Private declaration source identity is invalid");
        return false;
    }
    if (!semantic_collection_owned_element_requirements_begin(program, ctx))
        return false;
    if (!semantic_string_window_extent_begin(ctx))
        return program_report_resolution_oom(ctx, program,
            "string-window extent records");
    if (!semantic_indexed_string_named_call_begin(ctx))
        return program_report_resolution_oom(ctx, program,
            "String named-call receipts");
    callable_capability_program_begin(ctx, program);
    if (!semantic_build_host_decl_index(ctx, program))
        return program_report_resolution_oom(ctx, program,
            "host declaration index");
    if (timing) {
        t_identity_host_index = program_timing_now() - t_mark;
        t_mark = program_timing_now();
    }
    semantic_type_resolution_precollect_program(program, ctx);
    if (timing) {
        t_precollect = program_timing_now() - t_mark;
        t_mark = program_timing_now();
    }

    /*
     * Pass 1: collect all top-level names so that forward references work.
     * Every nominal name goes first, from the program and the imports
     * appended to it; the placeholders whose signatures read type metadata
     * (function results, event parameters, enum payloads, intent bindings)
     * follow, so a type that names a nominal declared later resolves to it
     * instead of Unknown.
     */
    for (size_t i = 0; i < ast_program_statement_count(program); i++) {
        if (!program_predeclare_nominal_name(
                ast_program_statement(program, i), ctx))
            return false;
    }
    for (size_t i = 0; i < ast_program_statement_count(program); i++) {
        if (!program_predeclare_signature(
                ast_program_statement(program, i), ctx))
            return false;
    }

    /* Before the bodies, as the self-host entrypoint verdict precedes its
     * body checks: a program's first diagnostic is the same on both. */
    program_check_entrypoint_result(program, ctx);

    if (timing) {
        t_pass1 = program_timing_now() - t_mark;
        t_mark = program_timing_now();
    }

    if (!type_resolution_validate_graph(ctx))
        return false;
    validated_node_count = ctx->type_resolution_graph.node_count;
    validated_edge_count = ctx->type_resolution_graph.edge_count;
    if (!type_resolution_build_topo_order(&ctx->type_resolution_graph,
                                          &topo_order,
                                          &topo_count)) {
        free(topo_order);
        return program_report_resolution_oom(ctx, program,
            "type-resolution topological order");
    }
    if (timing) {
        t_topo = program_timing_now() - t_mark;
        t_mark = program_timing_now();
    }

    semantic_run_type_resolution_worklist(program, ctx, topo_order, topo_count);
    if (timing) {
        t_worklist = program_timing_now() - t_mark;
        t_mark = program_timing_now();
    }

    /* Participant roles are declaration facts, not a byproduct of Pass 2
     * source order.  Resolve them once after type metadata is materialized so
     * an earlier zone can consume an effect/relation declared later. */
    if (!semantic_collect_domain_participant_role_facts(program, ctx)
        && !ctx->has_error) {
        semantic_error(ctx, program,
            "Semantic domain participant role prepass failed closed");
    }

    /*
     * Pass 2: full type-check
     */
    if (!semantic_param_publication_begin(ctx) || !semantic_array_storage_deferral_begin(ctx))
        return program_report_resolution_oom(ctx, program,
            "inout preservation deferral");
    for (size_t i = 0; i < ast_program_statement_count(program); i++) {
        ASTNode *stmt = ast_program_statement(program, i);
        double t_stmt = timing ? program_timing_now() : 0.0;

        type_check_statement(stmt, ctx);
        if (timing) {
            t_stmt = program_timing_now() - t_stmt;
            if (t_stmt > 0.1 && stmt != NULL) {
                fprintf(stderr,
                        "[semantic timing]   stmt kind=%d line=%u name=%s"
                        " %.3fs\n",
                        (int)stmt->type, stmt->line,
                        ast_declaration_name(stmt) != NULL
                            ? ast_declaration_name(stmt)
                            : "(unnamed)",
                        t_stmt);
            }
        }
    }
    if (timing) {
        t_pass2 = program_timing_now() - t_mark;
        t_mark = program_timing_now();
        fprintf(stderr,
                "[semantic timing] type_check_program:"
                " identity_host_index=%.3f precollect=%.3f"
                " pass1_placeholders=%.3f topo=%.3f worklist=%.3f"
                " pass2_full_check=%.3f\n",
                t_identity_host_index, t_precollect, t_pass1, t_topo,
                t_worklist, t_pass2);
        type_check_expr_debug_visit_report();
        type_check_stmt_debug_visit_report();
    }

    if (!semantic_param_publication_seal_inputs(ctx)) {
        if (!ctx->has_error)
            semantic_error(ctx, program,
                "Typed parameter publication input sealing failed closed");
        goto refused;
    }
    if (timing) {
        fprintf(stderr, "[semantic phase] seal_inputs=%.3f\n",
            program_timing_now() - t_mark);
        t_mark = program_timing_now();
    }
    if (!semantic_param_publication_prepare_flow_summaries(ctx)) {
        if (!ctx->has_error)
            semantic_error(ctx, program,
                "Typed parameter flow preparation failed closed");
        goto refused;
    }
    if (timing) {
        fprintf(stderr, "[semantic phase] prepare_flow=%.3f\n",
            program_timing_now() - t_mark);
        t_mark = program_timing_now();
    }
    /* Copy landing consumes the sealed generation before escape diagnostics,
     * but owns no safety diagnostic. The complete move checker remains in
     * its original downstream position. */
    if (!semantic_default_aggregate_landing_prepare(ctx)) {
        if (!ctx->has_error)
            semantic_error(ctx, program,
                "Aggregate copy landing failed closed");
        goto refused;
    }
    if (timing) {
        fprintf(stderr, "[semantic phase] aggregate_landing=%.3f\n",
            program_timing_now() - t_mark);
        t_mark = program_timing_now();
    }
    if (!semantic_param_publication_finalize(ctx)) {
        if (!ctx->has_error)
            semantic_error(ctx, program,
                "Final typed parameter publication failed closed");
        goto refused;
    }
    if (!semantic_function_value_borrow_finalize(ctx)) {
        if (!ctx->has_error)
            semantic_error(ctx, program,
                "Function value borrow check failed closed");
        goto refused;
    }
    if (timing) {
        fprintf(stderr, "[semantic phase] publication_finalize=%.3f\n",
            program_timing_now() - t_mark);
        t_mark = program_timing_now();
    }
    size_t finalizer_copies_before = ctx->loan_copy_landing_selected_count;
    size_t finalizer_stores_before = ctx->string_store_landing_selected_count;
    bool owned_requirements_finalized =
        semantic_collection_owned_string_results_prepare(ctx)
        && semantic_array_storage_deferral_finalize(ctx)
        && semantic_owned_string_finalize(ctx)
        && semantic_collection_owned_element_requirements_finalize(ctx)
        && semantic_call_argument_sibling_finalize(ctx);
    if (!owned_requirements_finalized) {
        goto refused;
    }
    if (timing) {
        fprintf(stderr, "[semantic phase] owned_results=%.3f\n",
            program_timing_now() - t_mark);
        t_mark = program_timing_now();
    }
    if (timing) fprintf(stderr,
        "[semantic timing] final_phase=owned copies=%zu stores=%zu error=%d\n",
        ctx->loan_copy_landing_selected_count,
        ctx->string_store_landing_selected_count, ctx->has_error ? 1 : 0);
    bool deferred_discovery = false;
    if (!semantic_string_window_extent_finalize(ctx)) {
        if (!ctx->has_error || !ctx->loan_copy_landing_has_deferred_error
            || (ctx->loan_copy_landing_selected_count
                    == finalizer_copies_before
                && ctx->string_store_landing_selected_count
                    == finalizer_stores_before)) {
            goto refused;
        }
        ctx->has_error = false;
        if (!semantic_default_aggregate_landing_discover_finalized(ctx)) {
            goto refused;
        }
        /* Diagnostics from this planning walk describe the already rejected
         * generation.  They grant no fact and must not prevent downstream
         * owners from discovering their exact plans; the mandatory replay
         * emits any error that survives those plans. */
        ctx->has_error = false;
        deferred_discovery = true;
    }
    if (timing) {
        fprintf(stderr, "[semantic phase] window=%.3f\n",
            program_timing_now() - t_mark);
        t_mark = program_timing_now();
    }
    if (timing) fprintf(stderr,
        "[semantic timing] final_phase=window copies=%zu stores=%zu error=%d\n",
        ctx->loan_copy_landing_selected_count,
        ctx->string_store_landing_selected_count, ctx->has_error ? 1 : 0);
    if (!deferred_discovery
        && !semantic_default_aggregate_move_finalize(ctx)) {
        goto refused;
    }
    if (timing) {
        fprintf(stderr, "[semantic phase] aggregate_finalize=%.3f\n",
            program_timing_now() - t_mark);
        t_mark = program_timing_now();
    }
    if (timing) fprintf(stderr,
        "[semantic timing] final_phase=aggregate copies=%zu stores=%zu error=%d\n",
        ctx->loan_copy_landing_selected_count,
        ctx->string_store_landing_selected_count, ctx->has_error ? 1 : 0);
    if (!semantic_allocator_lane_loan_finalize(ctx)) {
        goto refused;
    }
    if (timing) {
        fprintf(stderr, "[semantic phase] allocator_finalize=%.3f\n",
            program_timing_now() - t_mark);
        t_mark = program_timing_now();
    }
    if (timing) fprintf(stderr,
        "[semantic timing] final_phase=allocator copies=%zu stores=%zu error=%d\n",
        ctx->loan_copy_landing_selected_count,
        ctx->string_store_landing_selected_count, ctx->has_error ? 1 : 0);
    if (!semantic_indexed_string_named_call_finalize(ctx)) {
        goto refused;
    }
    if (timing) {
        fprintf(stderr, "[semantic phase] named_call_finalize=%.3f\n",
            program_timing_now() - t_mark);
        t_mark = program_timing_now();
    }
    if (timing) fprintf(stderr,
        "[semantic timing] final_phase=named_call copies=%zu stores=%zu error=%d\n",
        ctx->loan_copy_landing_selected_count,
        ctx->string_store_landing_selected_count, ctx->has_error ? 1 : 0);

    /* Pass 2 normally consumes the precollected graph.  If a legacy checker
     * still adds a dependency, validate that new graph generation exactly
     * once instead of unconditionally revalidating an unchanged graph. */
    if (timing) fprintf(stderr,
        "[semantic timing] post_phase=pre_graph copies=%zu stores=%zu error=%d changed=%d\n",
        ctx->loan_copy_landing_selected_count,
        ctx->string_store_landing_selected_count, ctx->has_error ? 1 : 0,
        (ctx->type_resolution_graph.node_count != validated_node_count
            || ctx->type_resolution_graph.edge_count != validated_edge_count)
            ? 1 : 0);
    if ((ctx->type_resolution_graph.node_count != validated_node_count
         || ctx->type_resolution_graph.edge_count != validated_edge_count)
        && !type_resolution_validate_graph(ctx)) {
        free(topo_order);
        return false;
    }
    if (timing) fprintf(stderr,
        "[semantic timing] post_phase=graph copies=%zu stores=%zu error=%d\n",
        ctx->loan_copy_landing_selected_count,
        ctx->string_store_landing_selected_count, ctx->has_error ? 1 : 0);
    semantic_maybe_print_type_resolution_stats(ctx);

    semantic_future_require_scope_retired(
        ctx->scope, program, ctx, "program exit");
    if (timing) fprintf(stderr,
        "[semantic timing] post_phase=future copies=%zu stores=%zu error=%d\n",
        ctx->loan_copy_landing_selected_count,
        ctx->string_store_landing_selected_count, ctx->has_error ? 1 : 0);

    free(topo_order);
    bool capability_ok = callable_capability_seal(ctx);
    if (timing) fprintf(stderr,
        "[semantic timing] post_phase=capability copies=%zu stores=%zu error=%d ok=%d\n",
        ctx->loan_copy_landing_selected_count,
        ctx->string_store_landing_selected_count, ctx->has_error ? 1 : 0,
        capability_ok ? 1 : 0);
    if (!capability_ok || ctx->has_error) return false;
    size_t receipt_copies_before = ctx->loan_copy_landing_selected_count;
    size_t receipt_stores_before = ctx->string_store_landing_selected_count;
    if (timing) fprintf(stderr,
        "[semantic timing] post_phase=receipt_enter copies=%zu stores=%zu error=%d ready=%d\n",
        receipt_copies_before, receipt_stores_before, ctx->has_error ? 1 : 0,
        semantic_param_publication_ready(ctx) ? 1 : 0);
    bool receipt_prepare_ok = semantic_indexed_string_borrow_prepare(ctx);
    if (timing) {
        fprintf(stderr, "[semantic phase] post_and_receipts=%.3f\n",
            program_timing_now() - t_mark);
        t_mark = program_timing_now();
    }
    if (timing) fprintf(stderr,
        "[semantic timing] post_phase=receipt_exit copies=%zu stores=%zu error=%d ok=%d\n",
        ctx->loan_copy_landing_selected_count,
        ctx->string_store_landing_selected_count, ctx->has_error ? 1 : 0,
        receipt_prepare_ok ? 1 : 0);
    if (!receipt_prepare_ok) {
        return false;
    }
    if (deferred_discovery) return false;
    return semantic_indexed_string_borrow_finalize(ctx);

refused:
    /* A program a post-Pass-2 owner refuses still built and validated its
     * type-resolution graph; the stats observe that graph, not admission. */
    semantic_maybe_print_type_resolution_stats(ctx);
    free(topo_order);
    return false;
}
