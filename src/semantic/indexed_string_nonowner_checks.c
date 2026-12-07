#include "indexed_string_nonowner_risk_shared.h"

static bool nonowner_declared_read_preserves_elements(SemanticContext *ctx,
    const IndexedStringNonownerRisk *risk, ASTNode *call, size_t actual);

bool nonowner_checked_array_read(SemanticContext *ctx,
    const FunctionParamFlowIndexClaim *row)
{
    if (row->shape != AST_ARRAY_ACCESS || !row->value_ready || row->value_meta ||
        row->value_type != TYPE_STRING) return false;
    if (ctx == NULL) return true;
    SemanticPublishedValue value = semantic_param_publication_value(ctx, row->node);
    return value.ok && !value.meta && value.type == TYPE_STRING;
}

bool nonowner_checked_call(SemanticContext *ctx,
    IndexedStringNonownerRisk *risk, const FunctionParamFlowIndexClaims *claims,
    const FunctionParamFlowIndexClaim *row, size_t child, bool seal,
    size_t *terminal_at, size_t *read_at)
{
    ASTNode *call = row->node;
    if (child == 0 || child > ast_call_arg_count(call) ||
        row->children[child] != ast_call_argument(call, child - 1) ||
        (ctx != NULL && !semantic_param_publication_checked_argument(ctx, call, child - 1)))
        return false;
    if (child == 1 && ast_call_arg_count(call) == 1 &&
        !row->collection_effect_present &&
        semantic_stdlib_array_argument_preserves_storage(call, 0) &&
        ast_call_callee(call) != NULL &&
        ast_call_callee(call)->type == AST_IDENTIFIER &&
        ast_identifier_name(ast_call_callee(call)) != NULL &&
        strcmp(ast_identifier_name(ast_call_callee(call)), "ArrayLength") == 0 &&
        !ast_call_semantic_callee_declared_callable(call) &&
        (ctx == NULL || semantic_stdlib_array_argument_preserves_elements(call, 0, ctx)))
        return row->value_ready && !row->value_meta && row->value_type == TYPE_INT;
    /* A declared reader is the same observational use as the ArrayLength
     * intrinsic only when the parameter-flow owner proves that this exact
     * formal neither mutates, releases, retains nor forwards the elements.
     * Seal that verdict against the typed call claim so the moved snapshot can
     * replay it after the live publication store has been retired. */
    size_t actual = child - 1;
    bool saved_read = !seal && read_at != NULL &&
        nonowner_read_matches(risk, call, actual, *read_at);
    bool live_read = ctx != NULL &&
        nonowner_declared_read_preserves_elements(ctx, risk, call, actual);
    if (saved_read || live_read) {
        if (read_at == NULL || (ctx != NULL && !live_read))
            return false;
        if (seal) {
            if (!nonowner_read_append(risk, claims, row, actual))
                return false;
            (*read_at)++;
            return true;
        }
        return saved_read &&
            nonowner_read_current(risk, claims, row, actual, read_at);
    }
    if (child == 1 && ast_call_arg_count(call) == 2 &&
        row->private_array_push && row->collection_effect_present &&
        row->collection_effect_kind == PGY_COLLECTION_EFFECT_SHALLOW_MUTATION &&
        row->collection_effect_receiver == risk->binding_id &&
        row->collection_effect_source == 0 &&
        ast_call_callee(call) != NULL && ast_call_callee(call)->type == AST_IDENTIFIER &&
        ast_identifier_name(ast_call_callee(call)) != NULL &&
        strcmp(ast_identifier_name(ast_call_callee(call)), "ArrayPush") == 0 &&
        semantic_stdlib_array_argument_preserves_storage(call, 0) &&
        !ast_call_semantic_callee_declared_callable(call) &&
        (ctx == NULL || semantic_param_publication_private_array_push(
            ctx, call, risk->caller))) return true;
    return nonowner_terminal_current(ctx, risk, claims, row,
        child - 1, seal, terminal_at);
}

bool nonowner_uses_current(SemanticContext *ctx,
    const IndexedStringNonownerRisk *risk,
    const FunctionParamFlowIndexClaims *claims)
{
    if (risk->use_count == 0 || risk->use_count != risk->sealed_uses ||
        risk->use_count > risk->use_capacity || risk->uses == NULL) return false;
    for (size_t u = 0; u < risk->use_count; u++) {
        const IndexedStringNonownerUse *use = &risk->uses[u];
        if (!nonowner_id(use->value, use->value_id) ||
            use->value->type != use->shape ||
            (use->shape == AST_IDENTIFIER ?
                ast_identifier_binding_syntax_id(use->value) != use->binding_id :
                use->binding_id != 0)) return false;
        const FunctionParamFlowIndexClaim *value = NULL, *sink = NULL;
        for (size_t i = 0; i < claims->count; i++) {
            const FunctionParamFlowIndexClaim *row = &claims->rows[i];
            if (row->node == use->value) {
                if (value != NULL) return false;
                value = row;
            }
            if (use->sink != NULL && row->node == use->sink) {
                if (sink != NULL) return false;
                sink = row;
            }
        }
        if (value == NULL || value->id != use->value_id ||
            value->shape != use->shape || value->binding != use->binding_id ||
            !value->semantic_promoted || !value->snapshot_semantic_complete ||
            !value->value_ready || value->value_meta || value->value_type != TYPE_STRING ||
            (ctx != NULL && !nonowner_raw_use_current(ctx, use))) return false;
        if (sink == NULL || sink->id != use->sink_id ||
            sink->shape != AST_CALL ||
            use->actual_ordinal >= ast_call_arg_count(use->sink) ||
            ast_call_argument(use->sink, use->actual_ordinal) != use->value ||
            use->actual_ordinal + 1 >= sink->child_count ||
            sink->children[use->actual_ordinal + 1] != use->value ||
            sink->child_ids[use->actual_ordinal + 1] != use->value_id ||
            (ctx != NULL && ast_call_semantic_callee_declared_callable(use->sink) &&
                !semantic_param_publication_checked_argument(ctx, use->sink,
                    use->actual_ordinal))) return false;
    }
    return true;
}

/* An empty local Array<String> can become an owned-element collection through
 * an `inout` call without a local collection-effect row.  The existing array
 * preservation owner already walks the exact callee/formal chain and refuses
 * shallow stores, unsupported aliases and callees that can lose or borrow an
 * element.  Starting from an empty array, that complete preservation proof
 * means every element present after the call was produced by an admitted
 * owned/fresh store in that chain.  This query only connects that proof to the
 * caller's exact actual; it does not infer ownership from `inout` alone. */
static bool nonowner_inout_owned_elements(SemanticContext *ctx,
    const IndexedStringNonownerRisk *risk, ASTNode *call, size_t actual)
{
    if (ctx == NULL || risk == NULL || call == NULL || call->type != AST_CALL ||
        actual >= ast_call_arg_count(call) ||
        !semantic_param_publication_checked_argument(ctx, call, actual))
        return false;
    ASTNode *argument = ast_call_argument(call, actual);
    if (argument == NULL || argument->type != AST_IDENTIFIER ||
        ast_identifier_binding_syntax_id(argument) != risk->binding_id)
        return false;
    SemanticPublishedValue value = semantic_param_publication_value(ctx,
        argument);
    ASTNode *callee = semantic_param_publication_callee(ctx, call, actual);
    size_t formal = SIZE_MAX;
    if (!value.ok || value.meta || !type_equals(value.type, risk->array_type) ||
        callee == NULL || callee->type != AST_FUNC_DECL ||
        !semantic_param_publication_formal_for_actual(ctx, call, actual,
            &formal) || formal >= ast_func_param_count(callee) ||
        !semantic_param_publication_routine_inputs_current(ctx, callee, true))
        return false;
    FuncParam *parameter = ast_func_param(callee, formal);
    if (parameter == NULL || parameter->mode != PARAM_MODE_MUT_REF ||
        ast_func_param_stable_id(parameter) == 0)
        return false;
    return function_param_flow_array_preservation_failures(ctx, callee,
        formal) == 0;
}

/* A declared read-only call can observe the collection between owned stores
 * without changing the postcondition.  Default aggregate parameters share
 * storage, so their summary must prove no write/release/escape; `ref` is held
 * to the same condition here. */
static bool nonowner_declared_read_preserves_elements(SemanticContext *ctx,
    const IndexedStringNonownerRisk *risk, ASTNode *call, size_t actual)
{
    if (ctx == NULL || risk == NULL || call == NULL || call->type != AST_CALL ||
        actual >= ast_call_arg_count(call) ||
        !semantic_param_publication_checked_argument(ctx, call, actual))
        return false;
    ASTNode *argument = ast_call_argument(call, actual);
    ASTNode *callee = semantic_param_publication_callee(ctx, call, actual);
    size_t formal = SIZE_MAX;
    if (argument == NULL || argument->type != AST_IDENTIFIER ||
        ast_identifier_binding_syntax_id(argument) != risk->binding_id ||
        callee == NULL || callee->type != AST_FUNC_DECL ||
        !semantic_param_publication_formal_for_actual(ctx, call, actual,
            &formal) || formal >= ast_func_param_count(callee) ||
        !semantic_param_publication_routine_inputs_current(ctx, callee, true))
        return false;
    FuncParam *parameter = ast_func_param(callee, formal);
    if (parameter == NULL ||
        (parameter->mode != PARAM_MODE_DEFAULT &&
            parameter->mode != PARAM_MODE_REF) ||
        ast_func_param_stable_id(parameter) == 0 ||
        function_param_flow_array_preservation_failures(ctx, callee,
            formal) != 0)
        return false;
    return (function_param_flow_summary_for_param(ctx, callee, formal) &
        ~SLOT_PARAM_SUMMARY_READ) == 0;
}

/* An explicit own formal is the next element-cleanup owner.  Once every
 * transition that populated this exact local is already an owned String
 * store, handing the descriptor to that formal retires the caller's receipt
 * regardless of whether the callee returns a value.  The call checker owns
 * later-use rejection; this consumer only connects its admitted transfer to
 * the String-array element lifecycle. */
static bool nonowner_declared_own_handoff_current(SemanticContext *ctx,
    const IndexedStringNonownerRisk *risk, ASTNode *call, size_t actual)
{
    if (ctx == NULL || risk == NULL || call == NULL ||
        call->type != AST_CALL || actual >= ast_call_arg_count(call) ||
        !semantic_param_publication_checked_argument(ctx, call, actual))
        return false;
    ASTNode *argument = ast_call_argument(call, actual);
    ASTNode *callee = semantic_param_publication_callee(ctx, call, actual);
    size_t formal = SIZE_MAX;
    if (argument == NULL || argument->type != AST_IDENTIFIER ||
        ast_identifier_binding_syntax_id(argument) != risk->binding_id ||
        callee == NULL || callee->type != AST_FUNC_DECL ||
        !semantic_param_publication_formal_for_actual(ctx, call, actual,
            &formal) || formal >= ast_func_param_count(callee) ||
        !semantic_param_publication_routine_inputs_current(ctx, callee, true))
        return false;
    FuncParam *parameter = ast_func_param(callee, formal);
    SemanticPublishedValue value = semantic_param_publication_value(ctx,
        argument);
    return parameter != NULL && parameter->mode == PARAM_MODE_OWN &&
        ast_func_param_stable_id(parameter) != 0 && value.ok && !value.meta &&
        type_equals(value.type, risk->array_type) &&
        semantic_default_aggregate_formal_moves(ctx, callee, formal);
}

/* The inventory includes every unknown String use observed while this empty
 * receiver was in scope, including uses unrelated to the receiver.  Promotion
 * needs those rows to remain structurally current, but it must not re-prove
 * their old non-owning classification after a landing round.  The effect scan
 * below separately proves that every operation touching the receiver is an
 * owned transition. */
bool nonowner_promoted_use_current(SemanticContext *ctx,
    const IndexedStringNonownerRisk *risk,
    const FunctionParamFlowIndexClaims *claims,
    const IndexedStringNonownerUse *use)
{
    if (ctx == NULL || risk == NULL || claims == NULL || use == NULL ||
        !nonowner_id(use->value, use->value_id) ||
        use->value->type != use->shape ||
        (use->shape == AST_IDENTIFIER
            ? ast_identifier_binding_syntax_id(use->value) != use->binding_id
            : use->binding_id != 0) ||
        use->sink == NULL || use->sink->type != AST_CALL ||
        !nonowner_id(use->sink, use->sink_id) ||
        use->actual_ordinal >= ast_call_arg_count(use->sink) ||
        ast_call_argument(use->sink, use->actual_ordinal) != use->value)
        return false;

    const FunctionParamFlowIndexClaim *value = NULL, *sink = NULL;
    for (size_t i = 0; i < claims->count; i++) {
        const FunctionParamFlowIndexClaim *row = &claims->rows[i];
        if (row->node == use->value) {
            if (value != NULL)
                return false;
            value = row;
        }
        if (row->node == use->sink) {
            if (sink != NULL)
                return false;
            sink = row;
        }
    }
    if (value == NULL || value->id != use->value_id ||
        value->shape != use->shape || value->binding != use->binding_id ||
        !value->semantic_promoted || !value->snapshot_semantic_complete ||
        !value->value_ready || value->value_meta ||
        value->value_type != TYPE_STRING || sink == NULL ||
        sink->id != use->sink_id || sink->shape != AST_CALL ||
        use->actual_ordinal + 1 >= sink->child_count ||
        sink->children[use->actual_ordinal + 1] !=
            use->value ||
        sink->child_ids[use->actual_ordinal + 1] != use->value_id ||
        (ast_call_semantic_callee_declared_callable(use->sink) &&
            !semantic_param_publication_checked_argument(ctx, use->sink,
                use->actual_ordinal)))
        return false;
    return true;
}

/* Resolve this local risk only after the current function index accounts for
 * every use of the exact receiver.  Owned-copy push/set transitions promote
 * its payload lifecycle.  A still-empty receiver may instead leave the frame
 * through one exact nominal result path; that transfers the descriptor
 * without upgrading the result field's non-owning element receipt.  The
 * latter path rejects every collection release or payload transition, so it
 * cannot turn an emptied or populated receiver into a vacuous transfer.
 *
 * The collection-effect and nominal-result owners are the authorities for
 * those classifications.  The UNKNOWN String-use inventory can include
 * unrelated values in the routine; it is checked for structural currency but
 * is not paired to receiver effects by position.  Mixed, missing or malformed
 * evidence remains fail-closed.
 *
 * Promotion makes the receiver a payload owner, and its owned set, pop or
 * drop frees a payload. Where the routine also takes a Slice view of the
 * receiver, a use of unknown source may name one of those payloads, so
 * promotion does not resolve a use that needs a copy: *uncovered reports
 * it. */
bool nonowner_resolved_by_transfer_or_owned_after_selected_edges(
    SemanticContext *ctx,
    const IndexedStringNonownerRisk *risk, bool *uncovered)
{
    *uncovered = false;
    if (ctx == NULL || ctx->has_error || risk == NULL || risk->prepared ||
        risk->claims != NULL || risk->use_count == 0 ||
        risk->use_count > risk->use_capacity || risk->uses == NULL ||
        !semantic_param_publication_inputs_ready(ctx) ||
        !semantic_param_publication_routine_inputs_current(ctx,
            risk->caller, true) || !nonowner_birth_current(ctx, risk))
        return false;

    SlotFunctionLookup lookup = {ctx, ctx->program_root};
    FunctionParamFlowSummaryStore *store = function_param_flow_store_get(&lookup);
    FunctionParamFlowProgramPointIndex *index = NULL;
    if (store == NULL || store->failed || store->solving ||
        store->validating_current ||
        !function_param_flow_program_point_index_build(store,
            (ASTNode *)risk->caller, &index) || index == NULL ||
        index->function_decl != risk->caller ||
        index->function_id != risk->caller_id || index->claims == NULL ||
        index->claims->failed)
        return false;

    const FunctionParamFlowIndexClaims *claims = index->claims;
    if (claims->failed || claims->rows == NULL || claims->count == 0)
        return false;

    for (size_t u = 0; u < risk->use_count; u++)
        if (!nonowner_promoted_use_current(ctx, risk, claims,
                &risk->uses[u]))
            return false;

    /* This conservative inventory includes unknown String uses that are not
     * uses of the empty receiver itself.  If every such exact use already
     * has an independent Clone selected, the next generation has no
     * non-owner risk to promote.  This is discovery only; that generation
     * rebuilds the inventory and remains the proof owner. */
    bool all_uses_selected = true;
    for (size_t u = 0; u < risk->use_count; u++) {
        const ASTNode *value = risk->uses[u].value;
        if (!semantic_loan_copy_landing_selected(ctx, value)
            || !semantic_loan_copy_landing_carrier_copies(ctx, value)) {
            all_uses_selected = false;
            break;
        }
    }
    if (all_uses_selected) return true;

    size_t owned_transition_count = 0;
    size_t receiver_transition_count = 0;
    size_t owned_constructor_transfer_count = 0;
    size_t nominal_transfer_candidate_count = 0;
    size_t descriptor_transfer_count = 0;
    size_t declared_own_handoff_count = 0;
    for (size_t i = 0; i < claims->count; i++) {
        const FunctionParamFlowIndexClaim *row = &claims->rows[i];
        if (row->shape != AST_CALL) continue;
        uint32_t kind = 0, receiver = 0, source = 0;
        bool effect = ast_call_semantic_collection_effect(row->node,
            &kind, &receiver, &source);
        if (effect != row->collection_effect_present ||
            kind != row->collection_effect_kind ||
            receiver != row->collection_effect_receiver ||
            source != row->collection_effect_source)
            return false;
        bool touches = effect && (receiver == risk->binding_id ||
            source == risk->binding_id);
        if (touches) {
            if (receiver_transition_count == SIZE_MAX)
                return false;
            receiver_transition_count++;
            ASTNode *effect_receiver = ast_call_arg_count(row->node) != 0
                ? ast_call_argument(row->node, 0) : NULL;
            bool push =
                semantic_collection_owned_string_push_effect_current(
                    row->node, effect_receiver, ctx);
            bool set = kind == PGY_COLLECTION_EFFECT_OWNED_STRING_SET &&
                ast_call_arg_count(row->node) == 3;
            bool pop =
                semantic_collection_owned_string_pop_effect_current(
                    row->node, effect_receiver, ctx);
            bool drop = kind == PGY_COLLECTION_EFFECT_DROP &&
                ast_call_arg_count(row->node) == 1;
            if ((!push && !set && !pop && !drop) ||
                receiver != risk->binding_id ||
                ((set || pop || drop) && source != 0) ||
                ast_call_argument(row->node, 0) == NULL ||
                ast_call_argument(row->node, 0)->type != AST_IDENTIFIER ||
                ast_identifier_binding_syntax_id(
                    ast_call_argument(row->node, 0)) != risk->binding_id)
                return false;
            if (push || set) {
                if (owned_transition_count == SIZE_MAX) return false;
                owned_transition_count++;
            }
        }

        for (size_t actual = 0; actual < ast_call_arg_count(row->node);
             actual++) {
            ASTNode *argument = ast_call_argument(row->node, actual);
            if (argument == NULL || argument->type != AST_IDENTIFIER ||
                ast_identifier_binding_syntax_id(argument) !=
                    risk->binding_id)
                continue;
            if (touches && actual == 0) continue;
            if (semantic_stdlib_array_argument_preserves_storage(
                    row->node, actual) &&
                semantic_stdlib_array_argument_preserves_elements(
                    row->node, actual, ctx))
                continue;
            /* The typed publication relation is the authority for allocating
             * readers such as StringJoin: no collection mutation, no retained
             * input and no result dependence means the owned receiver remains
             * the sole payload owner.  Do not recreate this from a callee
             * spelling in the String-array consumer. */
            bool result_depends = true, external_retains = true;
            if (!row->collection_effect_present &&
                semantic_param_publication_checked_result_relation(ctx,
                    row->node, actual, &result_depends,
                    &external_retains) &&
                !result_depends && !external_retains)
                continue;
            if (nonowner_declared_read_preserves_elements(ctx, risk,
                    row->node, actual))
                continue;
            if (nonowner_inout_owned_elements(ctx, risk, row->node,
                    actual)) {
                if (owned_transition_count == SIZE_MAX) return false;
                owned_transition_count++;
                continue;
            }
            if (nonowner_declared_own_handoff_current(ctx, risk,
                    row->node, actual)) {
                if (descriptor_transfer_count == SIZE_MAX ||
                    declared_own_handoff_count == SIZE_MAX)
                    return false;
                descriptor_transfer_count++;
                declared_own_handoff_count++;
                continue;
            }
            /* This prepare pass already belongs to a failed landing
             * generation.  An exact selected Clone may therefore be
             * projected only to discover later plans; the reloaded AST is
             * still the sole proof that the use became independent. */
            if (semantic_loan_copy_landing_satisfied(ctx, row->node))
                continue;
            if (nonowner_owned_constructor_transfer_current(ctx, row,
                    actual)) {
                if (descriptor_transfer_count == SIZE_MAX ||
                    owned_constructor_transfer_count == SIZE_MAX)
                    return false;
                descriptor_transfer_count++;
                owned_constructor_transfer_count++;
                continue;
            }
            if (nonowner_nominal_local_carrier_current(ctx, risk, row,
                    actual)) {
                if (descriptor_transfer_count == SIZE_MAX) return false;
                descriptor_transfer_count++;
                continue;
            }
            if (nonowner_declared_result_transfer_current(ctx, risk, row,
                    actual)) {
                if (descriptor_transfer_count == SIZE_MAX) return false;
                descriptor_transfer_count++;
                continue;
            }
            bool nominal_transfer =
                nonowner_terminal_nominal_transfer_candidate_current(
                    ctx, risk, claims, row, actual) ||
                nonowner_returned_nominal_transfer_candidate_current(
                    ctx, risk, row, actual);
            if (!nominal_transfer ||
                nominal_transfer_candidate_count == SIZE_MAX ||
                descriptor_transfer_count == SIZE_MAX)
                return false;
            nominal_transfer_candidate_count++;
            descriptor_transfer_count++;
        }
    }

    bool viewed = owned_transition_count != 0 &&
        semantic_indexed_string_nonowner_view_reaches(risk, claims);
    for (size_t u = 0; viewed && u < risk->use_count; u++) {
        if (semantic_indexed_string_nonowner_use_needs_copy(ctx, risk,
                &risk->uses[u])) {
            *uncovered = true;
            return false;
        }
    }
    if (owned_transition_count == 0) {
        bool exact_own_handoff = receiver_transition_count == 0
            && declared_own_handoff_count == 1
            && descriptor_transfer_count == 1
            && owned_constructor_transfer_count == 0
            && nominal_transfer_candidate_count == 0;
        bool exact_owned_constructor = receiver_transition_count == 0
            && declared_own_handoff_count == 0
            && descriptor_transfer_count == 1
            && owned_constructor_transfer_count == 1
            && nominal_transfer_candidate_count == 0;
        bool exact_nominal_transfer = receiver_transition_count == 0
            && declared_own_handoff_count == 0
            && descriptor_transfer_count == 1
            && owned_constructor_transfer_count == 0
            && nominal_transfer_candidate_count == 1;
        /* With no payload transition, one proven-empty descriptor may leave
         * through exactly one cleanup owner.  The constructor path replays an
         * already-owned field receipt; the nominal path is promoted below
         * only after its complete result path is replayed.  Any prior release,
         * population, duplicate destination or detached result stays outside
         * these exact shapes. */
        if (!exact_own_handoff && !exact_owned_constructor &&
            !exact_nominal_transfer)
            return false;
    }
    /* Owned stores promote the payload lifecycle before descriptor
     * retirement.  More than one statically present `own` call can then be
     * valid on mutually exclusive exits; the call checker already owns
     * path-sensitive move and later-use rejection for each admitted handoff.
     * Do not turn that admitted control-flow fact back into a whole-routine
     * call-count restriction here. */

    size_t promoted = 0;
    for (size_t i = 0; i < claims->count; i++) {
        const FunctionParamFlowIndexClaim *row = &claims->rows[i];
        if (row->shape != AST_CALL) continue;
        for (size_t actual = 0; actual < ast_call_arg_count(row->node);
             actual++) {
            bool nominal_transfer =
                nonowner_terminal_nominal_transfer_candidate_current(
                    ctx, risk, claims, row, actual) ||
                nonowner_returned_nominal_transfer_candidate_current(
                    ctx, risk, row, actual);
            if (!nominal_transfer)
                continue;
            if (!publication_promote_exact_nominal_string_array_transfer(
                    ctx, row->node, actual, risk->caller_id,
                    risk->binding_id) ||
                !nonowner_owned_constructor_transfer_current(ctx, row,
                    actual) || promoted == SIZE_MAX)
                return false;
            promoted++;
        }
    }
    return promoted == nominal_transfer_candidate_count;
}
