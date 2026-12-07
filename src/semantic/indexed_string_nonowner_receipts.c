#include "indexed_string_nonowner_risk_shared.h"

/* When the exclusion proof itself is insufficient, upgrade every plain
 * String push into this receiver in the next landing round. The existing
 * landing owner records all pushes for the binding together, so the next
 * analysis cannot mix borrowed and owned elements. */
static bool nonowner_select_owned_pushes(SemanticContext *ctx,
    const IndexedStringNonownerRisk *risk, ASTNode **first)
{
    bool timing = getenv("PGY_DEBUG_SEMANTIC_TIMING") != NULL;
    ASTNode *selection_seed = NULL;
    bool projected_owned_push = false;
    if (first != NULL) *first = NULL;
    if (ctx == NULL || ctx->has_error || risk == NULL || first == NULL ||
        !semantic_param_publication_inputs_ready(ctx) ||
        !semantic_param_publication_routine_inputs_current(ctx,
            risk->caller, true) || !nonowner_birth_current(ctx, risk)) {
        if (timing && risk != NULL)
            fprintf(stderr,
                "[semantic timing] nonowner_select_owned=failure stage=precondition binding=%u error=%d inputs=%d routine=%d birth=%d\n",
                risk->binding_id, ctx != NULL && ctx->has_error ? 1 : 0,
                semantic_param_publication_inputs_ready(ctx) ? 1 : 0,
                ctx != NULL && semantic_param_publication_routine_inputs_current(
                    ctx, risk->caller, true) ? 1 : 0,
                ctx != NULL && nonowner_birth_current(ctx, risk) ? 1 : 0);
        return false;
    }
    SlotFunctionLookup lookup = {ctx, ctx->program_root};
    FunctionParamFlowSummaryStore *store = function_param_flow_store_get(&lookup);
    FunctionParamFlowProgramPointIndex *index = NULL;
    if (store == NULL || store->failed || store->solving ||
        store->validating_current ||
        !function_param_flow_program_point_index_build(store,
            (ASTNode *)risk->caller, &index) || index == NULL ||
        index->function_decl != risk->caller ||
        index->function_id != risk->caller_id || index->claims == NULL ||
        index->claims->failed) {
        if (timing)
            fprintf(stderr,
                "[semantic timing] nonowner_select_owned=failure stage=index binding=%u\n",
                risk->binding_id);
        return false;
    }

    for (size_t i = 0; i < index->claims->count; i++) {
        const FunctionParamFlowIndexClaim *row = &index->claims->rows[i];
        if (row->shape != AST_CALL) continue;
        uint32_t kind = 0, receiver = 0, source = 0;
        bool effect = ast_call_semantic_collection_effect(row->node,
            &kind, &receiver, &source);
        if (effect != row->collection_effect_present ||
            kind != row->collection_effect_kind ||
            receiver != row->collection_effect_receiver ||
            source != row->collection_effect_source) {
            if (timing)
                fprintf(stderr,
                    "[semantic timing] nonowner_select_owned=failure stage=effect binding=%u node=%u\n",
                    risk->binding_id, row->id);
            return false;
        }
        if (!effect || (receiver != risk->binding_id &&
            source != risk->binding_id)) continue;

        const ASTNode *callee = ast_call_callee(row->node);
        const char *name = callee != NULL && callee->type == AST_IDENTIFIER
            ? ast_identifier_name(callee) : NULL;
        bool selected_owned_push =
            kind == PGY_COLLECTION_EFFECT_SHALLOW_MUTATION &&
            name != NULL && strcmp(name, "ArrayPush") == 0 &&
            ast_call_arg_count(row->node) == 2 && source == 0 &&
            semantic_formal_string_store_landing_selected_owned_push(
                ctx, row->node);
        bool plain = kind == PGY_COLLECTION_EFFECT_SHALLOW_MUTATION &&
            name != NULL && strcmp(name, "ArrayPush") == 0 &&
            ast_call_arg_count(row->node) == 2 && row->private_array_push &&
            source == 0;
        size_t stored = SIZE_MAX;
        bool plain_set = kind == PGY_COLLECTION_EFFECT_SHALLOW_MUTATION &&
            name != NULL && strcmp(name, "ArraySet") == 0 &&
            ast_call_arg_count(row->node) == 3 && source == 0 &&
            semantic_param_publication_checked_array_store(
                ctx, row->node, &stored) && stored == 2;
        bool owned_push =
            semantic_collection_owned_string_push_effect_current(
                row->node, ast_call_arg_count(row->node) != 0
                    ? ast_call_argument(row->node, 0) : NULL, ctx);
        bool owned_set = kind == PGY_COLLECTION_EFFECT_OWNED_STRING_SET &&
            ast_call_arg_count(row->node) == 3 && source == 0;
        bool owned_pop = kind == PGY_COLLECTION_EFFECT_OWNED_STRING_POP &&
            ast_call_arg_count(row->node) == 1 && source == 0 &&
            semantic_collection_owned_string_pop_effect_current(
                row->node, ast_call_argument(row->node, 0), ctx);
        bool drop = kind == PGY_COLLECTION_EFFECT_DROP &&
            ast_call_arg_count(row->node) == 1 && source == 0;
        if ((!plain && !selected_owned_push && !plain_set && !owned_push && !owned_set &&
                !owned_pop && !drop) ||
            receiver != risk->binding_id ||
            ast_call_argument(row->node, 0) == NULL ||
            ast_call_argument(row->node, 0)->type != AST_IDENTIFIER ||
            ast_identifier_binding_syntax_id(
                ast_call_argument(row->node, 0)) != risk->binding_id) {
            if (timing)
                fprintf(stderr,
                    "[semantic timing] nonowner_select_owned=failure stage=shape binding=%u node=%u kind=%u receiver=%u source=%u\n",
                    risk->binding_id, row->id, kind, receiver, source);
            return false;
        }
        if (selected_owned_push) {
            projected_owned_push = true;
            if (*first == NULL) *first = row->node;
            continue;
        }
        if (plain) {
            if (*first == NULL) *first = row->node;
            if (selection_seed == NULL) selection_seed = row->node;
        }
    }
    bool selected = selection_seed != NULL
        ? semantic_formal_string_store_landing_select_owned(
            ctx, selection_seed)
        : projected_owned_push;
    if (timing && !selected)
        fprintf(stderr,
            "[semantic timing] nonowner_select_owned=failure stage=select binding=%u first=%u\n",
            risk->binding_id,
            *first != NULL ? ast_node_stable_id(*first) : 0);
    return selected;
}

/* Use the original captured child edges, including dormant branches. The
 * transient reverse graph identifies capture and write ancestors without an
 * AST walk or a separate persistent proof ledger. */
static bool nonowner_history(SemanticContext *ctx, IndexedStringNonownerRisk *risk,
    const FunctionParamFlowIndexClaims *claims, bool seal, bool copy_rebound_uses)
{
    if (claims == NULL || claims->failed || claims->rows == NULL || claims->count == 0 ||
        claims->count > SIZE_MAX / sizeof(size_t) - 1) return false;
    size_t n = claims->count, edges = 0, terminal_at = 0, read_at = 0;
    size_t *offset = calloc(n + 1, sizeof(*offset));
    size_t *cursor = calloc(n, sizeof(*cursor));
    size_t *queue = calloc(n, sizeof(*queue));
    unsigned char *contains = calloc(n, sizeof(*contains));
    size_t *parents = NULL;
    bool ok = false;
    if (offset == NULL || cursor == NULL || queue == NULL || contains == NULL) goto done;
    for (size_t p = 0; p < n; p++) {
        const FunctionParamFlowIndexClaim *row = &claims->rows[p];
        if (row->child_count != 0 && (row->children == NULL ||
            row->child_claim_ordinals == NULL)) goto done;
        for (size_t c = 0; c < row->child_count; c++) if (row->children[c] != NULL) {
            size_t child = row->child_claim_ordinals[c];
            if (child >= n || claims->rows[child].node != row->children[c] ||
                offset[child + 1] == SIZE_MAX || edges == SIZE_MAX) goto done;
            offset[child + 1]++; edges++;
        }
    }
    if (edges > SIZE_MAX / sizeof(*parents)) goto done;
    for (size_t i = 1; i <= n; i++) {
        if (offset[i] > SIZE_MAX - offset[i - 1]) goto done;
        offset[i] += offset[i - 1];
    }
    if (offset[n] != edges) goto done;
    parents = edges == 0 ? NULL : malloc(edges * sizeof(*parents));
    if (edges != 0 && parents == NULL) goto done;
    memcpy(cursor, offset, n * sizeof(*cursor));
    for (size_t p = 0; p < n; p++) {
        const FunctionParamFlowIndexClaim *row = &claims->rows[p];
        for (size_t c = 0; c < row->child_count; c++) if (row->children[c] != NULL) {
            size_t child = row->child_claim_ordinals[c];
            if (cursor[child] >= offset[child + 1]) goto done;
            parents[cursor[child]++] = p;
        }
    }
    size_t head = 0, tail = 0;
    for (size_t i = 0; i < n; i++) {
        const FunctionParamFlowIndexClaim *row = &claims->rows[i];
        if (row->shape != AST_IDENTIFIER || row->binding != risk->binding_id) continue;
        if (offset[i] == offset[i + 1] || tail == n || !row->semantic_promoted ||
            !row->snapshot_semantic_complete || !row->value_ready || row->value_meta)
            goto done;
        contains[i] = 1; queue[tail++] = i;
        if (ctx != NULL && semantic_param_publication_binding(ctx, row->node) !=
            risk->binding_id) goto done;
    }
    while (head < tail) {
        size_t child = queue[head++];
        for (size_t e = offset[child]; e < offset[child + 1]; e++) {
            size_t parent = parents[e];
            if (contains[parent]) continue;
            if (tail == n) goto done;
            contains[parent] = 1; queue[tail++] = parent;
        }
    }
    size_t definition_count = 0, owned_rebindings = 0;
    for (size_t i = 0; i < n; i++) {
        const FunctionParamFlowIndexClaim *row = &claims->rows[i];
        const ASTNode *node = row->node;
        if (node == risk->definition) {
            if (++definition_count != 1 || row->id != risk->binding_id ||
                row->shape != AST_LET_DECL || row->child_count != 2 ||
                row->children[0] != risk->initializer || row->local_alias) goto done;
        } else if (row->id == risk->binding_id && row->shape == AST_LET_DECL) goto done;
        if (node == ast_func_body(risk->caller) && row->id != risk->body_id) goto done;
        if (row->shape == AST_CALL) {
            uint32_t kind = 0, receiver = 0, source = 0;
            bool effect = ast_call_semantic_collection_effect(node, &kind, &receiver, &source);
            if (effect != row->collection_effect_present ||
                kind != row->collection_effect_kind ||
                receiver != row->collection_effect_receiver ||
                source != row->collection_effect_source) goto done;
            if (effect && (receiver == risk->binding_id || source == risk->binding_id) &&
                (kind != PGY_COLLECTION_EFFECT_SHALLOW_MUTATION ||
                    receiver != risk->binding_id || source != 0 ||
                    ast_call_arg_count(node) != 2 ||
                    ast_call_argument(node, 0) == NULL ||
                    ast_call_argument(node, 0)->type != AST_IDENTIFIER ||
                    ast_identifier_binding_syntax_id(ast_call_argument(node, 0)) !=
                        risk->binding_id || !row->private_array_push)) goto done;
        }
        if (!contains[i]) continue;
        switch (row->shape) {
        case AST_FUNC_DECL: case AST_LAMBDA_EXPR: case AST_ASYNC_BLOCK:
        case AST_SPAWN_EXPR: case AST_PARALLEL_BLOCK: case AST_DEFER_STMT:
        case AST_EVENT_SUBSCRIBE: case AST_EVENT_UNSUBSCRIBE:
        case AST_EVENT_INVOKE: case AST_TRANSACTION_BLOCK:
        case AST_CHANNEL_SEND: case AST_GIVE_STMT: case AST_UNSAFE_BLOCK:
            goto done;
        case AST_ASSIGNMENT:
            if (row->child_count < 2 || row->child_claim_ordinals[0] >= n)
                goto done;
            if (contains[row->child_claim_ordinals[0]]) {
                /* This is a copy-plan premise only. A changed descriptor
                 * never receives the original nonowner receipt. Require an
                 * independent replacement and keep every other history
                 * check, including discarded transfers and captures. */
                if (!copy_rebound_uses || ctx == NULL || row->child_count != 2)
                    goto done;
                const ASTNode *replacement = row->children[1];
                uint32_t builtin = 0;
                bool depends = true, retains = true;
                SemanticPublishedValue value =
                    semantic_param_publication_value(ctx, replacement);
                bool independent = ctx != NULL && replacement != NULL &&
                    replacement->type == AST_CALL &&
                    ast_call_semantic_callee_builtin_kind(replacement, &builtin) &&
                    builtin == BUILTIN_CLONE &&
                    ast_call_semantic_callee_is_stdlib(replacement) &&
                    ast_call_arg_count(replacement) == 1 && value.ok && !value.meta &&
                    nonowner_array_type(value.type) &&
                    semantic_param_publication_clone_independent(ctx, value.type) &&
                    semantic_param_publication_checked_result_relation(ctx,
                        replacement, 0, &depends, &retains) && !depends && !retains;
                if (!independent ||
                    row->children[0] == NULL ||
                    row->children[0]->type != AST_IDENTIFIER ||
                    ast_identifier_binding_syntax_id(row->children[0]) !=
                        risk->binding_id)
                    goto done;
                owned_rebindings++;
                continue;
            }
            break;
        default: break;
        }
        for (size_t c = 0; c < row->child_count; c++) {
            const ASTNode *child = row->children[c];
            if (child == NULL || child->type != AST_IDENTIFIER ||
                ast_identifier_binding_syntax_id(child) != risk->binding_id) continue;
            if (row->shape == AST_ARRAY_ACCESS && c == 0) {
                if (!nonowner_checked_array_read(ctx, row)) goto done;
            } else if (row->shape == AST_CALL) {
                if (!nonowner_checked_call(ctx, risk, claims, row, c,
                    seal, &terminal_at, &read_at)) goto done;
            } else goto done;
        }
    }
    if ((copy_rebound_uses && owned_rebindings == 0) ||
        definition_count != 1 || (seal ? terminal_at != 0 :
        terminal_at != risk->sealed_terminals) ||
        (!seal && risk->terminal_count != risk->sealed_terminals) ||
        (seal ? read_at != risk->read_count :
            read_at != risk->sealed_reads) ||
        (!seal && risk->read_count != risk->sealed_reads)) goto done;
    ok = true;
done:
    free(offset); free(cursor); free(queue); free(contains); free(parents);
    return ok;
}

bool semantic_indexed_string_nonowner_prepare(SemanticContext *ctx,
    IndexedStringNonownerRisk *risk)
{
    if (ctx == NULL || ctx->has_error || risk == NULL || risk->prepared ||
        risk->claims != NULL || risk->terminal_count != 0 || risk->terminals != NULL ||
        risk->read_count != 0 || risk->reads != NULL || risk->sealed_reads != 0 ||
        risk->use_count == 0 || risk->use_count > risk->use_capacity ||
        !semantic_param_publication_inputs_ready(ctx) ||
        !semantic_param_publication_routine_inputs_current(ctx, risk->caller, true) ||
        !nonowner_birth_current(ctx, risk)) return false;
    SlotFunctionLookup lookup = {ctx, ctx->program_root};
    FunctionParamFlowSummaryStore *store = function_param_flow_store_get(&lookup);
    FunctionParamFlowProgramPointIndex *index = NULL;
    if (store == NULL || store->failed || store->solving || store->validating_current ||
        !function_param_flow_program_point_index_build(store,
            (ASTNode *)risk->caller, &index) || index == NULL ||
        index->function_decl != risk->caller || index->function_id != risk->caller_id)
        return false;
    risk->claims = index->claims;
    risk->sealed_uses = risk->use_count;
    if (!nonowner_uses_current(ctx, risk, risk->claims) ||
        !nonowner_history(ctx, risk, risk->claims, true, false)) {
        free(risk->terminals); risk->terminals = NULL;
        risk->terminal_count = risk->terminal_capacity = 0;
        free(risk->reads); risk->reads = NULL;
        risk->read_count = risk->read_capacity = risk->sealed_reads = 0;
        risk->sealed_uses = 0;
        risk->claims = NULL;
        return false;
    }
    risk->sealed_terminals = risk->terminal_count;
    risk->sealed_reads = risk->read_count;
    risk->prepared = true;
    return true;
}

bool semantic_indexed_string_nonowner_current(SemanticContext *ctx,
    const IndexedStringNonownerRisk *risk)
{
    bool previous;
    if (risk == NULL || !risk->prepared || risk->claims == NULL ||
        risk->sealed_terminals != risk->terminal_count ||
        risk->sealed_uses != risk->use_count ||
        risk->terminal_count > risk->terminal_capacity ||
        (risk->terminal_count != 0 && risk->terminals == NULL) ||
        risk->read_count != risk->sealed_reads ||
        risk->read_count > risk->read_capacity ||
        (risk->read_count != 0 && risk->reads == NULL) ||
        !function_param_flow_current_begin(ctx, &previous)) return false;
    bool ok = false;
    FunctionParamFlowSummaryStore *store = ctx->function_param_flow_summaries;
    if (!nonowner_birth_current(ctx, risk) ||
        !semantic_param_publication_routine_inputs_current(ctx, risk->caller, true)) goto done;
    for (size_t i = 0; i < store->program_point_index_count; i++) {
        FunctionParamFlowProgramPointIndex *index = &store->program_point_indexes[i];
        if (index->function_id != risk->caller_id) continue;
        if (index->function_decl != risk->caller || index->claims != risk->claims ||
            !function_param_flow_index_roots_current(index) ||
            !function_param_flow_index_claims_current(ctx, index)) break;
        ok = nonowner_uses_current(ctx, risk, risk->claims) &&
            nonowner_history(ctx, (IndexedStringNonownerRisk *)risk,
            risk->claims, false, false);
        break;
    }
done:
    function_param_flow_current_end(ctx, previous);
    return ok;
}

bool semantic_indexed_string_nonowner_syntax_current(
    const IndexedStringNonownerRisk *risk)
{
    if (risk == NULL || !risk->prepared || !nonowner_birth_syntax(risk) ||
        risk->claims == NULL ||
        risk->terminal_count != risk->sealed_terminals ||
        risk->terminal_count > risk->terminal_capacity ||
        (risk->terminal_count != 0 && risk->terminals == NULL) ||
        risk->read_count != risk->sealed_reads ||
        risk->read_count > risk->read_capacity ||
        (risk->read_count != 0 && risk->reads == NULL) ||
        !function_param_flow_syntax_claims_current(NULL, risk->claims)) return false;
    return nonowner_uses_current(NULL, risk, risk->claims) &&
        nonowner_history(NULL, (IndexedStringNonownerRisk *)risk,
        risk->claims, false, false);
}

void semantic_indexed_string_nonowner_destroy(IndexedStringNonownerRisk *risk)
{
    if (risk == NULL) return;
    free(risk->binding_name);
    free(risk->terminals);
    free(risk->uses);
    free(risk->reads);
    free(risk);
}

bool semantic_indexed_string_nonowner_receipts(SemanticContext *ctx, bool prepare)
{
    bool ready = ctx != NULL && semantic_param_publication_ready(ctx);
    if (ctx == NULL || ctx->has_error || !ready) {
        if (getenv("PGY_DEBUG_SEMANTIC_TIMING") != NULL)
            fprintf(stderr,
                "[semantic timing] nonowner_receipts=guard ctx=%d error=%d ready=%d copies=%zu stores=%zu\n",
                ctx != NULL ? 1 : 0,
                ctx != NULL && ctx->has_error ? 1 : 0, ready ? 1 : 0,
                ctx != NULL ? ctx->loan_copy_landing_selected_count : 0,
                ctx != NULL ? ctx->string_store_landing_selected_count : 0);
        return false;
    }
    FunctionParamPublicationStore *store = ctx->function_param_publications;
    size_t issued = 0;
    ASTNode *first_landing = NULL;
    for (size_t i = 0; i < store->node_capacity; i++) {
        IndexedStringNonownerRisk *risk = store->nodes[i].indexed_string_nonowner;
        if (risk == NULL) continue;
        bool uncovered = false;
        if (prepare && store->indexed_string_nonowner_count != 0 &&
            nonowner_resolved_by_transfer_or_owned_after_selected_edges(
                ctx, risk, &uncovered)) {
            store->nodes[i].indexed_string_nonowner = NULL;
            store->indexed_string_nonowner_count--;
            semantic_indexed_string_nonowner_destroy(risk);
            continue;
        }
        if (uncovered) {
            /* The receiver owns payloads a Slice view lends: each use that
             * may keep one lands an independent copy, and the next analysis
             * checks it again. */
            ASTNode *landing = NULL;
            if (semantic_indexed_string_nonowner_select_view_copies(ctx, risk,
                    &landing)) {
                if (first_landing == NULL) first_landing = landing;
                continue;
            }
            semantic_error_with_hints(ctx, PGY_CODE_SEM_BORROW_ESCAPE,
                PGY_CAUSE_BORROW_ESCAPE, PGY_FIX_USE_MOVE_OR_RETAIN_BINDING,
                landing != NULL ? landing : (ASTNode *)risk->definition,
                "A String that may name an owned element of '%s' has no independent copy",
                risk->binding_name != NULL ? risk->binding_name : "<array>");
            return false;
        }
        bool prepared = !prepare ||
            semantic_indexed_string_nonowner_prepare(ctx, risk);
        if (!prepared && prepare) {
            ASTNode *landing = NULL;
            if (nonowner_select_owned_pushes(ctx, risk, &landing)) {
                /* The deferred landing diagnostic deliberately leaves the
                 * context usable for discovery. Select every exact current
                 * risk before emitting it so one compiler analysis lands the
                 * complete publication generation, not one routine at a
                 * time. The reloaded AST remains the only proof that any
                 * selected shallow push became an owned store. */
                if (first_landing == NULL) first_landing = landing;
                continue;
            }
            /* Permission to rebind an empty Array is not a lifetime proof.
             * If its complete history cannot exclude it as a payload owner,
             * land independent Strings at every exact use instead. This
             * failed generation only selects copies; the reloaded AST and
             * ordinary source-lifetime checks must admit the next one. */
            SlotFunctionLookup lookup = {ctx, ctx->program_root};
            FunctionParamFlowSummaryStore *flow =
                function_param_flow_store_get(&lookup);
            FunctionParamFlowProgramPointIndex *index = NULL;
            bool uses_current = flow != NULL && !flow->failed &&
                !flow->solving && !flow->validating_current &&
                nonowner_birth_current(ctx, risk) &&
                semantic_param_publication_routine_inputs_current(
                    ctx, risk->caller, true) &&
                function_param_flow_program_point_index_build(flow,
                    (ASTNode *)risk->caller, &index) && index != NULL &&
                index->function_decl == risk->caller &&
                index->function_id == risk->caller_id &&
                index->claims != NULL && !index->claims->failed &&
                risk->use_count != 0 && risk->uses != NULL &&
                risk->use_count <= risk->use_capacity;
            for (size_t u = 0; uses_current && u < risk->use_count; u++)
                uses_current = nonowner_promoted_use_current(ctx, risk,
                    index->claims, &risk->uses[u]) &&
                    nonowner_raw_use_current(ctx, &risk->uses[u]) &&
                    semantic_loan_copy_landing_carrier_copies(
                        ctx, risk->uses[u].value);
            if (uses_current && nonowner_history(ctx, risk,
                    index->claims, true, true)) {
                bool selected = true;
                for (size_t u = 0; u < risk->use_count; u++)
                    if (!semantic_loan_copy_landing_select_string(
                            ctx, risk->uses[u].value)) selected = false;
                if (selected) {
                    if (first_landing == NULL)
                        first_landing = (ASTNode *)risk->uses[0].value;
                    continue;
                }
            }
        }
        if (issued == SIZE_MAX || !prepared ||
            !semantic_indexed_string_nonowner_current(ctx, risk)) {
            if (getenv("PGY_DEBUG_SEMANTIC_TIMING") != NULL) {
                fprintf(stderr,
                    "[semantic timing] nonowner_receipts=failure binding=%u name=%s line=%d prepared=%d issued=%zu uses=%zu copies=%zu stores=%zu\n",
                    risk->binding_id,
                    risk->binding_name != NULL ? risk->binding_name : "<none>",
                    risk->definition != NULL ? risk->definition->line : 0,
                    prepared ? 1 : 0, issued, risk->use_count,
                    ctx->loan_copy_landing_selected_count,
                    ctx->string_store_landing_selected_count);
                for (size_t u = 0; u < risk->use_count; u++)
                    fprintf(stderr,
                        "[semantic timing] nonowner_use binding=%u value=%u sink=%u actual=%zu selected_value=%d selected_sink=%d\n",
                        risk->binding_id, risk->uses[u].value_id,
                        risk->uses[u].sink_id,
                        risk->uses[u].actual_ordinal,
                        semantic_loan_copy_landing_selected(
                            ctx, risk->uses[u].value) ? 1 : 0,
                        semantic_loan_copy_landing_selected(
                            ctx, risk->uses[u].sink) ? 1 : 0);
            }
            semantic_error_with_hints(ctx, PGY_CODE_SEM_BORROW_ESCAPE,
                PGY_CAUSE_BORROW_ESCAPE, PGY_FIX_USE_MOVE_OR_RETAIN_BINDING,
                (ASTNode *)risk->definition,
                "An excluded String payload owner has no current non-owning history proof");
            return false;
        }
        issued++;
    }
    if (first_landing != NULL) {
        semantic_loan_copy_landing_error_with_hints(ctx,
            PGY_CODE_SEM_BORROW_ESCAPE, PGY_CAUSE_BORROW_ESCAPE,
            PGY_FIX_USE_MOVE_OR_RETAIN_BINDING, first_landing,
            "A String use without a complete exclusion proof requires an independent owned copy");
        return false;
    }
    if (issued != store->indexed_string_nonowner_count) {
        semantic_error_with_hints(ctx, PGY_CODE_SEM_BORROW_ESCAPE,
            PGY_CAUSE_BORROW_ESCAPE, PGY_FIX_USE_MOVE_OR_RETAIN_BINDING,
            ctx->program_root, "A String non-owning risk receipt was withdrawn");
        return false;
    }
    return true;
}
