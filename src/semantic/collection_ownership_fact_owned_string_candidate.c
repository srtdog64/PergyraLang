#include "collection_ownership_fact_result_shared.h"

/* Source zero from the Option proof says no Some payload borrows an input or
 * an Array<String> element; it does not say the payload is allocated. A
 * literal, a formal, a field read or a call that hands back its argument
 * leaves storage that another owner keeps or that is static. Each payload
 * must itself be an owned allocation. */
static bool collection_owned_string_option_payloads_owned(SemanticContext *ctx,
    const IndexedStringResultInputs *inputs, const OwnedStringResultVisit *parent)
{
    size_t count = 0, owned = 0;
    if (!semantic_indexed_string_result_inputs_option_return_count(inputs, &count))
        return false;
    for (size_t r = 0; r < count; r++) {
        const ASTNode *payload = NULL;
        if (!semantic_indexed_string_result_inputs_option_payload_at(inputs, r, &payload))
            return false;
        if (payload == NULL)
            continue;
        if ((payload->type != AST_CALL && payload->type != AST_BINARY)
            || !collection_owned_string_source_current(payload, ctx, parent, NULL))
            return false;
        owned++;
    }
    return owned != 0;
}

bool collection_owned_string_source_current(const ASTNode *expression,
    SemanticContext *ctx, const OwnedStringResultVisit *parent,
    IndexedStringResultInputs *inputs)
{
    /* String `+` is lowered to StringConcat and owns fresh storage.  Keep the
     * same typed publication proof used by ordinary expression consumers;
     * treating it as an unproved call result would lose the producer exactly
     * when a caller returns the value beside a live Array<String>. */
    if (expression != NULL && expression->type == AST_BINARY)
        return inputs == NULL
            && semantic_indexed_string_independent_result(expression, ctx);
    PublishedNode *row = NULL;
    if (!collection_owned_string_call_fact_current(expression, ctx, &row))
        return false;
    if (inputs != NULL) {
        if (!semantic_indexed_string_option_unwrap_candidate(ctx, expression))
            return false;
        if (!semantic_param_publication_inputs_ready(ctx))
            return ctx->function_param_publications->pending
                && collection_owned_string_inputs_empty(inputs);
        uint32_t source = UINT32_MAX;
        return semantic_indexed_string_result_source_current(
                ctx, expression, &source, inputs)
            && source == 0
            && collection_owned_string_option_payloads_owned(ctx, inputs, parent);
    }
    if (row->kind_present && row->builtin == BUILTIN_TEXT_BUILDER_FINISH)
        return semantic_param_publication_checked_finish_independent(
            ctx, expression);
    if (semantic_indexed_string_independent_result(expression, ctx)) return true;
    /* A flow source of zero says the result borrows no Array<String> element;
     * it does not say the result is allocated. A callee that hands back its
     * argument, a literal or a field read returns storage another owner
     * keeps, so only the callee's own owned-result receipt proves a user
     * call result below. */
    bool result_lane = false;
    for (size_t a = 0; a < ast_call_arg_count(expression); a++)
        if (semantic_param_publication_result_lane_argument(
                ctx, expression, a))
            result_lane = true;
    if (result_lane
        && function_param_flow_result_lane_string_owned_current(
            ctx, expression))
        return true;
    return collection_callable_type_returns_owned_string_at(
        expression, ctx, NULL, parent);
}

bool
collection_owned_string_user_call_candidate(
    const ASTNode *call, SemanticContext *ctx)
{
    PublishedNode *value = NULL;
    if (!collection_owned_string_call_fact_current(call, ctx, &value)
        || value == NULL || ast_call_compiler_builtin(call))
        return false;
    ASTNode *callee = ast_call_callee(call);
    const char *name = callee != NULL && callee->type == AST_IDENTIFIER
        ? ast_identifier_name(callee) : NULL;
    uint32_t producer = ast_call_semantic_callee_decl_id(call);
    ASTNode *decl = name == NULL
        ? NULL : semantic_find_callable_decl_by_name(ctx, name);
    Symbol *symbol = name == NULL ? NULL : scope_lookup(ctx->scope, name);
    return producer != 0 && decl != NULL && decl->type == AST_FUNC_DECL
        && ast_func_body(decl) != NULL
        && ast_node_stable_id(decl) == producer && symbol != NULL
        && symbol->kind == SYMBOL_FUNCTION
        && symbol->decl_syntax_id == producer && symbol->type != NULL
        && symbol->type->kind == TYPE_KIND_FUNCTION
        && type_equals(type_function_return_type(symbol->type), TYPE_STRING);
}

bool
collection_owned_string_receipt_shape_current(
    const ASTNode *decl, SemanticContext *ctx,
    const PublishedOwnedStringResult *receipt)
{
    PublishedNode *row = publication_node(ctx->function_param_publications, decl, false);
    if (row == NULL || row->node != decl || row->id != ast_node_stable_id(decl) ||
        receipt == NULL || row->owned_string_result != receipt
        || row->owned_string_result_cycle_withdrawn ||
        receipt->body == NULL || receipt->body != ast_func_body(decl) ||
        receipt->body_id == 0 || receipt->body_id != ast_node_stable_id(receipt->body) ||
        receipt->source_count == 0 || receipt->source_count != receipt->sealed_source_count ||
        receipt->sources == NULL || receipt->syntax == NULL ||
        !semantic_param_publication_routine_inputs_current(ctx, decl, true) ||
        !function_param_flow_syntax_claims_current(ctx, receipt->syntax)) return false;
    return true;
}

bool
semantic_collection_owned_string_result_cycle_withdrawn_current(
    const ASTNode *expression, SemanticContext *ctx)
{
    const Type *result_type = NULL;
    ASTNode *decl = expression != NULL && expression->type == AST_CALL
        ? semantic_param_publication_declared_result(
            ctx, expression, &result_type) : NULL;
    PublishedNode *row = decl != NULL && ctx != NULL
        && ctx->function_param_publications != NULL
        ? publication_node(ctx->function_param_publications, decl, false)
        : NULL;
    uint32_t producer = expression != NULL && expression->type == AST_CALL
        ? ast_call_semantic_callee_decl_id(expression) : 0;
    return type_equals(result_type, TYPE_STRING)
        && collection_owned_string_user_call_candidate(expression, ctx)
        && producer != 0 && decl != NULL
        && ast_node_stable_id(decl) == producer
        && row != NULL && row->node == decl && row->id == producer
        && row->owned_string_result_examined
        && row->owned_string_result_cycle_withdrawn
        && row->owned_string_result == NULL;
}

bool
collection_owned_string_result_closed_cycle(
    const ASTNode *decl, SemanticContext *ctx,
    const OwnedStringResultVisit *parent)
{
    for (const OwnedStringResultVisit *visit = parent;
            visit != NULL; visit = visit->parent)
        if (visit->decl == decl)
            return true;
    PublishedNode *row = decl != NULL && ctx != NULL
        && ctx->function_param_publications != NULL
        ? publication_node(ctx->function_param_publications, decl, false)
        : NULL;
    PublishedOwnedStringResult *receipt = row != NULL
        ? row->owned_string_result : NULL;
    if (row == NULL || row->node != decl
        || row->id != ast_node_stable_id(decl)
        || receipt == NULL || receipt->source_count == 0)
        return false;
    OwnedStringResultVisit visit = {decl, parent};
    for (size_t s = 0; s < receipt->source_count; s++) {
        const ASTNode *source_call = receipt->sources[s].value.node;
        const Type *result_type = NULL;
        ASTNode *source_decl = source_call != NULL
            && source_call->type == AST_CALL
            ? semantic_param_publication_declared_result(
                ctx, source_call, &result_type) : NULL;
        PublishedNode *source_row = source_decl != NULL
            ? publication_node(
                ctx->function_param_publications, source_decl, false)
            : NULL;
        if (!type_equals(result_type, TYPE_STRING)
            || source_row == NULL || source_row->node != source_decl
            || source_row->id != ast_node_stable_id(source_decl)
            || source_row->owned_string_result == NULL
            || !collection_owned_string_result_closed_cycle(
                source_decl, ctx, &visit))
            return false;
    }
    return true;
}

bool
semantic_collection_owned_string_result_candidate(
    const ASTNode *expression,
    SemanticContext *ctx,
    uint32_t *producer_syntax_id_out)
{
    if (producer_syntax_id_out != NULL)
        *producer_syntax_id_out = 0;
    FunctionParamPublicationStore *store = ctx != NULL
        ? ctx->function_param_publications : NULL;
    if (expression == NULL || expression->type != AST_CALL || store == NULL
        || !store->pending || store->inputs_ready) {
        return false;
    }
    if (!collection_owned_string_user_call_candidate(expression, ctx)) {
        return false;
    }
    ASTNode *callee = ast_call_callee(expression);
    const char *name = callee != NULL && callee->type == AST_IDENTIFIER
        ? ast_identifier_name(callee) : NULL;
    uint32_t producer = ast_call_semantic_callee_decl_id(expression);
    ASTNode *decl = name == NULL
        ? NULL : semantic_find_callable_decl_by_name(ctx, name);
    PublishedNode *routine = decl == NULL
        ? NULL : publication_node(store, decl, false);
    PublishedOwnedStringResult *receipt = routine == NULL
        ? NULL : routine->owned_string_result;
    /* A call can precede its callee's body in source order.  The exact call
     * and callee identities are enough to defer the consumer, but never to
     * publish ownership.  After the callee has been examined, a missing
     * receipt returns to the ordinary copy/refusal path. */
    if (routine == NULL || !routine->owned_string_result_examined) {
        if (producer_syntax_id_out != NULL)
            *producer_syntax_id_out = producer;
        return true;
    }
    if (routine->node != decl || routine->id != producer || receipt == NULL
        || (!receipt->static_return_normalization
            && !receipt->source_validation_pending)
        || receipt->source_count == 0
        || receipt->source_count != receipt->sealed_source_count
        || receipt->sources == NULL || receipt->syntax == NULL
        || receipt->body == NULL || receipt->body != ast_func_body(decl)
        || receipt->body_id == 0
        || receipt->body_id != ast_node_stable_id(receipt->body)
        || !semantic_param_publication_routine_inputs_current(ctx, decl, true)
        || !function_param_flow_syntax_claims_current(ctx, receipt->syntax)) {
        return false;
    }
    for (size_t s = 0; s < receipt->source_count; s++) {
        const PublishedCallArgument *source = &receipt->sources[s].value;
        PublishedNode *published = publication_node(store, source->node, false);
        if (source->node == NULL || source->node->type != AST_CALL
            || source->shape != AST_CALL || source->id == 0
            || source->id != ast_node_stable_id(source->node)
            || source->type != TYPE_STRING || published == NULL
            || published->node != source->node || published->id != source->id
            || !publication_call_ready(ctx, published) || !published->value_present
            || published->meta || published->value_type != TYPE_STRING
            || published->value_shape != AST_CALL)
            return false;
    }
    if (producer_syntax_id_out != NULL)
        *producer_syntax_id_out = producer;
    return true;
}

bool
semantic_collection_owned_string_result_flow_demands_prepare(
    SemanticContext *ctx)
{
    FunctionParamPublicationStore *store = ctx != NULL
        ? ctx->function_param_publications : NULL;
    bool debug_phase = getenv("PGY_DEBUG_SEMANTIC_PHASE_TIMING") != NULL;
    if (store == NULL || store->pending || !store->inputs_ready
        || store->finalized || store->flow_summaries_prepared) {
        if (debug_phase)
            fprintf(stderr,
                "[semantic timing] owned_result_flow_demands stop=store_state store=%d pending=%d inputs=%d finalized=%d prepared=%d error=%d\n",
                store != NULL ? 1 : 0,
                store != NULL && store->pending ? 1 : 0,
                store != NULL && store->inputs_ready ? 1 : 0,
                store != NULL && store->finalized ? 1 : 0,
                store != NULL && store->flow_summaries_prepared ? 1 : 0,
                ctx != NULL && ctx->has_error ? 1 : 0);
        return false;
    }
    SlotFunctionLookup lookup = {ctx, ctx->program_root};
    for (size_t i = 0; i < store->node_capacity; i++) {
        PublishedOwnedStringResult *receipt = store->nodes[i].owned_string_result;
        if (receipt == NULL || !receipt->source_validation_pending)
            continue;
        for (size_t s = 0; s < receipt->source_count; s++) {
            ASTNode *call = receipt->sources[s].value.node;
            if (!collection_owned_string_user_call_candidate(call, ctx))
                continue;
            ASTNode *callee_expr = ast_call_callee(call);
            const char *name = callee_expr != NULL
                    && callee_expr->type == AST_IDENTIFIER
                ? ast_identifier_name(callee_expr) : NULL;
            uint32_t callee_id = ast_call_semantic_callee_decl_id(call);
            ASTNode *callee = name == NULL
                ? NULL : semantic_find_callable_decl_by_name(ctx, name);
            PublishedNode *callee_row = callee == NULL
                ? NULL : publication_node(store, callee, false);
            if (callee == NULL || callee_id == 0
                || ast_node_stable_id(callee) != callee_id
                || callee_row == NULL || callee_row->node != callee
                || callee_row->id != callee_id) {
                if (debug_phase)
                    fprintf(stderr,
                        "[semantic timing] owned_result_flow_demands stop=callee_identity receipt=%zu source=%zu call=%u callee=%u error=%d\n",
                        i, s, ast_node_stable_id(call), callee_id,
                        ctx->has_error ? 1 : 0);
                return false;
            }
            /* Composition through another exact receipt is settled by the
             * result finalizer. A leaf without that receipt is owned only
             * through an explicit allocator result lane, whose verdict reads
             * the callee's parameter-flow rows; an identity function hands
             * back storage it does not own. Materialize those rows now;
             * finalization only consumes their sealed current verdict. */
            if (callee_row->owned_string_result != NULL)
                continue;
            FunctionParamFlowSummaryStore *flow =
                function_param_flow_store_get(&lookup);
            if (flow == NULL || flow->failed) {
                if (debug_phase)
                    fprintf(stderr,
                        "[semantic timing] owned_result_flow_demands stop=flow_store receipt=%zu source=%zu call=%u flow=%d failed=%d error=%d\n",
                        i, s, ast_node_stable_id(call), flow != NULL ? 1 : 0,
                        flow != NULL && flow->failed ? 1 : 0,
                        ctx->has_error ? 1 : 0);
                return false;
            }
            uint32_t ignored_source = UINT32_MAX;
            (void)function_param_flow_string_result_source_prepare(
                ctx, call, &ignored_source);
            if (ctx->has_error || flow->failed) {
                if (debug_phase)
                    fprintf(stderr,
                        "[semantic timing] owned_result_flow_demands stop=source_prepare receipt=%zu source=%zu call=%u ignored=%u failed=%d error=%d\n",
                        i, s, ast_node_stable_id(call), ignored_source,
                        flow->failed ? 1 : 0, ctx->has_error ? 1 : 0);
                return false;
            }
        }
    }
    return true;
}

bool collection_owned_string_receipt_current(const ASTNode *decl, SemanticContext *ctx,
    const OwnedStringResultVisit *parent)
{
    for (const OwnedStringResultVisit *visit = parent; visit != NULL; visit = visit->parent)
        if (visit->decl == decl) return false;
    PublishedNode *row = publication_node(ctx->function_param_publications, decl, false);
    PublishedOwnedStringResult *receipt = row == NULL ? NULL : row->owned_string_result;
    if (!collection_owned_string_receipt_shape_current(decl, ctx, receipt)
        || receipt->static_return_normalization
        || receipt->source_validation_pending
        || receipt->static_return_count != 0)
        return false;
    OwnedStringResultVisit visit = {decl, parent};
    for (size_t p = 0; p < receipt->source_count; p++) {
        PublishedOwnedStringSource *owned_source = &receipt->sources[p];
        const PublishedCallArgument *source = &owned_source->value;
        bool admitted_shape = source->node != NULL &&
            ((source->shape == AST_CALL && source->node->type == AST_CALL) ||
             (source->shape == AST_BINARY && source->node->type == AST_BINARY &&
              owned_source->inputs == NULL));
        if (!admitted_shape || source->id == 0 ||
            source->id != ast_node_stable_id(source->node) ||
            source->type != TYPE_STRING ||
            source->binding != ast_identifier_binding_syntax_id(source->node) ||
            !collection_owned_string_source_current(
                source->node, ctx, &visit, owned_source->inputs)) {
            return false;
        }
    }
    return true;
}

bool
collection_callable_type_returns_owned_string_at(const ASTNode *call,
    SemanticContext *ctx, uint32_t *producer_id_out, const OwnedStringResultVisit *parent)
{
    if (producer_id_out != NULL) *producer_id_out = 0;
    if (ctx == NULL || !publication_generation_ready(ctx) ||
        (!ctx->function_param_publications->pending && !ctx->function_param_publications->inputs_ready)) return false;
    ASTNode *callee = call == NULL ? NULL : ast_call_callee(call);
    const char *name = callee != NULL && callee->type == AST_IDENTIFIER ? ast_identifier_name(callee) : NULL;
    uint32_t producer = call == NULL ? 0 : ast_call_semantic_callee_decl_id(call);
    ASTNode *decl = name == NULL ? NULL : semantic_find_callable_decl_by_name(ctx, name);
    Symbol *symbol = name == NULL ? NULL : scope_lookup(ctx->scope, name);
    PublishedNode *value = publication_node(ctx->function_param_publications, call, false);
    if (producer == 0 || decl == NULL || decl->type != AST_FUNC_DECL || ast_node_stable_id(decl) != producer ||
        symbol == NULL || symbol->kind != SYMBOL_FUNCTION || symbol->decl_syntax_id != producer ||
        symbol->type == NULL || symbol->type->kind != TYPE_KIND_FUNCTION ||
        !type_function_has_body_summary(symbol->type) ||
        !type_equals(type_function_return_type(symbol->type), TYPE_STRING) ||
        (type_function_body_summary(symbol->type) & BODY_SUMMARY_RETURNS_OWNED_STRING) == 0 ||
        value == NULL || value->node != call || value->id != ast_node_stable_id(call) ||
        !publication_call_ready(ctx, value) || !value->value_present || value->meta ||
        value->value_type != TYPE_STRING || !value->string_value || value->value_shape != AST_CALL) {
        return false;
    }
    for (size_t p = 0; p < value->argument_count; p++) {
        const PublishedCallArgument *arg = &value->arguments[p];
        PublishedNode *actual = publication_node(ctx->function_param_publications, arg->node, false);
        if (actual == NULL || actual->node != arg->node || actual->id != arg->id ||
            !actual->value_present || actual->meta || actual->value_type == NULL ||
            actual->value_type == TYPE_UNKNOWN || actual->value_type != arg->type ||
            actual->value_shape != arg->shape || (arg->shape == AST_IDENTIFIER && actual->binding_id != arg->binding) ||
            (arg->shape == AST_CALL && !publication_call_ready(ctx, actual))) {
            return false;
        }
    }
    if (!collection_owned_string_receipt_current(decl, ctx, parent)) {
        return false;
    }
    if (producer_id_out != NULL) *producer_id_out = producer;
    return true;
}

void collection_owned_string_receipt_destroy(PublishedOwnedStringResult *receipt)
{
    if (receipt == NULL) return;
    for (size_t i = 0; i < receipt->source_count; i++) {
        if (receipt->sources[i].inputs == NULL) continue;
        semantic_indexed_string_result_inputs_destroy(receipt->sources[i].inputs);
        free(receipt->sources[i].inputs);
    }
    function_param_flow_claims_destroy(receipt->syntax);
    free(receipt->sources);
    free(receipt);
}

bool
collection_owned_string_callee_static_only(const ASTNode *call, SemanticContext *ctx)
{
    const ASTNode *callee = ast_call_callee(call);
    const char *name = callee != NULL && callee->type == AST_IDENTIFIER
        ? ast_identifier_name(callee) : NULL;
    ASTNode *decl = name != NULL && ast_call_semantic_callee_decl_id(call) != 0
        ? semantic_find_callable_decl_by_name(ctx, name) : NULL;
    PublishedNode *row = decl != NULL
        && ast_node_stable_id(decl) == ast_call_semantic_callee_decl_id(call)
        ? publication_node(ctx->function_param_publications, decl, false) : NULL;
    return row != NULL && row->node == decl && row->owned_string_result_examined
        && row->owned_string_result_static_only;
}

static bool
collection_owned_string_names_binding(const ASTNode *node, uint32_t binding_id)
{
    return node != NULL && node->type == AST_IDENTIFIER
        && ast_identifier_binding_syntax_id(node) == binding_id;
}

/* A user routine keeps an argument only through an own or inout formal; a
 * constructor keeps every field; a builtin keeps what its retention summary
 * does not borrow for the call. */
static bool
collection_owned_string_call_keeps_argument(const ASTNode *call, size_t ordinal,
    SemanticContext *ctx)
{
    const ASTNode *callee = ast_call_callee(call);
    const char *name = callee != NULL && callee->type == AST_IDENTIFIER
        ? ast_identifier_name(callee) : NULL;
    if (ast_call_semantic_callee_decl_id(call) != 0
        && ast_call_semantic_callee_declared_callable(call)) {
        ASTNode *decl = name != NULL ? semantic_find_callable_decl_by_name(ctx, name) : NULL;
        FuncParam *formal = decl != NULL && decl->type == AST_FUNC_DECL
            && ast_node_stable_id(decl) == ast_call_semantic_callee_decl_id(call)
            ? ast_func_param(decl, ordinal) : NULL;
        return formal == NULL || formal->mode == PARAM_MODE_OWN
            || formal->mode == PARAM_MODE_MUT_REF;
    }
    uint32_t builtin = 0;
    PgyRegionRetentionKind retention = PGY_REGION_RETENTION_UNKNOWN;
    bool known = ast_call_semantic_callee_builtin_kind(call, &builtin)
            && builtin != BUILTIN_NOT_BUILTIN
        ? semantic_region_retention_summary_for_builtin(builtin, ordinal, &retention)
        : ast_call_semantic_callee_is_stdlib(call)
            && semantic_region_retention_summary_for_stdlib(call, ordinal, &retention);
    return !known || retention != PGY_REGION_RETENTION_BORROWED_FOR_CALL;
}

/* `node` (a statement or an expression in one) stores the String bound to
 * `binding_id` somewhere that outlives the read: an assignment of it to
 * another place, an alias let, an Array literal element, or a call argument
 * the callee does not merely borrow (a constructor field, ArrayPush). */
bool
collection_owned_string_statement_retains(const ASTNode *node,
    uint32_t binding_id, SemanticContext *ctx, int depth)
{
    if (node == NULL || binding_id == 0)
        return false;
    if (depth > 64)
        return true;
    switch (node->type) {
    case AST_ASSIGNMENT: {
        const ASTNode *target = ast_assignment_target(node);
        const ASTNode *value = ast_assignment_value(node);
        if (collection_owned_string_names_binding(value, binding_id)
            && !collection_owned_string_names_binding(target, binding_id))
            return true;
        return collection_owned_string_statement_retains(value, binding_id, ctx, depth + 1);
    }
    case AST_LET_DECL:
        return collection_owned_string_names_binding(ast_let_initializer(node), binding_id)
            || collection_owned_string_statement_retains(ast_let_initializer(node),
                binding_id, ctx, depth + 1);
    case AST_ARRAY_LITERAL:
        for (size_t i = 0; i < ast_array_literal_count(node); i++)
            if (collection_owned_string_names_binding(ast_array_literal_element(node, i), binding_id)
                || collection_owned_string_statement_retains(ast_array_literal_element(node, i),
                    binding_id, ctx, depth + 1))
                return true;
        return false;
    case AST_CALL:
        for (size_t i = 0; i < ast_call_arg_count(node); i++) {
            const ASTNode *argument = ast_call_argument(node, i);
            if (collection_owned_string_names_binding(argument, binding_id)
                && collection_owned_string_call_keeps_argument(node, i, ctx))
                return true;
            if (collection_owned_string_statement_retains(argument, binding_id, ctx, depth + 1))
                return true;
        }
        return false;
    case AST_BINARY:
        return collection_owned_string_statement_retains(ast_binary_left(node), binding_id, ctx, depth + 1)
            || collection_owned_string_statement_retains(ast_binary_right(node), binding_id, ctx, depth + 1);
    default:
        return false;
    }
}
