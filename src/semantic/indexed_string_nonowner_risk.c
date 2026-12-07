#include "indexed_string_nonowner_risk_shared.h"

/* UNKNOWN is never a source or a cleanup policy. This receipt only removes
 * one exact empty local from an otherwise independent risk inventory. */
bool nonowner_id(const ASTNode *node, uint32_t id)
{ return node != NULL && id != 0 && ast_node_stable_id(node) == id; }

bool nonowner_array_type(const Type *type)
{
    return type_is_constructed_named(type, "Array") &&
        type_equals(type_get_constructed_arg(type, 0), TYPE_STRING);
}

bool nonowner_birth_syntax(const IndexedStringNonownerRisk *risk)
{
    /* `var` grants permission, not evidence of a replacement. The sealed
     * nonowner_history rejects every write/escape that invalidates this birth. */
    if (risk == NULL || !nonowner_id(risk->caller, risk->caller_id) ||
        risk->caller->type != AST_FUNC_DECL ||
        !nonowner_id(ast_func_body(risk->caller), risk->body_id) ||
        !nonowner_id(risk->definition, risk->binding_id) ||
        risk->definition->type != AST_LET_DECL ||
        ast_let_is_alias(risk->definition) ||
        risk->binding_name == NULL || ast_let_name(risk->definition) == NULL ||
        strcmp(risk->binding_name, ast_let_name(risk->definition)) != 0 ||
        ast_let_initializer(risk->definition) != risk->initializer ||
        !nonowner_id(risk->initializer, risk->initializer_id) ||
        risk->initializer->type != AST_ARRAY_LITERAL ||
        ast_array_literal_count(risk->initializer) != 0 ||
        risk->array_type == NULL) return false;
    return true;
}

bool nonowner_birth_current(SemanticContext *ctx,
    const IndexedStringNonownerRisk *risk)
{
    if (ctx == NULL || ctx->has_error || !nonowner_birth_syntax(risk) ||
        !publication_generation_ready(ctx) ||
        !nonowner_array_type(risk->array_type)) return false;
    FunctionParamPublicationStore *store = ctx->function_param_publications;
    PublishedNode *birth = publication_node_by_id(store, risk->binding_id);
    PublishedNode *literal = publication_node(store, risk->initializer, false);
    const PgyCollectionOwnershipFact *fact = semantic_collection_ownership_fact_find(
        ctx, risk->caller_id, risk->binding_id);
    if (birth == NULL || birth->node != risk->definition ||
        birth->id != risk->binding_id || birth->indexed_string_nonowner != risk ||
        !birth->execution_present || !birth->reachable || literal == NULL ||
        literal->caller != risk->caller || literal->caller_id != risk->caller_id ||
        !literal->value_present || literal->meta ||
        literal->value_shape != AST_ARRAY_LITERAL ||
        !nonowner_array_type(literal->value_type) ||
        !type_equals(literal->value_type, risk->array_type) ||
        fact == NULL || fact->function_syntax_id != risk->caller_id ||
        fact->binding_syntax_id != risk->binding_id ||
        fact->origin != PGY_COLLECTION_ORIGIN_EMPTY_LITERAL ||
        fact->origin_syntax_id != risk->initializer_id ||
        fact->source_binding_syntax_id != 0 ||
        fact->element_ownership != PGY_STRING_ARRAY_OWNERSHIP_UNKNOWN ||
        fact->disposition != PGY_COLLECTION_DISPOSITION_LIVE ||
        fact->return_elements_source != NULL ||
        fact->return_elements_source_id != 0) return false;
    return true;
}

static bool nonowner_use_append(IndexedStringNonownerRisk *risk,
    IndexedStringNonownerUse use)
{
    for (size_t i = 0; i < risk->use_count; i++) {
        const IndexedStringNonownerUse *prior = &risk->uses[i];
        bool same_slot = (prior->sink == use.sink || prior->sink_id == use.sink_id) &&
            prior->actual_ordinal == use.actual_ordinal;
        if (!same_slot) continue;
        return prior->value == use.value && prior->sink == use.sink &&
            prior->value_id == use.value_id &&
            prior->sink_id == use.sink_id && prior->binding_id == use.binding_id &&
            prior->actual_ordinal == use.actual_ordinal && prior->shape == use.shape;
    }
    if (risk->use_count == SIZE_MAX ||
        risk->use_count + 1 > SIZE_MAX / sizeof(*risk->uses)) return false;
    size_t count = risk->use_count + 1;
    IndexedStringNonownerUse *grown = realloc(risk->uses, count * sizeof(*grown));
    if (grown == NULL) return false;
    risk->uses = grown;
    risk->uses[risk->use_count++] = use;
    risk->use_capacity = count;
    return true;
}

bool nonowner_raw_use_current(SemanticContext *ctx,
    const IndexedStringNonownerUse *use)
{
    if (ctx == NULL || use == NULL || !nonowner_id(use->value, use->value_id) ||
        use->value->type != use->shape ||
        (use->shape == AST_IDENTIFIER &&
            ast_identifier_binding_syntax_id(use->value) != use->binding_id) ||
        (use->shape != AST_IDENTIFIER && use->binding_id != 0) ||
        use->sink == NULL || use->sink->type != AST_CALL ||
        !nonowner_id(use->sink, use->sink_id) ||
        use->actual_ordinal >= ast_call_arg_count(use->sink) ||
        ast_call_argument(use->sink, use->actual_ordinal) != use->value) return false;
    PublishedNode *row = publication_node(ctx->function_param_publications,
        use->value, false);
    uint32_t source = 0;
    return row != NULL && row->id == use->value_id && row->node == use->value &&
        row->value_present && !row->meta && row->value_shape == use->shape &&
        row->value_type == TYPE_STRING && row->string_value &&
        row->binding_id == use->binding_id && row->indexed_string_source_present &&
        row->indexed_string_source_id == UINT32_MAX &&
        semantic_indexed_string_borrow_source_current((ASTNode *)use->value,
            ctx, &source) && source == UINT32_MAX;
}

bool semantic_indexed_string_nonowner_record(SemanticContext *ctx,
    const Symbol *candidate, ASTNode *value, ASTNode *sink, size_t actual_ordinal)
{
    if (ctx == NULL || ctx->has_error || !semantic_param_publication_pending(ctx) ||
        ctx->current_function_decl == NULL ||
        ctx->current_function_decl->type != AST_FUNC_DECL ||
        candidate == NULL || candidate->name == NULL || candidate->decl_syntax_id == 0 ||
        candidate->is_parameter || candidate->is_host_field || candidate->is_consumed ||
        !candidate->has_exclusive_array_storage || candidate->has_escaped_array_storage ||
        semantic_array_storage_has_pending(candidate) ||
        candidate->collection_storage_source_syntax_id != candidate->decl_syntax_id ||
        !nonowner_array_type(candidate->type) || value == NULL || sink == NULL ||
        ast_node_stable_id(value) == 0 ||
        sink->type != AST_CALL || ast_node_stable_id(sink) == 0 ||
        actual_ordinal >= ast_call_arg_count(sink) ||
        ast_call_argument(sink, actual_ordinal) != value) return false;
    IndexedStringNonownerUse use = {value, sink,
        ast_node_stable_id(value), ast_node_stable_id(sink),
        value->type == AST_IDENTIFIER ? ast_identifier_binding_syntax_id(value) : 0,
        actual_ordinal, value->type};
    if (!nonowner_raw_use_current(ctx, &use)) return false;
    FunctionParamPublicationStore *store = ctx->function_param_publications;
    PublishedNode *birth = publication_node_by_id(store, candidate->decl_syntax_id);
    ASTNode *definition = birth == NULL ? NULL : (ASTNode *)birth->node;
    ASTNode *initializer = definition != NULL && definition->type == AST_LET_DECL ?
        ast_let_initializer(definition) : NULL;
    if (birth == NULL || definition == NULL ||
        definition->type != AST_LET_DECL ||
        ast_node_stable_id(definition) != candidate->decl_syntax_id ||
        !birth->execution_present || !birth->reachable ||
        ast_let_is_alias(definition) ||
        ast_let_name(definition) == NULL ||
        strcmp(ast_let_name(definition), candidate->name) != 0 ||
        initializer == NULL || initializer->type != AST_ARRAY_LITERAL ||
        ast_array_literal_count(initializer) != 0 ||
        ast_node_stable_id(initializer) == 0 ||
        ast_node_stable_id(ast_func_body(ctx->current_function_decl)) == 0)
        return false;
    PublishedNode *literal = publication_node(store, initializer, false);
    uint32_t caller_id = ast_node_stable_id(ctx->current_function_decl);
    const PgyCollectionOwnershipFact *fact = semantic_collection_ownership_fact_find(
        ctx, caller_id, candidate->decl_syntax_id);
    if (caller_id == 0 || literal == NULL ||
        literal->caller != ctx->current_function_decl ||
        literal->caller_id != caller_id ||
        !literal->value_present || literal->meta ||
        literal->value_shape != AST_ARRAY_LITERAL ||
        !nonowner_array_type(literal->value_type) ||
        !type_equals(literal->value_type, candidate->type) || fact == NULL ||
        fact->function_syntax_id != caller_id ||
        fact->binding_syntax_id != candidate->decl_syntax_id ||
        fact->origin != PGY_COLLECTION_ORIGIN_EMPTY_LITERAL ||
        fact->origin_syntax_id != ast_node_stable_id(initializer) ||
        fact->source_binding_syntax_id != 0 ||
        fact->element_ownership != PGY_STRING_ARRAY_OWNERSHIP_UNKNOWN ||
        fact->disposition != PGY_COLLECTION_DISPOSITION_LIVE ||
        fact->return_elements_source != NULL ||
        fact->return_elements_source_id != 0) return false;
    if (birth->indexed_string_nonowner != NULL) {
        const IndexedStringNonownerRisk *prior = birth->indexed_string_nonowner;
        return prior->caller == ctx->current_function_decl && prior->definition == definition &&
            prior->initializer == initializer && prior->caller_id == caller_id &&
            prior->body_id == ast_node_stable_id(ast_func_body(ctx->current_function_decl)) &&
            prior->binding_id == candidate->decl_syntax_id &&
            prior->initializer_id == ast_node_stable_id(initializer) &&
            prior->binding_name != NULL &&
            strcmp(prior->binding_name, candidate->name) == 0 &&
            type_equals(prior->array_type, candidate->type) && !prior->prepared &&
            nonowner_use_append((IndexedStringNonownerRisk *)prior, use);
    }
    if (store->indexed_string_nonowner_count == SIZE_MAX) return false;
    IndexedStringNonownerRisk *risk = calloc(1, sizeof(*risk));
    if (risk == NULL) return false;
    risk->binding_name = pergyra_strdup(candidate->name);
    if (risk->binding_name == NULL) { free(risk); return false; }
    risk->caller = ctx->current_function_decl;
    risk->caller_id = caller_id;
    risk->body_id = ast_node_stable_id(ast_func_body(ctx->current_function_decl));
    risk->definition = definition;
    risk->binding_id = candidate->decl_syntax_id;
    risk->initializer = initializer;
    risk->initializer_id = ast_node_stable_id(initializer);
    risk->array_type = candidate->type;
    if (!nonowner_use_append(risk, use)) {
        semantic_indexed_string_nonowner_destroy(risk);
        return false;
    }
    birth->indexed_string_nonowner = risk;
    store->indexed_string_nonowner_count++;
    return true;
}

static bool nonowner_terminal_append(IndexedStringNonownerRisk *risk,
    IndexedStringNonownerTerminal row)
{
    if (risk->terminal_count == SIZE_MAX ||
        risk->terminal_count + 1 > SIZE_MAX / sizeof(*risk->terminals)) return false;
    size_t count = risk->terminal_count + 1;
    IndexedStringNonownerTerminal *grown = realloc(risk->terminals,
        count * sizeof(*grown));
    if (grown == NULL) return false;
    risk->terminals = grown;
    risk->terminals[risk->terminal_count++] = row;
    risk->terminal_capacity = count;
    return true;
}

bool nonowner_read_append(IndexedStringNonownerRisk *risk,
    const FunctionParamFlowIndexClaims *claims,
    const FunctionParamFlowIndexClaim *row, size_t actual)
{
    if (risk == NULL || claims == NULL || claims->rows == NULL || row == NULL ||
        row < claims->rows || row >= claims->rows + claims->count)
        return false;
    size_t claim = (size_t)(row - claims->rows);
    ASTNode *callee = NULL;
    size_t formal = SIZE_MAX;
    bool physical = false;
    if (!function_param_flow_call_argument_claim_current(claims, claim,
            row->node, actual, &callee, &formal, &physical) ||
        callee == NULL || callee->type != AST_FUNC_DECL ||
        formal >= ast_func_param_count(callee))
        return false;
    FuncParam *parameter = ast_func_param(callee, formal);
    IndexedStringNonownerRead read = {
        row->node, callee, ast_node_stable_id(row->node),
        ast_node_stable_id(callee),
        parameter != NULL ? ast_func_param_stable_id(parameter) : 0,
        actual, claim, formal, physical
    };
    if (read.call_id == 0 || read.callee_id == 0 || read.formal_id == 0)
        return false;
    for (size_t i = 0; i < risk->read_count; i++) {
        const IndexedStringNonownerRead *prior = &risk->reads[i];
        if (prior->call != read.call || prior->actual_ordinal != actual)
            continue;
        return prior->callee == read.callee &&
            prior->call_id == read.call_id &&
            prior->callee_id == read.callee_id &&
            prior->formal_id == read.formal_id &&
            prior->claim_ordinal == read.claim_ordinal &&
            prior->formal_ordinal == read.formal_ordinal &&
            prior->physical == read.physical;
    }
    if (risk->read_count == SIZE_MAX ||
        risk->read_count + 1 > SIZE_MAX / sizeof(*risk->reads))
        return false;
    size_t count = risk->read_count + 1;
    IndexedStringNonownerRead *grown = realloc(risk->reads,
        count * sizeof(*grown));
    if (grown == NULL)
        return false;
    risk->reads = grown;
    risk->reads[risk->read_count++] = read;
    risk->read_capacity = count;
    return true;
}

bool nonowner_read_matches(const IndexedStringNonownerRisk *risk,
    const ASTNode *call, size_t actual, size_t at)
{
    return risk != NULL && at < risk->read_count && risk->reads != NULL &&
        risk->reads[at].call == call &&
        risk->reads[at].actual_ordinal == actual;
}

bool nonowner_read_current(const IndexedStringNonownerRisk *risk,
    const FunctionParamFlowIndexClaims *claims,
    const FunctionParamFlowIndexClaim *row, size_t actual, size_t *at)
{
    if (risk == NULL || claims == NULL || row == NULL || at == NULL ||
        !nonowner_read_matches(risk, row->node, actual, *at))
        return false;
    const IndexedStringNonownerRead *saved = &risk->reads[(*at)++];
    ASTNode *callee = NULL;
    size_t formal = SIZE_MAX;
    bool physical = false;
    if (!function_param_flow_call_argument_claim_current(claims,
            saved->claim_ordinal, row->node, actual, &callee, &formal,
            &physical) || callee == NULL || callee->type != AST_FUNC_DECL ||
        formal >= ast_func_param_count(callee))
        return false;
    FuncParam *parameter = ast_func_param(callee, formal);
    return saved->call_id == ast_node_stable_id(row->node) &&
        saved->callee == callee && saved->callee_id == ast_node_stable_id(callee) &&
        saved->formal_ordinal == formal &&
        saved->formal_id != 0 && parameter != NULL &&
        saved->formal_id == ast_func_param_stable_id(parameter) &&
        saved->physical == physical;
}

static const ASTNode *nonowner_terminal_statement(
    const FunctionParamFlowIndexClaims *claims, const ASTNode *call)
{
    const ASTNode *statement = NULL;
    for (size_t i = 0; i < claims->count; i++) {
        const FunctionParamFlowIndexClaim *row = &claims->rows[i];
        for (size_t c = 0; c < row->child_count; c++) if (row->children[c] == call) {
            if (statement != NULL || row->shape != AST_RETURN || c != 0 ||
                ast_return_value(row->node) != call) return NULL;
            statement = row->node;
        }
    }
    return statement;
}

/* Owned promotion may terminate when the exact nominal constructor field
 * takes the Array<String> descriptor and its owned-element receipt. Recheck
 * the transferred receipt here; the aggregate lifecycle owns the field after
 * this handoff, so the source local leaves the non-owning fact family. */
bool nonowner_owned_constructor_transfer_current(SemanticContext *ctx,
    const FunctionParamFlowIndexClaim *call_row, size_t actual)
{
    if (ctx == NULL || call_row == NULL ||
        call_row->shape != AST_CALL || call_row->node == NULL ||
        call_row->collection_effect_present)
        return false;
    ASTNode *call = call_row->node;
    if (actual >= ast_call_arg_count(call) ||
        !semantic_param_publication_nominal_result_complete(ctx, call) ||
        !semantic_param_publication_checked_argument(ctx, call, actual))
        return false;
    PublishedNode *published = publication_result_current(ctx, call);
    ASTNode *argument = ast_call_argument(call, actual);
    const SemanticNominalResultSnapshot *snapshot = published != NULL
        ? published->nominal_result : NULL;
    const SemanticNominalResultField *field = snapshot != NULL &&
        actual < snapshot->field_count ? &snapshot->fields[actual] : NULL;
    bool depends = false, retains = true;
    return argument != NULL && field != NULL &&
        field->string_array_elements_present &&
        field->string_array_elements.owned &&
        semantic_param_publication_checked_result_relation(ctx, call,
            actual, &depends, &retains) && depends && !retains &&
        semantic_array_storage_transferred_element_use_current(argument, ctx,
            &field->string_array_elements);
}

/* The inline checker snapshots nominal result fields before whole-routine
 * flow closure. Validate the exact field and a hypothetical owned-element
 * receipt here without mutating the snapshot. A caller below still has to
 * prove whether this result stays local or transfers through a return. */
static bool nonowner_nominal_transfer_candidate_current(
    SemanticContext *ctx, const IndexedStringNonownerRisk *risk,
    const FunctionParamFlowIndexClaim *call_row, size_t actual)
{
    if (ctx == NULL || risk == NULL || call_row == NULL ||
        call_row->shape != AST_CALL || call_row->node == NULL ||
        call_row->collection_effect_present ||
        actual >= ast_call_arg_count(call_row->node) ||
        !semantic_param_publication_nominal_result_complete(ctx,
            call_row->node) ||
        !semantic_param_publication_checked_argument(ctx, call_row->node,
            actual))
        return false;

    ASTNode *argument = ast_call_argument(call_row->node, actual);
    PublishedNode *published = publication_result_current(ctx,
        call_row->node);
    const SemanticNominalResultSnapshot *snapshot = published != NULL
        ? published->nominal_result : NULL;
    const SemanticNominalResultField *field = snapshot != NULL &&
        actual < snapshot->field_count ? &snapshot->fields[actual] : NULL;
    bool depends = false, retains = true;
    bool relation = semantic_param_publication_checked_result_relation(ctx,
        call_row->node, actual, &depends, &retains);
    bool candidate = argument != NULL && argument->type == AST_IDENTIFIER &&
        ast_identifier_binding_syntax_id(argument) == risk->binding_id &&
        field != NULL && field->string_array_elements_present &&
        !field->string_array_elements.owned &&
        field->string_array_elements.function_id == risk->caller_id &&
        field->string_array_elements.binding_id == risk->binding_id &&
        field->string_array_elements.dependency_call == NULL &&
        field->string_array_elements.dependency_call_id == 0 &&
        !semantic_loan_copy_landing_selected(ctx, argument) &&
        !semantic_loan_copy_landing_selected(ctx, call_row->node) &&
        relation && depends && !retains;
    if (!candidate) return false;
    ArrayStorageReturnElementReceipt promoted =
        field->string_array_elements;
    promoted.owned = true;
    return semantic_array_storage_transferred_element_use_current(argument,
        ctx, &promoted);
}

bool nonowner_terminal_nominal_transfer_candidate_current(
    SemanticContext *ctx, const IndexedStringNonownerRisk *risk,
    const FunctionParamFlowIndexClaims *claims,
    const FunctionParamFlowIndexClaim *call_row, size_t actual)
{
    return claims != NULL && call_row != NULL && call_row->node != NULL &&
        nonowner_terminal_statement(claims, call_row->node) != NULL &&
        nonowner_nominal_transfer_candidate_current(ctx, risk, call_row,
            actual);
}

/* A local nominal result may observe the same backing without becoming a
 * second owner. The sparse backing proof must show that the exact result
 * never leaves this routine and that mutation does not invalidate its
 * source. Its field snapshot remains non-owning. */
bool nonowner_nominal_local_carrier_current(
    SemanticContext *ctx, const IndexedStringNonownerRisk *risk,
    const FunctionParamFlowIndexClaim *call_row, size_t actual)
{
    return nonowner_nominal_transfer_candidate_current(ctx, risk, call_row,
            actual) &&
        function_param_flow_call_result_stays(ctx,
            (ASTNode *)risk->caller, call_row->node);
}

/* A constructor stored in a local can still be the eventual returned owner.
 * Accept that transfer only when the existing sparse backing owner proves
 * RETURN_ESCAPE is the result's sole outward effect. The publication owner
 * promotes the exact field only after every use of this source was checked. */
bool nonowner_returned_nominal_transfer_candidate_current(
    SemanticContext *ctx, const IndexedStringNonownerRisk *risk,
    const FunctionParamFlowIndexClaim *call_row, size_t actual)
{
    return nonowner_nominal_transfer_candidate_current(ctx, risk, call_row,
            actual) &&
        function_param_flow_call_result_returns_current(ctx,
            (ASTNode *)risk->caller, call_row->node);
}

/* An ordinary call owns a transfer only through the completed parameter-flow
 * summary and its typed path into the declared result. The moving-formal rule
 * establishes descriptor transfer; the path establishes that the same
 * backing reaches the result. A selected landing copy belongs to the next
 * analysis generation and therefore cannot authorize this transfer. */
bool nonowner_declared_result_transfer_current(
    SemanticContext *ctx, const IndexedStringNonownerRisk *risk,
    const FunctionParamFlowIndexClaim *call_row, size_t actual)
{
    if (ctx == NULL || risk == NULL || call_row == NULL ||
        call_row->shape != AST_CALL || call_row->node == NULL ||
        call_row->collection_effect_present ||
        actual >= ast_call_arg_count(call_row->node) ||
        !semantic_param_publication_checked_argument(ctx, call_row->node,
            actual))
        return false;

    ASTNode *argument = ast_call_argument(call_row->node, actual);
    size_t formal = SIZE_MAX;
    ASTNode *callee = semantic_param_publication_callee(ctx,
        call_row->node, actual);
    if (argument == NULL || argument->type != AST_IDENTIFIER ||
        ast_identifier_binding_syntax_id(argument) != risk->binding_id ||
        callee == NULL || callee->type != AST_FUNC_DECL ||
        !semantic_param_publication_formal_for_actual(ctx, call_row->node,
            actual, &formal) || formal >= ast_func_param_count(callee) ||
        !semantic_default_aggregate_formal_moves(ctx, callee, formal) ||
        semantic_loan_copy_landing_selected(ctx, argument) ||
        semantic_loan_copy_landing_selected(ctx, call_row->node))
        return false;

    SlotFunctionLookup lookup = {ctx, ctx->program_root};
    FunctionParamFlowSummaryStore *store =
        function_param_flow_store_get(&lookup);
    FunctionParamFlowResultPath path = {0};
    return store != NULL && !store->failed &&
        function_param_flow_call_result_path_current(store,
            call_row->node, actual, &path) && path.present &&
        function_param_flow_call_result_consumed_current(store,
            (ASTNode *)risk->caller, call_row->node);
}

bool nonowner_terminal_current(SemanticContext *ctx,
    IndexedStringNonownerRisk *risk, const FunctionParamFlowIndexClaims *claims,
    const FunctionParamFlowIndexClaim *call_row, size_t actual, bool seal,
    size_t *terminal_at)
{
    const ASTNode *call = call_row->node;
    const ASTNode *statement = nonowner_terminal_statement(claims, call);
    if (statement == NULL || actual >= ast_call_arg_count(call) ||
        ast_call_argument(call, actual) == NULL ||
        call_row->collection_effect_present ||
        (ctx != NULL && (!semantic_param_publication_nominal_result_complete(ctx, call) ||
        !semantic_param_publication_checked_argument(ctx, call, actual)))) return false;
    SemanticNominalResultSnapshot *mapping = NULL;
    if (ctx != NULL) {
        PublishedNode *published = publication_node(ctx->function_param_publications, call, false);
        bool depends = false, retains = true;
        if (published == NULL || published->nominal_result == NULL ||
            !semantic_param_publication_checked_result_relation(ctx, call, actual,
                &depends, &retains) || !depends || retains) return false;
        mapping = published->nominal_result;
    }
    IndexedStringNonownerTerminal row = {call, statement,
        ast_node_stable_id(call), ast_node_stable_id(statement), actual, mapping};
    if (row.call_id == 0 || row.statement_id == 0) return false;
    if (seal) return nonowner_terminal_append(risk, row);
    if (*terminal_at >= risk->terminal_count || risk->terminals == NULL) return false;
    const IndexedStringNonownerTerminal *saved = &risk->terminals[(*terminal_at)++];
    return saved->call == row.call && saved->statement == row.statement &&
        saved->call_id == row.call_id && saved->statement_id == row.statement_id &&
        saved->actual_ordinal == actual && saved->mapping != NULL &&
        semantic_nominal_result_snapshot_syntax_current(call, saved->mapping) &&
        (ctx == NULL || saved->mapping == mapping);
}
