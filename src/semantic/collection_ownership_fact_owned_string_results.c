#include "collection_ownership_fact_result_shared.h"

static bool
collection_owned_string_expression_ready(ASTNode *body,
                                         const ASTNode *expression,
                                         SemanticContext *ctx,
                                         const OwnedStringExpressionVisit *parent,
                                         PublishedOwnedStringResult *receipt)
{
    ASTNode *decl;
    uint32_t binding_id;

    if (body == NULL || expression == NULL)
        return false;
    for (const OwnedStringExpressionVisit *visit = parent;
            visit != NULL; visit = visit->parent)
        if (visit->expression == expression)
            return false;
    OwnedStringExpressionVisit visit = {expression, parent};
    if (expression->type == AST_IDENTIFIER) {
        binding_id = ast_identifier_binding_syntax_id(expression);
        decl = collection_direct_let_for_binding(body, binding_id);
        bool assigned = false, returned = false, declaration_seen = false;
        /* This receipt intentionally admits only a straight-line replacement
         * chain.  Every replacement must itself have an owned-result receipt,
         * so an initial literal is never mistaken for heap-owned storage.
         * Statements before the binding declaration cannot define or replace
         * that binding and are outside this value's program-point lifetime.
         * Control-dependent reaching definitions after the declaration still
         * need their own value fact and remain fail-closed here. */
        for (size_t i = 0; i < ast_block_statement_count(body); i++) {
            ASTNode *stmt = ast_block_statement(body, i);
            if (stmt == NULL)
                return false;
            if (!declaration_seen) {
                if (stmt != decl)
                    continue;
                declaration_seen = true;
                continue;
            }
            /* A statement that also keeps the String (a field, an alias, a
             * constructor or a retaining call) leaves it owned twice. */
            if (collection_owned_string_statement_retains(stmt, binding_id, ctx, 0)) {
                receipt->return_retained = true;
                return false;
            }
            if (stmt->type == AST_ASSIGNMENT) {
                ASTNode *target = ast_assignment_target(stmt);
                if (target != NULL && target->type == AST_IDENTIFIER
                    && ast_identifier_binding_syntax_id(target) == binding_id) {
                    if (returned || !collection_owned_string_expression_ready(
                            body, ast_assignment_value(stmt), ctx,
                            &visit, receipt))
                        return false;
                    assigned = true;
                }
            } else if (stmt->type == AST_RETURN) {
                ASTNode *value = ast_return_value(stmt);
                if (value == NULL || value->type != AST_IDENTIFIER
                    || ast_identifier_binding_syntax_id(value) != binding_id
                    || returned)
                    return false;
                returned = true;
            } else if (stmt->type != AST_LET_DECL
                       && stmt->type != AST_CALL
                       && stmt->type != AST_DEFER_STMT) {
                return false;
            }
        }
        if (decl == NULL || !declaration_seen || !returned)
            return false;
        if (assigned)
            return true;
        return !ast_let_is_mutable(decl)
            && collection_owned_string_expression_ready(
                body, ast_let_initializer(decl), ctx, &visit, receipt);
    }
    if (expression->type != AST_CALL && expression->type != AST_BINARY)
        return false;
    bool binary_concat = expression->type == AST_BINARY;
    bool option_payload = !binary_concat
        && semantic_indexed_string_option_unwrap_candidate(ctx, expression);
    bool source_current = binary_concat
        ? semantic_indexed_string_independent_result(expression, ctx)
        : collection_owned_string_source_current(
            expression, ctx, NULL,
            option_payload ? &(IndexedStringResultInputs){0} : NULL);
    bool source_candidate = !binary_concat && !source_current
        && !option_payload
        && collection_owned_string_user_call_candidate(expression, ctx);
    if (!source_current && !source_candidate)
        return false;
    if (source_candidate)
        receipt->source_validation_pending = true;
    for (size_t p = 0; p < receipt->source_count; p++)
        if (receipt->sources[p].value.node == expression)
            return (receipt->sources[p].inputs != NULL) == option_payload;
    if (receipt->source_count == SIZE_MAX / sizeof(*receipt->sources)) return false;
    PublishedOwnedStringSource *sources = realloc(receipt->sources,
        (receipt->source_count + 1) * sizeof(*sources));
    if (sources == NULL) return false;
    receipt->sources = sources;
    IndexedStringResultInputs *inputs = option_payload
        ? calloc(1, sizeof(*inputs)) : NULL;
    if (option_payload && inputs == NULL) return false;
    sources[receipt->source_count++] = (PublishedOwnedStringSource){
        .value = {expression, ast_node_stable_id(expression), expression->type,
            ast_identifier_binding_syntax_id(expression), TYPE_STRING, 0, 0},
        .inputs = inputs};
    return true;
}

static bool
collection_owned_string_static_returns_select(
    SemanticContext *ctx, const PublishedOwnedStringResult *receipt)
{
    size_t selected = 0;
    if (receipt == NULL || !receipt->static_return_normalization
        || receipt->static_return_count == 0 || receipt->syntax == NULL)
        return false;
    for (size_t i = 0; i < receipt->syntax->count; i++) {
        const FunctionParamFlowIndexClaim *claim = &receipt->syntax->rows[i];
        if (claim->shape != AST_RETURN || claim->node == NULL
            || claim->node->type != AST_RETURN)
            continue;
        ASTNode *value = ast_return_value(claim->node);
        if (value == NULL || value->type != AST_STRING)
            continue;
        if (!semantic_loan_copy_landing_select_string(ctx, value))
            return false;
        selected++;
    }
    return selected == receipt->static_return_count;
}

bool
semantic_collection_owned_string_results_prepare(SemanticContext *ctx)
{
    FunctionParamPublicationStore *store = ctx != NULL
        ? ctx->function_param_publications : NULL;
    if (store == NULL || store->pending || !store->inputs_ready
        || !store->finalized || !store->flow_summaries_prepared)
        return false;
    bool progressed;
    do {
        progressed = false;
        for (size_t i = 0; i < store->node_capacity; i++) {
            PublishedNode *row = &store->nodes[i];
            PublishedOwnedStringResult *receipt = row->owned_string_result;
            if (receipt == NULL || (!receipt->static_return_normalization
                    && !receipt->source_validation_pending))
                continue;
            if (!collection_owned_string_receipt_shape_current(
                    row->node, ctx, receipt)) {
                semantic_error_with_hints(ctx, PGY_CODE_SEM_BORROW_ESCAPE,
                    PGY_CAUSE_BORROW_ESCAPE,
                    PGY_FIX_CHANGE_REF_TO_OWN_OR_STOP_ESCAPE,
                    row->node,
                    "An owned String result candidate lost its current syntax receipt");
                return false;
            }
            bool source_unproven = false;
            bool needs_option_inputs = false;
            for (size_t s = 0; s < receipt->source_count; s++)
                if (receipt->sources[s].inputs != NULL)
                    needs_option_inputs = true;
            if (needs_option_inputs) {
                FunctionParamFlowSummaryStore *flow =
                    function_param_flow_store_get(
                        &(SlotFunctionLookup){ctx, ctx->program_root});
                FunctionParamFlowProgramPointIndex *index = NULL;
                if (flow == NULL || flow->failed || flow->solving
                    || flow->validating_current
                    || !function_param_flow_program_point_index_build(
                        flow, (ASTNode *)row->node, &index) || index == NULL
                    || index->function_decl != row->node
                    || index->function_id != row->id)
                    source_unproven = true;
            }
            for (size_t s = 0;
                    !source_unproven && s < receipt->source_count; s++) {
                PublishedOwnedStringSource *source = &receipt->sources[s];
                if (source->inputs == NULL)
                    continue;
                uint32_t source_id = UINT32_MAX;
                if ((!source->inputs->prepared
                        && !semantic_indexed_string_result_source_prepare(
                            ctx, source->value.node, &source_id,
                            source->inputs))
                    || (source->inputs->prepared
                        && !semantic_indexed_string_result_source_current(
                            ctx, source->value.node, &source_id,
                            source->inputs))
                    || source_id != 0)
                    source_unproven = true;
            }
            OwnedStringResultVisit visit = {row->node, NULL};
            for (size_t s = 0;
                    !source_unproven && s < receipt->source_count; s++) {
                PublishedOwnedStringSource *source = &receipt->sources[s];
                bool source_current = collection_owned_string_source_current(
                    source->value.node, ctx, &visit, source->inputs);
                /* A callee that returns only literals hands back static
                 * storage: like a literal branch, its result is copied where
                 * it is returned, and the next round proves the copy. */
                if (!source_current && source->inputs == NULL
                    && source->value.node != NULL
                    && source->value.node->type == AST_CALL
                    && collection_owned_string_callee_static_only(source->value.node, ctx))
                    source_current = semantic_loan_copy_landing_select_string(
                        ctx, source->value.node);
                if (!source_current)
                    source_unproven = true;
            }
            if (source_unproven)
                continue;
            if (receipt->static_return_count != 0
                && !collection_owned_string_static_returns_select(
                    ctx, receipt)) {
                semantic_error_with_hints(ctx, PGY_CODE_SEM_BORROW_ESCAPE,
                    PGY_CAUSE_BORROW_ESCAPE,
                    PGY_FIX_CHANGE_REF_TO_OWN_OR_STOP_ESCAPE,
                    row->node,
                    "Owned String return normalization lost an exact static branch");
                return false;
            }
            PendingRoutine *routine = publication_routine(store, row->id);
            if (routine == NULL || routine->decl != row->node
                || routine->id != row->id || routine->function_type == NULL
                || routine->return_type != TYPE_STRING
                || !type_equals(
                    type_function_return_type(routine->function_type),
                    TYPE_STRING)) {
                semantic_error_with_hints(ctx, PGY_CODE_SEM_BORROW_ESCAPE,
                    PGY_CAUSE_BORROW_ESCAPE,
                    PGY_FIX_CHANGE_REF_TO_OWN_OR_STOP_ESCAPE,
                    row->node,
                    "Owned String result normalization lost its routine identity");
                return false;
            }
            /* Static branches and not-yet-visited user callees are both
             * candidates, not ownership facts.  Only this post-flow pass can
             * retire those conditions and publish the routine summary. */
            receipt->static_return_count = 0;
            receipt->static_return_normalization = false;
            receipt->source_validation_pending = false;
            type_function_set_body_summary(routine->function_type,
                type_function_body_summary(routine->function_type)
                    | BODY_SUMMARY_RETURNS_OWNED_STRING);
            progressed = true;
        }
    } while (progressed);

    /* Preserve the one distinction a deferred caller needs before receipts
     * are retired: a closed candidate cycle has no independently proved base
     * and must remain refused, while a missing/non-owned leaf may still be
     * copied by the ordinary String-store owner. */
    for (size_t i = 0; i < store->node_capacity; i++) {
        PublishedNode *row = &store->nodes[i];
        PublishedOwnedStringResult *receipt = row->owned_string_result;
        if (receipt != NULL && (receipt->static_return_normalization
                || receipt->source_validation_pending))
            row->owned_string_result_cycle_withdrawn =
                collection_owned_string_result_closed_cycle(
                    row->node, ctx, NULL);
    }
    for (size_t i = 0; i < store->node_capacity; i++) {
        PublishedNode *row = &store->nodes[i];
        PublishedOwnedStringResult *receipt = row->owned_string_result;
        if (receipt != NULL && (receipt->static_return_normalization
                || receipt->source_validation_pending)) {
            /* The record-time line says a candidate was published; this
             * one says no source proof retired it. */
            if (getenv("PGY_DEBUG_OWNED_STRING_RESULTS") != NULL) {
                const char *name = ast_declaration_name(row->node);
                fprintf(stderr,
                    "[owned String result] routine=%s id=%u withdrawn=1 cycle=%d\n",
                    name != NULL ? name : "<none>", row->id,
                    row->owned_string_result_cycle_withdrawn ? 1 : 0);
            }
            collection_owned_string_receipt_destroy(receipt);
            row->owned_string_result = NULL;
        }
    }
    for (size_t i = 0; i < store->node_capacity; i++) {
        PublishedNode *row = &store->nodes[i];
        if (row->owned_string_result != NULL
            && !collection_owned_string_receipt_current(
                row->node, ctx, NULL)) {
            semantic_error_with_hints(ctx, PGY_CODE_SEM_BORROW_ESCAPE,
                PGY_CAUSE_BORROW_ESCAPE,
                PGY_FIX_CHANGE_REF_TO_OWN_OR_STOP_ESCAPE,
                row->node,
                "An owned String result summary was withdrawn after flow preparation");
            return false;
        }
    }
    return true;
}

/* The callee of `call` was examined and its result is not an owned
 * allocation: every return is a literal, or a returned local is also kept
 * elsewhere. An unexamined or merely unproved result is not disproved. */
bool
semantic_collection_owned_string_result_disproved(const ASTNode *call,
    SemanticContext *ctx)
{
    const ASTNode *callee = call != NULL && call->type == AST_CALL ? ast_call_callee(call) : NULL;
    const char *name = callee != NULL && callee->type == AST_IDENTIFIER
        ? ast_identifier_name(callee) : NULL;
    ASTNode *decl = name != NULL && ast_call_semantic_callee_decl_id(call) != 0
        ? semantic_find_callable_decl_by_name(ctx, name) : NULL;
    PublishedNode *row = decl != NULL && ctx->function_param_publications != NULL
        && ast_node_stable_id(decl) == ast_call_semantic_callee_decl_id(call)
        ? publication_node(ctx->function_param_publications, decl, false) : NULL;
    return row != NULL && row->node == decl && row->owned_string_result_examined
        && (row->owned_string_result_static_only || row->owned_string_result_return_retained);
}

bool
semantic_collection_owned_string_call_result(
    const ASTNode *expression,
    SemanticContext *ctx,
    uint32_t *producer_syntax_id_out)
{
    if (producer_syntax_id_out != NULL)
        *producer_syntax_id_out = 0;
    if (expression == NULL || expression->type != AST_CALL)
        return false;
    if (semantic_indexed_string_independent_result(expression, ctx)) {
        uint32_t source = ast_node_stable_id(expression);
        if (source == 0)
            return false;
        if (producer_syntax_id_out != NULL)
            *producer_syntax_id_out = source;
        return true;
    }
    return collection_callable_type_returns_owned_string_at(
        expression, ctx, producer_syntax_id_out, NULL);
}

static bool
collection_owned_string_static_return_record(OwnedStringReturnScan *scan,
                                             ASTNode *value)
{
    (void)value;
    if (scan->static_count == SIZE_MAX) {
        scan->count_overflow = true;
        return false;
    }
    scan->static_count++;
    return true;
}

static bool
collection_owned_string_returns_ready(ASTNode *node, ASTNode *function_body,
                                      SemanticContext *ctx,
                                      OwnedStringReturnScan *scan,
                                      PublishedOwnedStringResult *receipt)
{
    if (node == NULL)
        return true;
    /* The stable-identity AST is an owned tree. Use the semantic termination
     * contract for the admitted traversal instead of imposing an unrelated
     * nesting limit on this one fact producer. Expression replacement chains
     * have their own exact cycle check above. */
    if (!semantic_termination_contract_tick(ctx, node))
        return false;
    if (node->type == AST_RETURN) {
        ASTNode *value = ast_return_value(node);
        scan->saw_return = true;
        if (value != NULL && value->type == AST_STRING)
            return collection_owned_string_static_return_record(scan, value);
        if (!collection_owned_string_expression_ready(
                function_body, value, ctx, NULL, receipt))
            return false;
        scan->saw_owned = true;
        return true;
    }
    if (node->type == AST_BLOCK) {
        for (size_t i = 0; i < ast_block_statement_count(node); i++) {
            ASTNode *stmt = ast_block_statement(node, i);
            if (stmt == NULL || !collection_owned_string_returns_ready(
                    stmt, function_body, ctx, scan, receipt)) {
                return false;
            }
        }
        return true;
    }
    if (node->type == AST_IF_STMT) {
        return collection_owned_string_returns_ready(
                   ast_if_then_branch(node), function_body, ctx,
                   scan, receipt)
            && collection_owned_string_returns_ready(
                   ast_if_else_branch(node), function_body, ctx,
                   scan, receipt);
    }
    if (node->type == AST_WHILE_LOOP) {
        return collection_owned_string_returns_ready(
            ast_while_body(node), function_body, ctx,
            scan, receipt);
    }
    if (node->type == AST_FOR_LOOP) {
        return collection_owned_string_returns_ready(
            ast_for_body(node), function_body, ctx,
            scan, receipt);
    }
    /* Lambda bodies are not enclosing-function returns. Other control owners
     * remain unadmitted until their return facts are explicitly supported. */
    return node->type == AST_LET_DECL || node->type == AST_CALL
        || node->type == AST_ASSIGNMENT || node->type == AST_DEFER_STMT;
}

void
semantic_collection_record_owned_string_result_summary(
    ASTNode *function_decl,
    SemanticContext *ctx)
{
    OwnedStringReturnScan scan = {0};
    bool published = false;
    if (function_decl == NULL || function_decl->type != AST_FUNC_DECL || ctx == NULL ||
        ctx->function_param_publications == NULL) return;
    if (!publication_generation_ready(ctx) || !ctx->tracking_function_effects || !type_equals(ctx->current_return, TYPE_STRING) ||
        !ctx->function_param_publications->pending) return;
    PublishedNode *row = publication_node(
        ctx->function_param_publications, function_decl, true);
    if (row == NULL) {
        semantic_error(ctx, function_decl,
            "Owned String result examination row allocation failed");
        return;
    }
    collection_owned_string_receipt_destroy(row->owned_string_result);
    row->owned_string_result = NULL;
    row->owned_string_result_examined = false;
    row->owned_string_result_cycle_withdrawn = false;
    PublishedOwnedStringResult *receipt = calloc(1, sizeof(*receipt));
    if (receipt == NULL) {
        semantic_error(ctx, function_decl,
            "Owned String result receipt allocation failed");
        row->owned_string_result_examined = true;
        return;
    }
    ASTNode *body = ast_func_body(function_decl);
    bool returns_ready = body != NULL && body->type == AST_BLOCK
        && collection_owned_string_returns_ready(
            body, body, ctx, &scan, receipt);
    if (scan.count_overflow) {
        semantic_error(ctx, function_decl,
            "Owned String return normalization count overflowed");
    } else if (returns_ready && scan.saw_return && scan.saw_owned &&
        receipt->source_count != 0 && ast_node_stable_id(body) != 0 &&
        function_param_flow_syntax_claims_snapshot(ctx, &receipt->syntax, body)) {
        receipt->body = body; receipt->body_id = ast_node_stable_id(body);
        receipt->sealed_source_count = receipt->source_count;
        bool needs_source_proof = false;
        for (size_t s = 0; s < receipt->source_count; s++)
            if (receipt->sources[s].inputs != NULL)
                needs_source_proof = true;
        receipt->static_return_count = scan.static_count;
        receipt->static_return_normalization =
            scan.static_count != 0 || needs_source_proof;
        row = publication_node(ctx->function_param_publications, function_decl, true);
        if (row == NULL) {
            collection_owned_string_receipt_destroy(receipt);
            return;
        }
        row->owned_string_result = receipt;
        /* A mixed static/owned result remains only a candidate until the
         * flow owner proves every non-static source independent. The finalizer
         * then selects exact literal branches for Clone. A borrowed Option
         * payload withdraws this candidate and keeps the caller's conservative
         * copy path; it is never promoted to an owned result. */
        if (!receipt->static_return_normalization
            && !receipt->source_validation_pending)
            semantic_record_body_summary(
                ctx, BODY_SUMMARY_RETURNS_OWNED_STRING);
        published = true;
        receipt = NULL;
    }
    row = publication_node(ctx->function_param_publications, function_decl, false);
    if (row == NULL || row->node != function_decl
        || row->id != ast_node_stable_id(function_decl)) {
        semantic_error(ctx, function_decl,
            "Owned String result examination lost its routine identity");
    } else {
        row->owned_string_result_examined = true;
        row->owned_string_result_static_only = returns_ready && scan.saw_return
            && !scan.saw_owned && scan.static_count != 0;
        row->owned_string_result_return_retained =
            receipt != NULL && receipt->return_retained;
    }
    if (getenv("PGY_DEBUG_OWNED_STRING_RESULTS") != NULL
        && type_equals(ctx->current_return, TYPE_STRING)) {
        const char *name = ast_declaration_name(function_decl);
        fprintf(stderr,
            "[owned String result] routine=%s id=%u returns_ready=%d saw_return=%d saw_owned=%d sources=%zu static=%zu published=%d errors=%zu\n",
            name != NULL ? name : "<none>",
            ast_node_stable_id(function_decl), returns_ready ? 1 : 0,
            scan.saw_return ? 1 : 0, scan.saw_owned ? 1 : 0,
            receipt != NULL ? receipt->source_count
                : published && row != NULL && row->owned_string_result != NULL
                    ? row->owned_string_result->source_count : 0,
            scan.static_count, published ? 1 : 0,
            ctx->diagnostic_count);
    }
    collection_owned_string_receipt_destroy(receipt);
}
