#include "type_checker_ownership_param_summary_shared.h"

static bool sparse_loan_admitted(SemanticContext *ctx,
    const SemanticParamPublicationView *view, ASTNode *caller, ASTNode *seed,
    uint32_t owner_slot_id, uint32_t restore_owner_id,
    const PendingRefCall *return_loan, unsigned allowed_effects,
    ASTNode **escape_site, ASTNode **escape_carrier, const FunctionParamFlowLoanEscapes *copied,
    const FunctionParamFlowResultPath *owner_path,
    const FunctionParamFlowResultPath *seed_path, LoanCarriers *carriers);

static bool sparse_loan_admitted(SemanticContext *ctx,
    const SemanticParamPublicationView *view, ASTNode *caller, ASTNode *seed,
    uint32_t owner_slot_id, uint32_t restore_owner_id,
    const PendingRefCall *return_loan, unsigned allowed_effects,
    ASTNode **escape_site, ASTNode **escape_carrier, const FunctionParamFlowLoanEscapes *copied,
    const FunctionParamFlowResultPath *owner_path,
    const FunctionParamFlowResultPath *seed_path, LoanCarriers *carriers)
{
    SlotFunctionLookup lookup = {ctx, ctx->function_param_publications->program};
    FunctionParamFlowSummaryStore *store = function_param_flow_store_get(&lookup);
    FunctionParamFlowProgramPointIndex *index;
    if (store == NULL || store->failed || store->solving ||
        caller == NULL || caller->type != AST_FUNC_DECL ||
        !function_param_flow_program_point_index_build(store, caller, &index) ||
        !function_param_flow_backing_rows_current(store, caller)) return false;
    if (!function_param_flow_program_point_index_build(store, caller, &index)) return false;
    bool private_stores_closed = index->private_local_stores && function_param_flow_no_store_graph(store, caller);
    if (!function_param_flow_program_point_index_build(store, caller, &index)) return false;
    /* One origin and one external-destination flag: neither is a formal ordinal. */
    unsigned effects = 0, outward_effects = 0;
    uint64_t outputs = 0;
    FunctionParamFlowBackingFact fact = {.origin_count = 1, .origin_words = 1,
        .destination_count = 1, .destination_words = 1, .effects = &effects,
        .outward_effects = &outward_effects, .outputs = &outputs,
        .complete = true, .claims = index->claims};
    ReturnedBacking state = {0};
    state.store = store;
    state.lookup = lookup;
    state.decl = caller;
    state.fact = &fact;
    state.private_stores_closed = private_stores_closed;
    state.loan_seed = seed;
    state.loan_owner_slot_id = owner_slot_id;
    state.loan_restore_owner_id = restore_owner_id;
    state.copied = copied;
    if (owner_path != NULL) state.loan_owner_path = *owner_path;
    state.loan_owner_path_current = owner_path != NULL && owner_path->present;
    for (size_t p = 0; p < ast_func_param_count(caller); p++) {
        FuncParam *param = ast_func_param(caller, p);
        FunctionParamFlowBackingBinding *binding = backing_binding(&state, ast_func_param_stable_id(param), true);
        if (binding == NULL) break;
        if (param->mode == PARAM_MODE_REF || param->mode == PARAM_MODE_MUT_REF) binding->destinations[0] = 1;
    }
    ASTNode **roots = index->dependency_roots;
    size_t root_count = index->dependency_root_count;
    do {
        if (fact.epoch == SIZE_MAX) { function_param_flow_fail(store, caller, "backing iteration identity overflow"); fact.complete = false; break; }
        fact.epoch++; fact.changed = false;
        for (size_t r = 0; r < root_count && fact.complete; r++) backing_consumers(&state, roots[r]);
    } while (fact.changed && fact.complete);
    if (state.escape_site != NULL) *escape_site = state.escape_site;
    if (escape_carrier != NULL) *escape_carrier = state.escape_carrier;
    /* A returned loan keeps its source storage. Even when the sparse walk
     * finds only the caller's return edge, the source walk must prove static
     * backing, a `ref` formal that the caller also returns, or an unchanged
     * local owner. */
    bool owner_walk = return_loan != NULL;
    bool base_admitted = fact.complete && !fact.pending &&
        function_param_flow_backing_effect_facets_current(&fact) &&
        state.loan_seed_seen && !store->failed &&
        function_param_flow_program_point_index_build(store, caller, &index);
    bool independent_source = false;
    bool source_lifetime_admitted = base_admitted && owner_walk &&
        return_loan != NULL && returned_loan_sources_admitted(store, index,
            view, return_loan, outward_effects, &independent_source);
    const ASTNode *boundary_source = state.escape_carrier != NULL
        ? state.escape_carrier
        : return_loan != NULL ? return_loan->call : NULL;
    uint32_t boundary_builtin = 0;
    bool write_destination = state.escape_site != NULL &&
        state.escape_site->type == AST_CALL &&
        ast_call_semantic_callee_builtin_kind(state.escape_site,
            &boundary_builtin) && boundary_builtin == BUILTIN_WRITE;
    bool inout_destination = false;
    if (state.escape_site != NULL &&
        state.escape_site->type == AST_ASSIGNMENT) {
        const ASTNode *root = ast_assignment_target(state.escape_site);
        while (root != NULL && (root->type == AST_MEMBER_ACCESS ||
                root->type == AST_ARRAY_ACCESS))
            root = root->type == AST_MEMBER_ACCESS
                ? ast_member_object(root) : ast_array_access_array(root);
        uint32_t binding = root != NULL
            ? semantic_param_publication_binding(ctx, root) : 0;
        for (size_t p = 0; !inout_destination && p <
                ast_func_param_count(caller); p++) {
            FuncParam *param = ast_func_param(caller, p);
            inout_destination = param != NULL &&
                param->mode == PARAM_MODE_MUT_REF && binding != 0 &&
                binding == ast_func_param_stable_id(param);
        }
    }
    bool destination_needs_owner = return_loan != NULL &&
        state.escape_site != NULL &&
        allowed_effects == SLOT_PARAM_SUMMARY_NONE &&
        (inout_destination ||
         (!independent_source &&
          (outward_effects & (SLOT_PARAM_SUMMARY_CALL_ESCAPE |
              SLOT_PARAM_SUMMARY_CHANNEL_ESCAPE)) != 0 &&
          (state.escape_site->type == AST_CHANNEL_SEND || write_destination ||
           escaped_loan_copy_boundary_repairable(ctx, view,
              state.escape_site, boundary_source, caller,
              return_loan != NULL ? return_loan->site : NULL))));
    /* Source lifetime and destination ownership are separate obligations.
     * A returned loan may still have a live source, yet an aggregate call,
     * inout assignment, or channel destination needs an independent cleanup
     * owner. Refuse only that exact repairable boundary so the landing owner
     * selects its existing copy cut. A static literal or an already checked
     * independent Clone can cross the destination without another copy. */
    bool sources_admitted = source_lifetime_admitted &&
        !destination_needs_owner;
    bool admitted = base_admitted &&
        (((outward_effects & ~allowed_effects) == 0 && !owner_walk) ||
         (return_loan != NULL && sources_admitted));
    for (size_t b = 0; admitted && carriers != NULL && b < fact.binding_count; b++) {
        if (fact.bindings[b].binding == 0 || fact.bindings[b].origins == NULL ||
            (fact.bindings[b].origins[0] & UINT64_C(1)) == 0) continue;
        if (carriers->count == SIZE_MAX / sizeof(*carriers->ids) ||
            carriers->count == SIZE_MAX / sizeof(*carriers->paths)) {
            admitted = false; break;
        }
        uint32_t *grown_ids = realloc(carriers->ids,
            (carriers->count + 1) * sizeof(*grown_ids));
        if (grown_ids == NULL) { admitted = false; break; }
        carriers->ids = grown_ids;
        FunctionParamFlowResultPath *grown_paths = realloc(carriers->paths,
            (carriers->count + 1) * sizeof(*grown_paths));
        if (grown_paths == NULL) { admitted = false; break; }
        carriers->paths = grown_paths;
        carriers->ids[carriers->count] = fact.bindings[b].binding;
        carriers->paths[carriers->count] = (FunctionParamFlowResultPath){0};
        (void)function_param_flow_backing_binding_path_current(store, caller,
            &fact, fact.bindings[b].binding, seed, seed_path,
            &carriers->paths[carriers->count]);
        carriers->count++;
    }
    for (size_t c = 0; admitted && carriers != NULL &&
            c < fact.claims->count; c++) {
        ASTNode *assignment = fact.claims->rows[c].node;
        if (assignment == NULL || assignment->type != AST_ASSIGNMENT ||
            ast_assignment_target(assignment) == NULL) continue;
        bool exact_owner_restore = loan_assignment_restores_owner_path(ctx,
            caller, assignment, restore_owner_id, owner_path);
        if (!exact_owner_restore) continue;
        bool carries = false;
        bool origin_current = function_param_flow_backing_value_origin_current(
            store, &fact, ast_assignment_value(assignment), &carries);
        if (!origin_current || !carries)
            continue;
        if (carriers->preserving_assignment_count ==
                SIZE_MAX / sizeof(*carriers->preserving_assignments)) {
            admitted = false;
            break;
        }
        const ASTNode **grown = realloc(carriers->preserving_assignments,
            (carriers->preserving_assignment_count + 1) * sizeof(*grown));
        if (grown == NULL) {
            admitted = false;
            break;
        }
        carriers->preserving_assignments = grown;
        carriers->preserving_assignments[
            carriers->preserving_assignment_count++] = assignment;
    }
    for (size_t n = 0; n < fact.node_count; n++) {
        free(fact.nodes[n].origins);
        free(fact.nodes[n].origin_path);
    }
    for (size_t b = 0; b < fact.binding_count; b++) {
        free(fact.bindings[b].origins);
        free(fact.bindings[b].destinations);
        free(fact.bindings[b].origin_path);
    }
    free(fact.nodes); free(fact.bindings); free(fact.pending_relations);
    return admitted;
}

bool function_param_flow_return_loan_admitted(SemanticContext *ctx,
    const SemanticParamPublicationView *view, const PendingRefCall *row, ASTNode **escape_site)
{
    if (escape_site == NULL) return false;
    *escape_site = row == NULL ? NULL : row->call;
    if (!semantic_param_publication_view_current(ctx, view) ||
        !semantic_param_publication_ref_call_current(ctx, row)) return false;
    bool registered = false;
    for (size_t c = 0; c < view->call_count; c++) if (&view->calls[c] == row) registered = true;
    SlotFunctionLookup lookup = {ctx, ctx->function_param_publications->program};
    bool dependent_clone = false;
    bool clone_fact_ready = registered &&
        function_param_flow_callee_returned_dependent_clone_current(&lookup,
            row->call, row->ordinal, &dependent_clone);
    if (!registered || !clone_fact_ready || dependent_clone)
        return false;
    if (semantic_loan_copy_landing_ends_loan(ctx, row->caller, row->call))
        return true;

    /* A current literal/static receipt owns process-lifetime backing, but it
     * does not bypass the caller graph's currency proof.  Let the sparse walk
     * validate every consumer and only relax its lifetime effect verdict. */
    unsigned allowed_effects =
        semantic_param_publication_value_has_static_string_backing(
            ctx, row->site)
        ? SLOT_PARAM_SUMMARY_RETURN_ESCAPE |
            SLOT_PARAM_SUMMARY_CALL_ESCAPE |
            SLOT_PARAM_SUMMARY_CHANNEL_ESCAPE
        : SLOT_PARAM_SUMMARY_NONE;

    /* A store selected in this analysis is already the exact copy boundary
     * for the returned loan.  Replay only those owned store copies here so
     * the call-result consumer does not also select Clone(call) in the same
     * round.  Unsupported stores remain visible and fail closed. */
    FunctionParamFlowLoanEscapes copied = {0};
    ASTNode *escape = NULL, *carrier = NULL;
    for (;;) {
        escape = carrier = NULL;
        if (sparse_loan_admitted(ctx, view, row->caller, row->call, 0, 0,
                row, allowed_effects,
                &escape, &carrier, &copied, NULL, NULL, NULL)) {
            *escape_site = escape;
            return true;
        }
        bool selected_store = carrier != NULL &&
            semantic_formal_store_landing_selects_value(
                ctx, escape, carrier);
        bool fresh = selected_store &&
            copied.count < sizeof(copied.at) / sizeof(copied.at[0]);
        for (size_t i = 0; fresh && i < copied.count; i++)
            fresh = copied.at[i] != carrier;
        if (!fresh) {
            *escape_site = escape != NULL ? escape : row->call;
            return false;
        }
        copied.at[copied.count++] = carrier;
    }
}

/* Records why the lent proof refused `call`'s loan, and shows it under
 * PGY_DEBUG_PIPELINE_STAGE. Returns false, the proof's verdict. */
static bool lent_proof_refused(ASTNode *caller, ASTNode *call,
    FunctionParamFlowLoanFailure *failure, FunctionParamFlowLoanStop stop, const FunctionParamFlowLoanEscapes *copies)
{
    static const char *const names[] = {"not_proved", "uncopyable_exit", "stays_once_copied", "chain_capped", "owner_changed"};
    if (failure != NULL) {
        failure->stop = stop;
        failure->escapes = stop == FUNCTION_PARAM_FLOW_LOAN_UNCOPYABLE_EXIT || stop == FUNCTION_PARAM_FLOW_LOAN_NOT_PROVED
            ? (FunctionParamFlowLoanEscapes){0} : *copies;
    }
    if (getenv("PGY_DEBUG_PIPELINE_STAGE") != NULL) {
        fprintf(stderr, "[semantic loan proof] routine=%s line=%d col=%d stop=%s copies=%zu\n",
            ast_declaration_name(caller) != NULL ? ast_declaration_name(caller) : "<none>",
            call->line, call->column, names[stop], copies->count);
    }
    return false;
}

bool function_param_flow_lent_argument_admitted(SemanticContext *ctx,
    ASTNode *caller, ASTNode *call, const ASTNode *owner_place,
    uint32_t owner, FunctionParamFlowLoanFailure *failure)
{
    SemanticParamPublicationView view;
    if (failure != NULL) *failure = (FunctionParamFlowLoanFailure){0};
    if (ctx == NULL || caller == NULL || call == NULL || owner == 0 ||
        !semantic_param_publication_admitted_view(ctx, &view)) return false;
    /* A loan of a local stays in the routine. One of a formal may be
     * returned when the formal's own summary lends it on in turn. */
    unsigned allowed = 0;
    for (size_t p = 0; p < ast_func_param_count(caller); p++) {
        FuncParam *param = ast_func_param(caller, p);
        if (param != NULL && ast_func_param_stable_id(param) == owner &&
            (param->mode == PARAM_MODE_DEFAULT || param->mode == PARAM_MODE_REF)) {
            unsigned outward_effects = SLOT_PARAM_SUMMARY_NONE;
            if (function_param_flow_formal_outward_effects_current(ctx->function_param_flow_summaries,
                    caller, p, &outward_effects))
                allowed = outward_effects & SLOT_PARAM_SUMMARY_RETURN_ESCAPE;
        }
    }
    FunctionParamFlowResultPath owner_path = {0};
    bool owner_path_current = owner_place != NULL &&
        function_param_flow_place_path_current(ctx, caller, owner_place,
            owner, &owner_path) && owner_path.present;
    /* A local result can be only a carrier of one current formal's backing.
     * When that formal is itself returned by this routine, forwarding the
     * carrier is the same loan, not a new local lifetime escaping. */
    size_t backing_formal = SIZE_MAX;
    if (allowed == 0 && owner_path_current && owner_path.count != 0 &&
        function_param_flow_value_backing_formal_current(ctx, caller,
            owner_place, &backing_formal)) {
        unsigned outward_effects = SLOT_PARAM_SUMMARY_NONE;
        if (function_param_flow_formal_outward_effects_current(ctx->function_param_flow_summaries,
                caller, backing_formal, &outward_effects))
            allowed = outward_effects & SLOT_PARAM_SUMMARY_RETURN_ESCAPE;
    }
    /* A next analysis would copy where the loan leaves and could then find
     * it leave at a next place, one per analysis. Each walk here reads the
     * copies before it as made instead, up to a fixed count; a store this
     * analysis selected stores a copy there, made by the store owner. */
    ASTNode *escape = NULL, *carrier = NULL;
    LoanCarriers carriers = {0};
    FunctionParamFlowLoanEscapes copied = {0}, ours = {0};
    FunctionParamFlowResultPath seed_path = {0};
    bool seed_path_current = false;
    if (call->type == AST_CALL && owner_place != NULL) {
        size_t selected = SIZE_MAX;
        for (size_t a = 0; a < ast_call_arg_count(call); a++) {
            if (ast_call_argument(call, a) != owner_place) continue;
            if (selected != SIZE_MAX) { selected = SIZE_MAX; break; }
            selected = a;
        }
        SlotFunctionLookup path_lookup = {ctx,
            ctx->function_param_publications->program};
        FunctionParamFlowSummaryStore *path_store =
            function_param_flow_store_get(&path_lookup);
        seed_path_current = selected != SIZE_MAX && path_store != NULL &&
            function_param_flow_call_result_path_current(path_store, call,
                selected, &seed_path) && seed_path.present;
    }
    while (!sparse_loan_admitted(ctx, &view, caller, call, 0, owner, NULL,
            allowed,
            &escape, &carrier, &copied,
            owner_path_current ? &owner_path : NULL,
            seed_path_current ? &seed_path : NULL, &carriers)) {
        loan_carriers_release(&carriers);
        /* The walk names the exact call through which the value left.  The
         * formal-store owner decides whether that call already lands it. */
        bool stored = carrier != NULL &&
            semantic_formal_store_landing_selects_value(ctx, escape, carrier);
        bool copies = stored || (carrier != NULL && semantic_loan_copy_landing_carrier_copies(ctx, carrier));
        bool next = copies && copied.count < sizeof(copied.at) / sizeof(copied.at[0]);
        for (size_t c = 0; next && c < copied.count; c++) next = copied.at[c] != carrier;
        if (next) {
            copied.at[copied.count++] = carrier;
            if (!stored) ours.at[ours.count++] = carrier;
            escape = carrier = NULL;
            continue;
        }
        /* The chain is kept only when the walks ran out of count; a place no
         * copy can stand at, or one a copy did not help, drops it. */
        bool capped = copies && copied.count == sizeof(copied.at) / sizeof(copied.at[0]);
        return lent_proof_refused(caller, call, failure,
            capped ? FUNCTION_PARAM_FLOW_LOAN_CHAIN_CAPPED : FUNCTION_PARAM_FLOW_LOAN_UNCOPYABLE_EXIT, &ours);
    }
    SlotFunctionLookup lookup = {ctx, ctx->function_param_publications->program};
    FunctionParamFlowSummaryStore *store = function_param_flow_store_get(&lookup);
    FunctionParamFlowProgramPointIndex *index;
    if (store == NULL || store->failed || !function_param_flow_program_point_index_build(store, caller, &index)) {
        loan_carriers_release(&carriers);
        return lent_proof_refused(caller, call, failure, FUNCTION_PARAM_FLOW_LOAN_NOT_PROVED, &ours);
    }
    FunctionParamFlowLoanSpan span = function_param_flow_loan_span(ctx, index->claims, call, carriers.ids, carriers.count,
        ast_func_body(caller));
    span.preserving_assignments = carriers.preserving_assignments;
    span.preserving_assignment_count = carriers.preserving_assignment_count;
    /* A local projection that is proved to carry exactly one formal's
     * backing is not a second owner.  Its permitted return is the formal's
     * own loan continuing through the exact result path, so judge it with
     * the same carrier rule used for locals reached after the call. */
    bool owner_is_formal_carrier = backing_formal != SIZE_MAX && allowed != 0 &&
        owner_path_current && owner_path.count != 0;
    bool unchanged = function_param_flow_loan_owner_unchanged(store,
        index->claims, caller, owner, owner_place, NULL, true, false,
        owner_is_formal_carrier, &span);
    /* The loan shares the owner's storage, so a change through a local the
     * loan reached changes the owner. A local of a String, an Option of one
     * or a struct of such fields holds none of it, and a local Array literal
     * that holds parts of the loan has a descriptor of its own: a push or set
     * on it changes nothing it holds. */
    for (size_t k = 0; unchanged && k < carriers.count; k++) {
        bool holds = true, literal = false;
        for (size_t c = 0; c < index->claims->count; c++) {
            const FunctionParamFlowIndexClaim *row = &index->claims->rows[c];
            if (row->id != carriers.ids[k] || row->node == NULL || row->node->type != AST_LET_DECL) continue;
            SemanticPublishedValue value = semantic_param_publication_value(ctx, ast_let_initializer(row->node));
            holds = !value.ok || value.meta || !semantic_ownership_type_holds_no_container(value.type, ctx);
            literal = ast_let_initializer(row->node) != NULL && ast_let_initializer(row->node)->type == AST_ARRAY_LITERAL;
            break;
        }
        unchanged = !holds || function_param_flow_loan_owner_unchanged(store,
            index->claims, caller, carriers.ids[k], NULL,
            carriers.paths[k].present ? &carriers.paths[k] : NULL,
            true, literal, true, &span);
    }
    loan_carriers_release(&carriers);
    function_param_flow_loan_span_release(&span);
    /* The loan stays only once the copies the walks read as made are made.
     * When its owner still changes with them, they are kept too: the move
     * owner makes them only where no copy can stand where the loan is made,
     * and the next analysis judges the owner with every copy in place. */
    if (!unchanged)
        return lent_proof_refused(caller, call, failure, FUNCTION_PARAM_FLOW_LOAN_OWNER_CHANGED, &ours);
    if (copied.count != 0)
        return lent_proof_refused(caller, call, failure, FUNCTION_PARAM_FLOW_LOAN_STAYS_ONCE_COPIED, &ours);
    return true;
}

bool function_param_flow_call_result_stays(SemanticContext *ctx, ASTNode *caller, ASTNode *call)
{
    SemanticParamPublicationView view;
    ASTNode *escape = NULL;
    return ctx != NULL && caller != NULL && call != NULL &&
        semantic_param_publication_admitted_view(ctx, &view) &&
        sparse_loan_admitted(ctx, &view, caller, call, 0, 0, NULL, 0,
            &escape,
            NULL, NULL, NULL, NULL, NULL);
}

bool function_param_flow_call_result_returns_current(
    SemanticContext *ctx, ASTNode *caller, ASTNode *call)
{
    SemanticParamPublicationView view;
    ASTNode *escape = NULL;
    if (ctx == NULL || caller == NULL || call == NULL ||
        !semantic_param_publication_admitted_view(ctx, &view))
        return false;
    if (sparse_loan_admitted(ctx, &view, caller, call, 0, 0, NULL, 0,
            &escape, NULL, NULL, NULL, NULL, NULL))
        return false;
    escape = NULL;
    return sparse_loan_admitted(ctx, &view, caller, call, 0, 0, NULL,
            SLOT_PARAM_SUMMARY_RETURN_ESCAPE,
            &escape,
            NULL, NULL, NULL, NULL, NULL) &&
        escape != NULL && escape->type == AST_RETURN;
}

bool function_param_flow_read_payload_no_escape(SemanticContext *ctx,
    const SemanticParamPublicationView *view, const PendingReadPayloadLoan *row, ASTNode **escape_site)
{
    if (escape_site == NULL) return false;
    *escape_site = row == NULL ? NULL : (ASTNode *)row->call;
    uint32_t owner = 0;
    if (!semantic_param_publication_view_current(ctx, view) ||
        !semantic_param_publication_read_payload_loan_current(ctx, row, &owner)) return false;
    bool registered = false;
    for (size_t c = 0; c < view->read_loan_count; c++) if (&view->read_loans[c] == row) registered = true;
    return registered && sparse_loan_admitted(ctx, view, (ASTNode *)row->caller,
        (ASTNode *)row->call, owner, 0, NULL, 0,
        escape_site, NULL, NULL, NULL, NULL, NULL);
}
