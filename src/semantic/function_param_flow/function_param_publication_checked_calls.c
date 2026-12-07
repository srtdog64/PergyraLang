#include "function_param_publication_routines_shared.h"
#include "function_param_flow_closure_worklist.h"
bool semantic_param_publication_record_result_allocator_binding(SemanticContext *ctx,
    ASTNode *declaration, const Type *type)
{
    if (!semantic_param_publication_pending(ctx) || declaration == NULL || declaration->type != AST_LET_DECL ||
        type != TYPE_ALLOCATOR || ast_node_stable_id(declaration) == 0) return false;
    ASTNode *init = ast_let_initializer(declaration);
    if (ast_let_is_alias(declaration) || publication_checked_intrinsic(ctx, init,
        BUILTIN_ALLOCATOR_RESULT, TYPE_ALLOCATOR, 0) == NULL) return true;
    const ASTNode *caller = callable_capability_current_declaration(ctx);
    if (caller == NULL || caller->type != AST_FUNC_DECL || ast_node_stable_id(caller) == 0) return true;
    PublishedNode *row = publication_node(ctx->function_param_publications, declaration, true);
    if (row == NULL) return false;
    if (row->result_allocator_binding) return row->allocator_initializer == init && row->allocator_type == type;
    char *name = pergyra_strdup(ast_let_name(declaration));
    if (name == NULL) return false;
    free(row->target_name); row->target_name = name;
    row->allocator_initializer = init; row->allocator_initializer_id = ast_node_stable_id(init);
    row->allocator_type_node = ast_let_type(declaration);
    row->allocator_type_node_id = ast_node_stable_id(row->allocator_type_node);
    row->allocator_type = type; row->caller = caller; row->caller_id = ast_node_stable_id(caller);
    row->result_allocator_binding = true;
    return true;
}
void semantic_param_publication_invalidate_allocator_binding(SemanticContext *ctx, const ASTNode *value)
{
    if (!publication_generation_ready(ctx)) return;
    while (value != NULL && (value->type == AST_MEMBER_ACCESS || value->type == AST_ARRAY_ACCESS))
        value = value->type == AST_MEMBER_ACCESS ? ast_member_object(value) : ast_array_access_array(value);
    if (value == NULL || value->type != AST_IDENTIFIER) return;
    PublishedNode *row = publication_allocator_binding(ctx, ast_identifier_binding_syntax_id(value));
    if (row != NULL && row->result_allocator_binding) row->allocator_invalidated = true;
}
/* The call's Allocator argument at `ordinal` names a local this routine
 * made with AllocatorResult() and never rebound or handed to a call that
 * could rebind it: a result lane, whose finished text owns heap storage. */
static bool publication_result_lane_argument(const SemanticContext *ctx, const PublishedNode *call_row,
    size_t ordinal)
{
    if (call_row == NULL || ordinal >= call_row->argument_count ||
        call_row->arguments[ordinal].type != TYPE_ALLOCATOR ||
        call_row->arguments[ordinal].shape != AST_IDENTIFIER) return false;
    const PublishedCallArgument *arg = &call_row->arguments[ordinal];
    PublishedNode *row = publication_allocator_binding(ctx, arg->binding);
    if (row == NULL || !row->result_allocator_binding || row->allocator_invalidated ||
        row->node == NULL || row->node->type != AST_LET_DECL || row->id != ast_node_stable_id(row->node) ||
        row->id != arg->binding || ast_let_is_alias(row->node) || row->allocator_type != TYPE_ALLOCATOR ||
        row->target_name == NULL || ast_let_name(row->node) == NULL ||
        strcmp(row->target_name, ast_let_name(row->node)) != 0 || ast_identifier_name(arg->node) == NULL ||
        strcmp(row->target_name, ast_identifier_name(arg->node)) != 0 || row->caller == NULL ||
        row->caller != call_row->caller || row->caller_id != ast_node_stable_id(row->caller) ||
        row->allocator_initializer != ast_let_initializer(row->node) || row->allocator_initializer_id == 0 ||
        row->allocator_initializer_id != ast_node_stable_id(row->allocator_initializer) ||
        row->allocator_type_node != ast_let_type(row->node) ||
        row->allocator_type_node_id != ast_node_stable_id(row->allocator_type_node) ||
        (row->allocator_type_node != NULL && (row->allocator_type_node_id == 0 ||
         semantic_type_resolution_lookup_metadata_type_ref((SemanticContext *)ctx,
             (ASTNode *)row->allocator_type_node) != TYPE_ALLOCATOR))) return false;
    return publication_checked_intrinsic(ctx, row->allocator_initializer,
        BUILTIN_ALLOCATOR_RESULT, TYPE_ALLOCATOR, 0) != NULL;
}
bool semantic_param_publication_checked_finish_independent(const SemanticContext *ctx, const ASTNode *call)
{
    PublishedNode *finish = publication_checked_intrinsic(ctx, call, BUILTIN_TEXT_BUILDER_FINISH, TYPE_STRING, 2);
    return finish != NULL && finish->arguments[0].type == TYPE_TEXT_BUILDER &&
        publication_result_lane_argument(ctx, finish, 1);
}
bool semantic_param_publication_result_lane_argument(const SemanticContext *ctx, const ASTNode *call, size_t ordinal)
{
    return semantic_param_publication_checked_call(ctx, call) &&
        publication_result_lane_argument(ctx, publication_result_current(ctx, call), ordinal);
}
bool semantic_param_publication_pending(const SemanticContext *ctx)
{ return publication_generation_ready(ctx) && ctx->function_param_publications->pending; }
bool semantic_param_publication_inputs_ready(const SemanticContext *ctx)
{ return publication_generation_ready(ctx) && ctx->function_param_publications->inputs_ready; }
bool semantic_param_publication_checked_call(const SemanticContext *ctx, const ASTNode *call)
{
    if (!semantic_param_publication_inputs_ready(ctx)) return false;
    PublishedNode *row = publication_node(ctx->function_param_publications, call, false);
    return publication_call_ready(ctx, row);
}
bool semantic_param_publication_checked_argument(const SemanticContext *ctx, const ASTNode *call, size_t ordinal)
{
    return semantic_param_publication_checked_call(ctx, call) && ordinal < ast_call_arg_count(call);
}
bool semantic_param_publication_checked_none(const SemanticContext *ctx, const ASTNode *call)
{
    PublishedNode *row = publication_result_current(ctx, call);
    return row != NULL && row->nominal_result == NULL && !row->result_relation &&
        row->target_shape == AST_IDENTIFIER && row->kind_present && row->stdlib &&
        row->builtin == BUILTIN_NOT_BUILTIN && row->declaration == 0 && row->value_binding == 0 &&
        row->argument_count == 0 && ast_call_arg_count(call) == 0 && row->target_name != NULL &&
        strcmp(row->target_name, "None") == 0 && type_is_constructed_named(row->value_type, "Option");
}
bool semantic_param_publication_call_analysis_unmodelled(
    const SemanticContext *ctx, const ASTNode *call)
{
    PublishedNode *row = publication_result_current(ctx, call);
    if (row == NULL || row->nominal_result != NULL || row->result_relation) return false;
    if (row->kind_present && row->builtin == BUILTIN_TEXT_BUILDER_FINISH) {
        bool depends = false, retains = false;
        return !semantic_param_publication_checked_result_relation(ctx, call, 1, &depends, &retains);
    }
    if (semantic_param_publication_checked_none(ctx, call)) return false;
    if (semantic_param_publication_checked_local_owner_constructor(ctx, call)) return false;
    if (row->selected_callable != NULL &&
        semantic_param_publication_direct_callee(ctx, call) != NULL) return false;
    if (row->target_shape == AST_IDENTIFIER && row->kind_present &&
        row->builtin == BUILTIN_NOT_BUILTIN && row->stdlib &&
        row->declaration == 0 && row->value_binding == 0 &&
        row->value_type != TYPE_VOID && !publication_physical_scalar(row->value_type) &&
        !row->origin_ready && !(row->string_value && semantic_indexed_string_independent_result(call, ctx)) &&
        !semantic_typed_map_query_fact_issued(ctx, call) &&
        !semantic_typed_map_query_result_independent(ctx, call)) {
        /* A checked relation for every argument models the call. */
        bool related = row->argument_count != 0;
        for (size_t i = 0; related && i < row->argument_count; i++) {
            bool depends = false, retains = false;
            related = semantic_param_publication_checked_backing_relation(ctx, call, i, &depends, &retains);
        }
        return !related;
    }
    if (semantic_param_publication_slice_view_receiver(ctx, call) != NULL) return false;
    if (row->target_shape == AST_MEMBER_ACCESS) {
        const ASTNode *receiver = ast_member_object(row->target);
        PublishedNode *value = publication_current_value(ctx, receiver);
        return receiver != NULL && receiver == row->call_receiver && row->call_receiver_id != 0 &&
            row->call_receiver_id == ast_node_stable_id(receiver) && value != NULL &&
            value->value_type != NULL && value->value_type != TYPE_UNKNOWN;
    }
    if (row->value_binding != 0) {
        PublishedNode *target = publication_current_value(ctx, row->target);
        return row->target_shape == AST_IDENTIFIER && row->target_binding == row->value_binding &&
            target != NULL && target->value_type != NULL && target->value_type->kind == TYPE_KIND_FUNCTION;
    }
    /* Absence of a routine is not constructor evidence: only the typed
     * producer's exact nominal target receipt distinguishes this case. */
    if (row->unmodelled_constructor == NULL || row->unmodelled_constructor_id == 0 ||
        row->unmodelled_constructor_id != ast_node_stable_id(row->unmodelled_constructor) ||
        row->unmodelled_constructor->type != AST_CLASS_DECL || ast_class_is_struct(row->unmodelled_constructor) ||
        row->unmodelled_constructor_type != row->value_type || row->value_type->kind != TYPE_KIND_CLASS ||
        row->value_type->nominal_flavor != TYPE_NOMINAL_CLASS ||
        row->target_shape != AST_IDENTIFIER || row->target_name == NULL ||
        ast_class_name(row->unmodelled_constructor) == NULL ||
        strcmp(row->target_name, ast_class_name(row->unmodelled_constructor)) != 0 ||
        (row->declaration != 0 && row->declaration != row->unmodelled_constructor_id) ||
        publication_routine(ctx->function_param_publications, row->unmodelled_constructor_id) != NULL) return false;
    return true;
}
bool semantic_param_publication_admitted_view(const SemanticContext *ctx, SemanticParamPublicationView *view)
{
    if (view == NULL || !semantic_param_publication_inputs_ready(ctx)) return false;
    const FunctionParamPublicationStore *store = ctx->function_param_publications;
    *view = (SemanticParamPublicationView){store->program, store->program_id, store->routines,
        store->routine_count, store->calls, store->call_count,
        store->default_borrow_calls, store->default_borrow_call_count,
        store->body_calls, store->body_call_count,
        store->read_loans, store->read_loan_count};
    return true;
}
bool semantic_param_publication_view_current(const SemanticContext *ctx, const SemanticParamPublicationView *view)
{
    if (view == NULL || !semantic_param_publication_inputs_ready(ctx)) return false;
    const FunctionParamPublicationStore *store = ctx->function_param_publications;
    return view->program == store->program && view->program_id == store->program_id &&
        view->routines == store->routines && view->routine_count == store->routine_count &&
        view->calls == store->calls && view->call_count == store->call_count &&
        view->default_borrow_calls == store->default_borrow_calls &&
        view->default_borrow_call_count == store->default_borrow_call_count &&
        view->read_loans == store->read_loans && view->read_loan_count == store->read_loan_count &&
        view->body_calls == store->body_calls && view->body_call_count == store->body_call_count;
}
bool semantic_param_publication_seal_inputs(SemanticContext *ctx)
{
    if (!semantic_param_publication_pending(ctx) || ctx->function_param_flow_summaries != NULL) return false;
    if (!semantic_typed_map_query_facts_ready(ctx)) return false;
    FunctionParamPublicationStore *store = ctx->function_param_publications;
    store->verify_currency_memo =
        getenv("PGY_VERIFY_FLOW_CURRENCY_MEMO") != NULL;
    for (size_t n = 0; n < store->node_capacity; n++) {
        PublishedNode *row = &store->nodes[n];
        if (row->id == 0) continue;
        if (row->id != ast_node_stable_id(row->node) ||
            (row->call_present && !publication_call_ready(ctx, row))) return false;
        if (row->call_present) row->call_current_at_seal = true;
    }
    for (size_t r = 0; r < store->routine_count; r++) {
        PendingRoutine *row = &store->routines[r];
        if (!semantic_param_publication_routine_inputs_current(ctx, row->decl, false)) return false;
        row->inputs_current_at_seal = true;
    }
    for (size_t c = 0; c < store->call_count; c++) {
        PendingRefCall *row = &store->calls[c];
        size_t formal = 0;
        if (row->call_id != ast_node_stable_id(row->call) || row->site_id != ast_node_stable_id(row->site) ||
            !publication_ref_call_tuple(ctx, row->call, row->site, row->callee, row->ordinal, &formal) ||
            row->formal_ordinal != formal || row->formal_id != ast_func_param_stable_id(ast_func_param(row->callee, formal)) ||
            row->call_target != ast_call_callee(row->call) ||
            row->call_target_id != ast_node_stable_id(row->call_target) ||
            row->argument_count != ast_call_arg_count(row->call) ||
            row->callee_id != ast_node_stable_id(row->callee) ||
            publication_routine(store, row->callee_id) == NULL ||
            (row->caller != NULL && row->caller_id != ast_node_stable_id(row->caller))) return false;
    }
    for (size_t c = 0; c < store->default_borrow_call_count; c++) {
        PendingBorrowedDefaultCall *row = &store->default_borrow_calls[c];
        size_t formal = 0;
        if (row->call_id != ast_node_stable_id(row->call) ||
            row->site_id != ast_node_stable_id(row->site) ||
            !publication_default_borrow_call_tuple(ctx, row->call, row->site,
                row->callee, row->ordinal, &formal) ||
            row->formal_ordinal != formal ||
            row->formal_id != ast_func_param_stable_id(
                ast_func_param(row->callee, formal)) ||
            row->call_target != ast_call_callee(row->call) ||
            row->call_target_id != ast_node_stable_id(row->call_target) ||
            row->argument_count != ast_call_arg_count(row->call) ||
            row->callee_id != ast_node_stable_id(row->callee) ||
            publication_routine(store, row->callee_id) == NULL ||
            (row->caller != NULL &&
             row->caller_id != ast_node_stable_id(row->caller))) {
            return false;
        }
    }
    for (size_t b = 0; b < store->body_call_count; b++) {
        PendingBodyCall *row = &store->body_calls[b];
        PendingRoutine *caller = publication_routine(store, row->caller_id);
        PendingRoutine *callee = publication_routine(store, row->callee_id);
        PublishedNode *published = publication_node(store, row->call, false);
        if (row->call_id != ast_node_stable_id(row->call) || row->call->type != AST_CALL ||
            row->caller_id != ast_node_stable_id(row->caller) ||
            ast_call_semantic_callee_decl_id(row->call) != row->callee_id ||
            ast_call_semantic_callee_value_binding_id(row->call) != 0 ||
            caller == NULL || caller->decl != row->caller || callee == NULL ||
            published == NULL || !published->call_present ||
            published->node != row->call || published->id != row->call_id ||
            published->body_call_index_plus_one != 0) {
            return false;
        }
        row->caller_index = (size_t)(caller - store->routines);
        row->callee_index = (size_t)(callee - store->routines);
        published->body_call_index_plus_one = b + 1;
    }
    /* The seal above replayed the program generation and every published
     * input. The AST topology is immutable for the rest of this store's
     * lifetime; verification mode still replays the generation on each use. */
    store->program_current_at_seal = true;
    store->pending = false; store->inputs_ready = true;
    SemanticParamPublicationView view;
    return semantic_param_publication_admitted_view(ctx, &view);
}

bool publication_array_result_borrowed_formal(Type *function_type,
    const Type *formal_type, ParamMode mode, SemanticContext *ctx)
{
    const Type *result_type = function_type == NULL
        ? NULL : type_function_return_type(function_type);
    return type_is_constructed_named(result_type, "Array") &&
        (mode == PARAM_MODE_DEFAULT || mode == PARAM_MODE_MUT_REF) &&
        formal_type != NULL && formal_type != TYPE_UNKNOWN &&
        !publication_physical_scalar(formal_type) &&
        semantic_classify_ownership_type(formal_type, ctx) ==
            OWNERSHIP_TYPE_BORROW_TRACKED;
}

static bool
publication_flow_summary_demand(SemanticContext *ctx, ASTNode *decl,
    size_t formal, bool timing, bool *demanded, size_t *demand_count)
{
    if (ctx == NULL || decl == NULL || demanded == NULL ||
        demand_count == NULL) {
        return false;
    }
    if (!*demanded && !function_param_flow_publication_demand_begin(ctx, decl))
        return false;
    *demanded = true;
    (*demand_count)++;
    clock_t started = timing ? clock() : 0;
    size_t entries_before = ctx->function_param_flow_summaries != NULL
        ? ctx->function_param_flow_summaries->count : 0;
    size_t evaluations_before = ctx->function_param_flow_summaries != NULL
        ? ctx->function_param_flow_summaries->body_evaluations : 0;
    (void)function_param_flow_summary_for_param(ctx, decl, formal);
    if (timing) {
        double elapsed = (double)(clock() - started) /
            (double)CLOCKS_PER_SEC;
        FunctionParamFlowSummaryStore *flow =
            ctx->function_param_flow_summaries;
        if (elapsed >= 0.05)
            fprintf(stderr,
                "[semantic timing] flow_demand routine=%s formal=%zu"
                " elapsed=%.3f new_entries=%zu evaluations=%zu\n",
                ast_declaration_name(decl) != NULL
                    ? ast_declaration_name(decl) : "<unknown>",
                formal, elapsed,
                flow != NULL && flow->count >= entries_before
                    ? flow->count - entries_before : 0,
                flow != NULL && flow->body_evaluations >= evaluations_before
                    ? flow->body_evaluations - evaluations_before : 0);
    }
    return ctx->function_param_flow_summaries != NULL &&
        !ctx->function_param_flow_summaries->failed;
}

bool semantic_param_publication_prepare_flow_summaries(SemanticContext *ctx)
{
    FunctionParamPublicationStore *store = ctx != NULL
        ? ctx->function_param_publications : NULL;
    SemanticParamPublicationView view;
    if (store == NULL || store->pending || !store->inputs_ready ||
        store->finalized ||
        !semantic_param_publication_admitted_view(ctx, &view))
        return false;
    if (store->flow_summaries_prepared) return true;

    /* Publication order is the one preparation schedule for this sealed
     * generation. In particular, a landing query must not open a large
     * recursive closure early merely because it encountered one local. */
    bool demanded = false;
    bool timing = getenv("PGY_DEBUG_SEMANTIC_TIMING") != NULL;
    size_t demand_count = 0;
    clock_t demand_loop_started = timing ? clock() : 0;
    for (size_t r = 0; r < view.routine_count; r++) {
        const PendingRoutine *row = &view.routines[r];
        if (ast_func_body(row->decl) == NULL) continue;
        for (size_t p = 0; p < row->count; p++) {
            FuncParam *param = ast_func_param(row->decl, p);
            if (param == NULL || (param->mode != PARAM_MODE_REF &&
                !publication_array_result_borrowed_formal(row->function_type,
                    row->types[p], param->mode, ctx)))
                continue;
            if (!publication_flow_summary_demand(ctx, row->decl, p, timing,
                    &demanded, &demand_count))
                return false;
        }
    }
    for (size_t c = 0; c < view.default_borrow_call_count; c++) {
        const PendingBorrowedDefaultCall *row =
            &view.default_borrow_calls[c];
        size_t formal = 0;
        if (!semantic_param_publication_default_borrow_call_current(
                ctx, row, &formal) ||
            !publication_flow_summary_demand(ctx, row->callee, formal, timing,
                &demanded, &demand_count)) {
            return false;
        }
    }
    if (timing) {
        FunctionParamFlowSummaryStore *flow =
            ctx->function_param_flow_summaries;
        fprintf(stderr,
            "[semantic timing] flow_demand_loop=%.3f demands=%zu"
            " entries=%zu evaluations=%zu cache_hits=%zu recursion_hits=%zu"
            " fixed_point_passes=%zu work_units=%zu frame_visits=%zu"
            " indexed_statements=%zu indexed_points=%zu\n",
            (double)(clock() - demand_loop_started) /
                (double)CLOCKS_PER_SEC,
            demand_count, flow != NULL ? flow->count : 0,
            flow != NULL ? flow->body_evaluations : 0,
            flow != NULL ? flow->cache_hits : 0,
            flow != NULL ? flow->recursion_hits : 0,
            flow != NULL ? flow->fixed_point_passes : 0,
            flow != NULL ? flow->work_units : 0,
            flow != NULL ? flow->closure_frame_node_visits : 0,
            flow != NULL ? flow->indexed_statement_visits : 0,
            flow != NULL ? flow->indexed_program_points : 0);
    }
    clock_t result_demands_started = timing ? clock() : 0;
    bool result_demands_ready =
        semantic_collection_owned_string_result_flow_demands_prepare(ctx);
    bool publication_demand_ready = !demanded ||
        function_param_flow_publication_demand_end(ctx);
    if (!result_demands_ready || !publication_demand_ready)
        return false;
    if (timing)
        fprintf(stderr,
            "[semantic timing] owned_result_flow_demands=%.3f\n",
            (double)(clock() - result_demands_started) /
                (double)CLOCKS_PER_SEC);
    if (demanded && ctx->function_param_flow_summaries == NULL) return false;
    store->flow_summaries_prepared = true;
    return true;
}

bool semantic_param_publication_finalize(SemanticContext *ctx)
{
    FunctionParamPublicationStore *store = ctx != NULL
        ? ctx->function_param_publications : NULL;
    SemanticParamPublicationView view;
    if (store == NULL || store->pending || !store->inputs_ready
        || store->finalized
        || !semantic_param_publication_admitted_view(ctx, &view))
        return false;
    if (!semantic_param_publication_prepare_flow_summaries(ctx)) return false;
    if (!semantic_consume_param_publication(ctx, &view)) return false;
    store->finalized = !ctx->has_error;
    return !ctx->has_error;
}
