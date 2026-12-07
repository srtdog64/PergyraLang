#include "type_checker_ownership_param_summary_shared.h"

void loan_carriers_release(LoanCarriers *carriers)
{
    if (carriers == NULL) return;
    free(carriers->ids);
    free(carriers->paths);
    free(carriers->preserving_assignments);
    *carriers = (LoanCarriers){0};
}

bool loan_assignment_restores_owner_path(SemanticContext *ctx,
    ASTNode *caller, const ASTNode *assignment, uint32_t owner,
    const FunctionParamFlowResultPath *owner_path)
{
    if (ctx == NULL || caller == NULL || assignment == NULL ||
        assignment->type != AST_ASSIGNMENT || owner == 0 ||
        owner_path == NULL || !owner_path->present)
        return false;
    FunctionParamFlowResultPath target_path = {0};
    if (!function_param_flow_place_path_current(ctx, caller,
            ast_assignment_target(assignment), owner, &target_path) ||
        !target_path.present || target_path.count != owner_path->count)
        return false;
    for (size_t i = 0; i < target_path.count; i++)
        if (target_path.fields[i] != owner_path->fields[i]) return false;
    return true;
}

/* A returned loan of this routine's own ref formal is already represented by
 * that formal's exact outward facet. Keep the formal as the diagnostic owner
 * for an unrepairable channel transfer instead of emitting a second refusal
 * at the inner getter call. A local owner has no such formal fact and must
 * still be refused at the getter boundary. */
static bool returned_loan_channel_escape_owned_by_formal_current(
    SemanticContext *ctx, ASTNode *caller, const ASTNode *loan_site,
    const ASTNode *escape)
{
    if (ctx == NULL || caller == NULL || loan_site == NULL ||
        escape == NULL || escape->type != AST_CHANNEL_SEND ||
        ctx->function_param_flow_summaries == NULL)
        return false;
    size_t formal = SIZE_MAX;
    bool backing = function_param_flow_value_backing_formal_current(ctx,
        caller, loan_site, &formal);
    if (!backing) {
        const ASTNode *root = loan_site;
        while (root != NULL && (root->type == AST_MEMBER_ACCESS ||
                root->type == AST_ARRAY_ACCESS))
            root = root->type == AST_MEMBER_ACCESS
                ? ast_member_object(root) : ast_array_access_array(root);
        uint32_t binding = root != NULL
            ? semantic_param_publication_binding(ctx, root) : 0;
        for (size_t p = 0; p < ast_func_param_count(caller); p++) {
            FuncParam *candidate = ast_func_param(caller, p);
            if (candidate != NULL && candidate->mode == PARAM_MODE_REF &&
                binding != 0 && binding == ast_func_param_stable_id(candidate)) {
                formal = p;
                backing = true;
                break;
            }
        }
    }
    if (!backing || formal >= ast_func_param_count(caller))
        return false;
    FuncParam *parameter = ast_func_param(caller, formal);
    unsigned effects = SLOT_PARAM_SUMMARY_NONE;
    bool current = formal_escape_effects_fail_closed(
        ctx->function_param_flow_summaries, caller, formal, &effects);
    return parameter != NULL && parameter->mode == PARAM_MODE_REF && current &&
        (effects & SLOT_PARAM_SUMMARY_CHANNEL_ESCAPE) != 0;
}

/* A copy can end a returned loan only when the boundary can take ownership of
 * that copy. A `ref` formal is still a borrow; if it is the exact escape site,
 * cloning the inner result would merely hide the caller-to-callee provenance
 * while leaving the copy without a cleanup owner. */
bool escaped_loan_copy_boundary_repairable(SemanticContext *ctx,
    const SemanticParamPublicationView *view, const ASTNode *escape,
    const ASTNode *source, ASTNode *caller, const ASTNode *loan_site)
{
    if (ctx == NULL || view == NULL || escape == NULL || source == NULL)
        return true;
    if (escape->type == AST_CHANNEL_SEND)
        return false;
    if (escape->type != AST_CALL)
        return true;
    uint32_t builtin = 0;
    if (ast_call_semantic_callee_builtin_kind(escape, &builtin) &&
        builtin == BUILTIN_WRITE) {
        size_t backing_formal = SIZE_MAX;
        /* Writing a compiler-owned local copy transfers that copy into the
         * Slot. A loan still backed by one of this routine's ref formals does
         * not grant teardown authority for a hidden Slot payload, and remains
         * a borrow refusal. */
        bool formal_backed = caller != NULL && loan_site != NULL &&
            function_param_flow_value_backing_formal_current(ctx, caller,
                loan_site, &backing_formal);
        const ASTNode *root = loan_site;
        while (root != NULL && (root->type == AST_MEMBER_ACCESS ||
                root->type == AST_ARRAY_ACCESS))
            root = root->type == AST_MEMBER_ACCESS
                ? ast_member_object(root) : ast_array_access_array(root);
        uint32_t binding = root != NULL
            ? semantic_param_publication_binding(ctx, root) : 0;
        for (size_t p = 0; !formal_backed && caller != NULL &&
                p < ast_func_param_count(caller); p++) {
            FuncParam *param = ast_func_param(caller, p);
            formal_backed = param != NULL && param->mode == PARAM_MODE_REF &&
                binding != 0 &&
                binding == ast_func_param_stable_id(param);
        }
        return caller != NULL && loan_site != NULL && !formal_backed &&
            semantic_loan_copy_landing_carrier_copies(ctx, source);
    }
    for (size_t actual = 0; actual < ast_call_arg_count(escape); actual++) {
        if (ast_call_argument(escape, actual) != source)
            continue;
        ASTNode *callee = semantic_param_publication_direct_callee(ctx,
            (ASTNode *)escape);
        if (callee == NULL &&
            ast_call_semantic_callee_declared_callable(escape) &&
            ast_call_semantic_callee_value_binding_id(escape) == 0) {
            PendingRoutine *published = publication_routine(
                ctx->function_param_publications,
                ast_call_semantic_callee_decl_id(escape));
            if (published != NULL &&
                semantic_param_publication_routine_inputs_current(
                    ctx, published->decl, false))
                callee = published->decl;
        }
        size_t formal = SIZE_MAX;
        bool mapped = semantic_param_publication_formal_for_actual(ctx,
            (ASTNode *)escape, actual, &formal);
        if (callee == NULL || !mapped || formal >= ast_func_param_count(callee))
            return false;
        FuncParam *parameter = ast_func_param(callee, formal);
        if (parameter == NULL)
            return false;
        /* A bodyful ref boundary is still analyzable: the copy-cut owner can
         * follow its returned-loan facts to the exact constructor or element
         * that must be copied.  Only an opaque ref boundary is unrepairable. */
        if (parameter->mode == PARAM_MODE_REF)
            return ast_func_body(callee) != NULL;
        if (parameter->mode == PARAM_MODE_OWN)
            return true;
        if (parameter->mode != PARAM_MODE_DEFAULT)
            return false;
        /* Default aggregate values transfer their complete descriptor at an
         * opaque call boundary.  Their borrowed element can therefore be
         * copied at the inner construction cut.  Scalar String defaults do
         * not establish that ownership transfer and remain fail-closed. */
        SemanticPublishedValue value =
            semantic_param_publication_value(ctx, source);
        return value.ok && !value.meta &&
            semantic_default_aggregate_value(ctx, value.type);
    }
    for (size_t i = 0; i < view->call_count; i++) {
        const PendingRefCall *boundary = &view->calls[i];
        size_t formal = SIZE_MAX;
        if (boundary->call != escape || boundary->site != source)
            continue;
        if (!semantic_param_publication_ref_call_diagnostic_current(ctx,
                boundary, &formal) || boundary->callee == NULL ||
            formal >= ast_func_param_count(boundary->callee))
            return false;
        FuncParam *parameter = ast_func_param(boundary->callee, formal);
        if (parameter == NULL)
            return false;
        if (parameter->mode == PARAM_MODE_REF)
            return ast_func_body(boundary->callee) != NULL;
        if (parameter->mode == PARAM_MODE_OWN)
            return true;
        if (parameter->mode != PARAM_MODE_DEFAULT)
            return false;
        SemanticPublishedValue value =
            semantic_param_publication_value(ctx, source);
        return value.ok && !value.meta &&
            semantic_default_aggregate_value(ctx, value.type);
    }
    return true;
}

/* A generic formal moved into a returned Array (`return [value]`) takes the
 * argument's storage at each call, so the call's concrete type decides the
 * obligation (2026-11-16 user decision on generic formals): a copy-only
 * value, a String, and a struct, tuple, collection or payload enum move or
 * are copied by the move owner; the caller's own type parameter passes the
 * move on to the caller's callers. A channel, completion handle, runtime or
 * resource handle, view, subject or object is no plain value an Array may
 * hold, so that call is refused. */
static void
check_generic_element_move_actuals(SemanticContext *ctx,
    const SemanticParamPublicationView *view)
{
    for (size_t b = 0; b < view->body_call_count; b++) {
        const PendingBodyCall *edge = &view->body_calls[b];
        const PendingRoutine *callee = &view->routines[edge->callee_index];
        bool generic_formal = false;
        for (size_t p = 0; p < callee->count && !generic_formal; p++)
            generic_formal = callee->types[p] != NULL
                && callee->types[p]->kind == TYPE_KIND_GENERIC;
        if (!generic_formal || ast_func_body(callee->decl) == NULL)
            continue;
        for (size_t a = 0; a < ast_call_arg_count(edge->call); a++) {
            size_t formal = 0;
            if (!semantic_param_publication_formal_for_actual(ctx, edge->call,
                    a, &formal) || formal >= callee->count) {
                semantic_error(ctx, edge->call,
                    "Generic element move check requires a current call argument fact");
                return;
            }
            FuncParam *param = ast_func_param(callee->decl, formal);
            if (param == NULL || param->mode != PARAM_MODE_DEFAULT
                || callee->types[formal] == NULL
                || callee->types[formal]->kind != TYPE_KIND_GENERIC
                || !semantic_array_storage_default_formal_element_result_current(
                    ctx, callee->decl, ast_func_param_stable_id(param)))
                continue;
            ASTNode *argument = ast_call_argument(edge->call, a);
            SemanticPublishedValue value =
                semantic_param_publication_value(ctx, argument);
            const Type *type = value.ok && !value.meta ? value.type : NULL;
            /* The caller's own type parameter carries the obligation on: the
             * caller's formal moves in turn and its callers decide. */
            bool plain = type != NULL
                && (type->kind == TYPE_KIND_GENERIC
                    || semantic_classify_ownership_type(type, ctx)
                        == OWNERSHIP_TYPE_COPY_ONLY
                    || type_equals(type, TYPE_STRING)
                    || semantic_default_aggregate_value(ctx, type))
                && !type_is_constructed_named(type, "Channel")
                && !type_is_future_like(type)
                && !type_is_resource_handle(type)
                && !type_is_single_owner_runtime_handle(type)
                && !type_is_read_view(type) && !type_is_write_view(type);
            if (plain)
                continue;
            semantic_error_with_hints(ctx, PGY_CODE_SEM_BORROW_ESCAPE,
                PGY_CAUSE_BORROW_ESCAPE, PGY_FIX_USE_MOVE_OR_RETAIN_BINDING,
                argument,
                "'%s' cannot take a '%s' as parameter '%s': it moves the argument into the Array it returns, and an Array holds no channel, handle, view, subject or object by value",
                ast_declaration_name(callee->decl) != NULL
                    ? ast_declaration_name(callee->decl) : "<callee>",
                type_name_or_unknown(type), param->name);
        }
    }
}

bool semantic_consume_param_publication(SemanticContext *ctx, const SemanticParamPublicationView *view)
{
    if (!semantic_param_publication_view_current(ctx, view) ||
        ctx->function_param_publications == NULL ||
        !ctx->function_param_publications->flow_summaries_prepared)
        return false;
    /* Backing frames are complete here and escape diagnostics have not yet
     * consumed them.  The named String owner may therefore select an exact
     * copy boundary without recreating the flow provenance. */
    if (!semantic_indexed_string_named_call_prepare(ctx))
        return false;
    ASTNode *previous_decl = ctx->current_function_decl;
    uint32_t previous_body = ctx->current_function_body_summary;
    bool previous_tracking = ctx->tracking_function_effects;
    const char *previous_module = ctx->current_module_path;
    ctx->tracking_function_effects = true;
    for (size_t r = 0; r < view->routine_count; r++) {
        const PendingRoutine *row = &view->routines[r];
        if (ast_func_body(row->decl) == NULL) continue;
        ctx->current_function_decl = row->decl;
        ctx->current_module_path = row->module;
        ctx->current_function_body_summary = type_function_body_summary(row->function_type);
        semantic_check_param_summary_escapes(row->decl, row->count, row->types,
            row->function_type, ctx, row->normal_exit_closed);
        type_function_set_body_summary(row->function_type, ctx->current_function_body_summary);
    }
    check_generic_element_move_actuals(ctx, view);
    /* MAY is the sole delayed derived bit. Final parameter facts seed it;
     * registered exact call edges propagate it without rechecking bodies. */
    bool changed;
    size_t rounds = 0;
    do {
        changed = false;
        for (size_t b = 0; b < view->body_call_count; b++) {
            const PendingBodyCall *edge = &view->body_calls[b];
            const PendingRoutine *caller = &view->routines[edge->caller_index];
            const PendingRoutine *callee = &view->routines[edge->callee_index];
            uint32_t before = type_function_body_summary(caller->function_type);
            if ((type_function_body_summary(callee->function_type) & BODY_SUMMARY_MAY_ESCAPE_REF) != 0 &&
                (before & BODY_SUMMARY_MAY_ESCAPE_REF) == 0) {
                type_function_set_body_summary(caller->function_type, before | BODY_SUMMARY_MAY_ESCAPE_REF);
                changed = true;
            }
        }
        rounds++;
    } while (changed && rounds <= view->routine_count);
    if (changed) semantic_error(ctx, view->program, "Final MAY body summary closure did not converge");
    for (size_t c = 0; c < view->default_borrow_call_count; c++) {
        const PendingBorrowedDefaultCall *row =
            &view->default_borrow_calls[c];
        size_t formal = 0;
        if (!semantic_param_publication_default_borrow_call_current(
                ctx, row, &formal)) {
            semantic_error(ctx, row->call,
                "Default aggregate borrow identity is incomplete or stale");
            continue;
        }
        ctx->current_function_decl = row->caller;
        ctx->current_module_path = row->module;
        const PendingRoutine *callee = publication_routine(
            ctx->function_param_publications, row->callee_id);
        /* An aggregate result would make the caller treat borrowed backing as
         * owned. String getters are narrower: the existing String backing and
         * landing owners retain the field provenance and select any required
         * copy. Keep aggregate-return lending fail-closed here. */
        bool string_getter = callee != NULL &&
            type_equals(callee->return_type, TYPE_STRING) &&
            semantic_default_aggregate_formal_lends(
                ctx, row->callee, formal);
        bool admitted = string_getter ||
            (!semantic_default_aggregate_formal_moves(
                 ctx, row->callee, formal) &&
             !semantic_default_aggregate_formal_borrow_handoff(
                 ctx, row->callee, formal));
        if (!admitted)
            semantic_validate_borrowed_escape(
                row->site, row->site, ctx, (Type *)row->type,
                row->borrowed, OWNERSHIP_CONSUMER_HELPER_CALL, NULL,
                row->destination, NULL, false, "default", row->fix);
    }
    for (size_t c = 0; c < view->call_count; c++) {
        const PendingRefCall *row = &view->calls[c];
        size_t formal = 0;
        if (!semantic_param_publication_ref_call_diagnostic_current(ctx, row, &formal)) {
            semantic_error(ctx, row->call, "Ref call diagnostic identity is incomplete or stale");
            continue;
        }
        ctx->current_function_decl = row->caller;
        ctx->current_module_path = row->module;
        const PendingRoutine *callee = publication_routine(ctx->function_param_publications, row->callee_id);
        bool string_loan = type_equals(row->type, TYPE_STRING);
        bool aggregate_loan = !type_is_read_view(row->type) &&
            ast_func_body(row->callee) != NULL && callee != NULL &&
            callee->decl == row->callee &&
            semantic_classify_ownership_type(row->type, ctx) ==
                OWNERSHIP_TYPE_BORROW_TRACKED;
        bool exact_loan = string_loan || aggregate_loan;
        unsigned mask = SLOT_PARAM_SUMMARY_NONE;
        if (exact_loan) {
            if (!formal_escape_effects_fail_closed(
                    ctx->function_param_flow_summaries, row->callee, formal,
                    &mask)) {
                semantic_error(ctx, row->call,
                    "Ref call diagnostic requires current outward flow facts");
                continue;
            }
        } else {
            mask = semantic_callable_param_escape_summary(
                row->callee, formal, ctx);
        }
        /* A routine with a body hands a borrowed input back, if at all, as a
         * loan of it, which this caller proves (results lend `ref` inputs). */
        bool loan = exact_loan;
        bool retaining = loan
            ? ast_func_body(row->callee) == NULL
                || ((semantic_param_summary_has_call_escape(mask) || semantic_param_summary_has_channel_escape(mask))
                    && !semantic_param_publication_value_has_static_string_backing(ctx, row->site))
            : semantic_param_summary_has_any_escape(mask);
        if (type_is_read_view(row->type)) {
            semantic_validate_ref_view_payload_escape(row->call, row->site, ctx,
                row->callee, formal, row->borrowed, OWNERSHIP_CONSUMER_HELPER_CALL, row->destination, row->fix);
            continue;
        }
        ASTNode *loan_escape = NULL;
        bool return_escape = semantic_param_summary_has_return_escape(mask);
        bool return_admitted = !return_escape ||
            function_param_flow_return_loan_admitted(ctx, view, row, &loan_escape);
        bool escaped_loan = loan && !retaining && return_escape &&
            !return_admitted;
        /* The next analysis copies the refused loan where it is made
         * (2026-10-22_ref_call_loan_copied_where_made). */
        bool boundary_repairable = !escaped_loan ||
            escaped_loan_copy_boundary_repairable(ctx, view, loan_escape,
                row->call, row->caller, row->site);
        bool formal_owned_channel_escape = escaped_loan &&
            returned_loan_channel_escape_owned_by_formal_current(ctx,
                row->caller, row->site, loan_escape);
        bool escape_reported = false;
        if (escaped_loan && !formal_owned_channel_escape &&
            (boundary_repairable || !retaining)) {
            ASTNode *diagnostic_site = loan_escape != NULL &&
                (loan_escape->type == AST_RETURN ||
                 loan_escape->type == AST_CHANNEL_SEND)
                ? loan_escape : row->call;
            escape_reported = semantic_validate_borrowed_escape(
                diagnostic_site,
                row->site, ctx, row->type, row->borrowed,
                OWNERSHIP_CONSUMER_HELPER_CALL, NULL, row->destination, NULL,
                true, NULL, row->fix);
        }
        if (escaped_loan && boundary_repairable && escape_reported) {
            FunctionParamFlowLoanEscapes copies = {0};
            bool selected = function_param_flow_ref_call_copy_cut_current(
                ctx, row->call, row->ordinal, &copies);
            for (size_t i = 0; selected && i < copies.count; i++)
                selected = semantic_loan_copy_landing_select_carrier(
                    ctx, copies.at[i]);
            if (!selected)
                selected = semantic_loan_copy_landing_select(ctx, row->call);
            if (!selected)
                semantic_error(ctx, row->call,
                    "Loan copy landing selection could not be recorded");
        }
        if (retaining)
            semantic_validate_borrowed_escape(row->site->line != 0 ? row->site : row->call,
                row->site, ctx, row->type, row->borrowed,
                OWNERSHIP_CONSUMER_HELPER_CALL, NULL, row->destination, NULL, true, NULL, row->fix);
    }
    for (size_t c = 0; c < view->read_loan_count; c++) {
        const PendingReadPayloadLoan *row = &view->read_loans[c];
        ctx->current_function_decl = (ASTNode *)row->caller;
        ctx->current_module_path = row->module;
        ASTNode *escape = NULL;
        if (!function_param_flow_read_payload_no_escape(ctx, view, row, &escape))
            semantic_report_read_payload_escape(escape != NULL ? escape : (ASTNode *)row->call,
                (ASTNode *)row->call, ctx, row->result_type);
    }
    ctx->current_function_decl = previous_decl;
    ctx->current_function_body_summary = previous_body;
    ctx->tracking_function_effects = previous_tracking;
    ctx->current_module_path = previous_module;
    return !ctx->has_error;
}
