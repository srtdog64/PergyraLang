#include "function_param_flow_backing_dependencies_shared.h"
static const uint64_t *backing_origin_impl(ReturnedBacking *state,
    ASTNode *node)
{
    if (node == NULL || state->fact->analysis_unsupported) return NULL;
    /* A copy assumed made reads its source as its Clone would, and holds
     * storage of its own. */
    for (size_t c = 0; state->copied != NULL && node != state->copy_source && c < state->copied->count; c++) {
        if (state->copied->at[c] != node) continue;
        static const uint64_t fresh = 0;
        const ASTNode *outer = state->copy_source;
        state->copy_source = node;
        const uint64_t *read = backing_origin(state, node);
        state->copy_source = outer;
        return read == NULL ? NULL : &fresh;
    }
    if (state->checking_declared_result) {
        uint64_t destinations = 0;
        backing_destination_value_at(state, node, &destinations, node->type == AST_MEMBER_ACCESS);
        if (!state->fact->complete || destinations != 0) { state->fact->complete = false; return NULL; }
    }
    if (node != state->loan_seed &&
        (node->type == AST_STRING || node->type == AST_NUMBER || node->type == AST_BOOLEAN)) {
        /* Pure leaves have no input backing; shared claims own their currency. */
        static const uint64_t zero = 0;
        if (state->fact->origin_count != 1 || state->fact->origin_words != 1 ||
            ast_node_stable_id(node) == 0 ||
            !function_param_flow_claim_record(state->store->ctx, state->fact->claims, node)) {
            state->fact->complete = false; return NULL;
        }
        return &zero;
    }
    if (node != state->loan_seed &&
        (semantic_param_publication_value_is_physical_scalar(
            state->store->ctx, node) || backing_storage_free_enum(state,
                semantic_param_publication_value(state->store->ctx, node)))) {
        /* A primitive or storage-free enum can read owned storage, but the
         * resulting value does not retain that storage. The consumer walk
         * still visits its operands and applies every call effect. */
        static const uint64_t zero = 0;
        if (ast_node_stable_id(node) == 0 ||
            !function_param_flow_claim_record(state->store->ctx,
                state->fact->claims, node)) {
            state->fact->complete = false;
            return NULL;
        }
        return &zero;
    }
    if (node != state->loan_seed && node->type == AST_IDENTIFIER) {
        /* A leaf needs the current claim and binding, but not a second
         * per-frame expression row. Return the read's one-bit snapshot:
         * later binding growth must not mutate an earlier expression value. */
        static const uint64_t zero = 0, one = 1;
        FunctionParamFlowBackingFact *fact = state->fact;
        SemanticPublishedValue value = semantic_param_publication_value(state->store->ctx, node);
        uint32_t binding = semantic_param_publication_binding(state->store->ctx, node);
        if (fact->origin_count != 1 || fact->origin_words != 1 ||
            ast_node_stable_id(node) == 0 ||
            !function_param_flow_claim_record(state->store->ctx, fact->claims, node)) {
            fact->complete = false; return NULL;
        }
        if (semantic_param_publication_slot_token_operand(state->store->ctx, node) ||
            (value.ok && (value.meta || value.origin_ready))) return &zero;
        if (!value.ok || binding == 0) { fact->complete = false; return NULL; }
        FunctionParamFlowBackingBinding *source = backing_identifier_row(state, node);
        if (source == NULL && (backing_storage_free_enum(state, value) ||
                backing_unit_variant(state, value, binding))) return &zero;
        if (source == NULL) { fact->complete = false; return NULL; }
        source->origin_read_epoch = fact->epoch;
        uint64_t bits = source->origins[0];
        if ((bits & ~UINT64_C(1)) != 0) { fact->complete = false; return NULL; }
        return bits == 0 ? &zero : &one;
    }
    size_t at = backing_node(state, node);
    if (at == SIZE_MAX || !backing_work(state, at)) return NULL;
    FunctionParamFlowBackingFact *fact = state->fact;
    uint64_t *origins = fact->nodes[at].origins;
    if (fact->nodes[at].origin_epoch == fact->epoch) return origins;
    fact->nodes[at].origin_epoch = fact->epoch;
    FunctionParamFlowResultPath carried_path = {0};
    if (fact->nodes[at].origin_path != NULL)
        function_param_flow_result_path_clear(fact->nodes[at].origin_path);
    fact->nodes[at].origin_path_epoch = fact->epoch;
    if (node == state->loan_seed) {
        state->loan_seed_seen = true;
        backing_merge(state->fact->origin_words, origins, &(uint64_t){1});
        carried_path.present = true;
        if (!backing_node_origin_path_publish(state, at, &carried_path))
            fact->complete = false;
        return origins;
    }
    if (node->type == AST_CAST) {
        if (!semantic_param_publication_checked_numeric_cast(state->store->ctx, node)) { fact->complete = false; return NULL; }
        (void)backing_origin(state, ast_cast_operand(node));
        return origins;
    }
    const uint64_t *receiver_return = NULL;
    if (node->type == AST_CALL) {
        ASTNode *receiver = NULL;
        ASTNode *direct = semantic_param_publication_direct_callee(state->store->ctx, node);
        /* An intent's value is its Bool verdict; the consumer walk applies
         * its effect on the arguments. */
        if (direct == NULL && semantic_param_publication_intent_callee(state->store->ctx, node) != NULL) {
            if (semantic_param_publication_value_is_physical_scalar(state->store->ctx, node)) return origins;
            fact->complete = false; return NULL;
        }
        if ((direct == NULL && ast_call_semantic_callee_declared_callable(node) &&
             !semantic_param_publication_bodyless_selected_call_current(state->store->ctx, node)) ||
            (direct != NULL && !semantic_param_publication_instance_receiver(state->store->ctx, node, &receiver))) {
            fact->complete = false; return NULL;
        }
        if (receiver != NULL) {
            const uint64_t *bits = backing_origin(state, receiver);
            if (bits == NULL) { fact->complete = false; return NULL; }
            if (backing_any_origin(state, bits) && !function_param_flow_receiver_independent(state, node)) {
                size_t entry = backing_receiver_summary(state, node, receiver);
                if (entry == SIZE_MAX) { fact->complete = false; return NULL; }
                unsigned outward_effects = SLOT_PARAM_SUMMARY_NONE;
                if (!function_param_flow_entry_outward_effects_current(
                        state->store, entry, &outward_effects)) {
                    fact->complete = false;
                    return NULL;
                }
                if ((outward_effects & SLOT_PARAM_SUMMARY_RETURN_ESCAPE) != 0) {
                    receiver_return = bits;
                    /* The older projection walk did not expose receiver
                     * placement.  Keep that edge whole until its typed
                     * receiver ABI publishes an exact result path. */
                    carried_path.present = true;
                    carried_path.count = 0;
                }
            }
        }
    }
    SemanticPublishedValue value = semantic_param_publication_value(state->store->ctx, node);
    if (value.ok && (value.meta || value.origin_ready)) return origins;
    if (semantic_param_publication_checked_local_owner_constructor(state->store->ctx, node)) return origins;
    if (node->type == AST_CALL && semantic_typed_map_query_result_independent(state->store->ctx, node)) return origins;
    switch (node->type) {
    case AST_MEMBER_ACCESS:
        if (!semantic_param_publication_checked_unit_enum_selection(state->store->ctx, node)) {
            const uint64_t *bits = backing_origin(state, ast_member_object(node));
            bool current = false, carries = false;
            FunctionParamFlowResultPath selected = {0};
            if (bits != NULL && backing_any_origin(state, bits) &&
                !backing_member_origin_path(state, node, &selected, &current,
                    &carries)) {
                fact->complete = false;
                break;
            }
            if (bits != NULL && (!current || carries))
                backing_merge(state->fact->origin_words, origins, bits);
            if (bits != NULL && backing_any_origin(state, bits) &&
                (!current || carries)) {
                FunctionParamFlowResultPath member_path = selected;
                if (!current) {
                    function_param_flow_result_path_clear(&member_path);
                    member_path.present = true;
                }
                if (!function_param_flow_result_path_join(&carried_path,
                        &member_path)) fact->complete = false;
            }
        }
        break;
    case AST_ARRAY_ACCESS: {
        const uint64_t *bits = backing_origin(state,
            ast_array_access_array(node));
        if (bits != NULL) backing_merge(state->fact->origin_words, origins, bits);
        if (bits != NULL && backing_any_origin(state, bits))
            carried_path.present = true;
        break;
    }
    /* `a ?? b` is what the Option on the left holds, or the value on the
     * right. */
    case AST_BINARY:
        if (ast_binary_operator(node).type != TOKEN_COALESCE) { fact->complete = false; break; }
        for (size_t side = 0; side < 2; side++) {
            const uint64_t *bits = backing_origin(state, side == 0 ? ast_binary_left(node) : ast_binary_right(node));
            if (bits == NULL) { fact->complete = false; break; }
            backing_merge(state->fact->origin_words, origins, bits);
            if (backing_any_origin(state, bits)) carried_path.present = true;
        }
        break;
    case AST_STRING: case AST_NUMBER: case AST_BOOLEAN: break;
    case AST_CALL:
        /* A function value returns none of its arguments' storage
         * (function_value_borrow_owner). */
        if (ast_call_semantic_callee_value_binding_id(node) != 0) break;
        if (function_param_flow_backing_unsupported_call(state->store, fact, node)) break;
        if (receiver_return != NULL) backing_merge(state->fact->origin_words, origins, receiver_return);
        ASTNode *viewed = semantic_param_publication_slice_view_receiver(state->store->ctx, node);
        if (viewed != NULL) {
            /* A Slice view is the receiver's storage. */
            const uint64_t *bits = backing_origin(state, viewed);
            if (bits == NULL) { fact->complete = false; break; }
            backing_merge(state->fact->origin_words, origins, bits);
            if (backing_any_origin(state, bits)) carried_path.present = true;
            break;
        }
        PublishedNode *published = publication_result_current(
            state->store->ctx, node);
        const SemanticNominalResultSnapshot *nominal = published != NULL
            ? published->nominal_result : NULL;
        bool nominal_current = nominal != NULL &&
            semantic_nominal_result_snapshot_current(state->store->ctx,
                node, nominal) &&
            nominal->field_count == ast_call_arg_count(node);
        for (size_t i = 0; i < ast_call_arg_count(node); i++) {
            if (!semantic_param_publication_checked_argument(state->store->ctx, node, i)) { fact->complete = false; break; }
            const uint64_t *bits = backing_origin(state, ast_call_argument(node, i));
            if (bits == NULL || !backing_any_origin(state, bits)) continue;
            ASTNode *callee = semantic_param_publication_callee(state->store->ctx, node, i);
            if (callee == NULL) {
                if (function_param_flow_backing_unsupported_call(state->store, fact, node)) break;
                bool depends = true, retains = true;
                bool relation = semantic_param_publication_checked_backing_relation(state->store->ctx, node, i, &depends, &retains);
                if (!relation || depends) {
                    backing_merge(state->fact->origin_words, origins, bits);
                    FunctionParamFlowResultPath result_argument_path = {0};
                    if (nominal_current &&
                        backing_value_origin_path(state,
                            ast_call_argument(node, i),
                            &result_argument_path) &&
                        result_argument_path.present) {
                        FunctionParamFlowResultPath selected = {0};
                        if (!function_param_flow_result_path_prepend(
                                nominal->fields[i].field_id,
                                &result_argument_path, &selected) ||
                            !function_param_flow_result_path_join(
                                &carried_path, &selected))
                            fact->complete = false;
                    } else {
                        carried_path.present = true;
                        carried_path.count = 0;
                    }
                }
                /* A current nominal snapshot is the exact retention
                 * relation: argument i becomes field i of the result.  It is
                 * not an unmodelled call merely because no generic backing
                 * relation row exists for a constructor. */
                bool unmodelled_retention = (!relation || retains) &&
                    !nominal_current &&
                    !semantic_param_publication_argument_borrowed_for_call(state->store->ctx, node, i) &&
                    !semantic_typed_map_query_receiver_read(state->store->ctx, node, i);
                if (unmodelled_retention) fact->complete = false;
            } else {
                size_t formal = 0;
                if (!semantic_param_publication_formal_for_actual(
                        state->store->ctx, node, i, &formal)) {
                    fact->complete = false;
                    break;
                }
                unsigned outward_effects = SLOT_PARAM_SUMMARY_NONE;
                bool owned_sink =
                    semantic_param_publication_owned_sink_formal_current(
                        state->store->ctx, callee, formal);
                bool outward_ready = owned_sink ||
                    function_param_flow_callee_outward_effects_current(
                        &state->lookup, node, i, &outward_effects);
                bool relation_ready = owned_sink ||
                    function_param_flow_callee_relation_ready(
                        &state->lookup, node, i);
                if (owned_sink)
                    outward_effects = SLOT_PARAM_SUMMARY_CALL_ESCAPE;
                if (!relation_ready)
                    function_param_flow_callee_unfinished(&state->lookup, node, i, fact);
                else if (!outward_ready) {
                    fact->complete = false;
                    break;
                }
                /* A recursive edge can answer with its previous-pass mask while
                 * its backing relation is still pending.  Record that edge, but
                 * do not make the provisional mask a monotone frame fact.  The
                 * next closure pass consumes the effect once the relation is
                 * complete. */
                if (relation_ready && outward_ready &&
                    (outward_effects & SLOT_PARAM_SUMMARY_RETURN_ESCAPE) != 0) {
                    backing_merge(state->fact->origin_words, origins, bits);
                    FunctionParamFlowResultPath selected = {0};
                    if (!function_param_flow_call_result_path_current(
                            state->store, node, i, &selected) ||
                        !selected.present) {
                        carried_path.present = true;
                        carried_path.count = 0;
                    }
                    if (selected.present &&
                        !function_param_flow_result_path_join(&carried_path,
                            &selected)) {
                        fact->complete = false;
                    }
                }
            }
        }
        break;
    case AST_ARRAY_LITERAL: case AST_TUPLE_LITERAL:
        for (size_t i = 0; i < (node->type == AST_ARRAY_LITERAL ? ast_array_literal_count(node) : ast_tuple_literal_count(node)); i++) {
            const uint64_t *bits = backing_origin(state, node->type == AST_ARRAY_LITERAL ? ast_array_literal_element(node, i) : ast_tuple_literal_element(node, i));
            if (bits != NULL) backing_merge(state->fact->origin_words, origins, bits);
            if (bits != NULL && backing_any_origin(state, bits))
                carried_path.present = true;
        }
        break;
    /* A parallel join gives primitive values only: its result is a fresh
     * Array of them or one folded value, holding no input storage. */
    case AST_PARALLEL_BLOCK: if (!ast_parallel_is_join_form(node)) fact->complete = false; break;
    default: fact->complete = false; break;
    }
    if (backing_any_origin(state, origins)) {
        if (!carried_path.present) {
            /* Missing placement never grants sibling distinction. */
            carried_path.present = true;
            carried_path.count = 0;
        }
        if (!backing_node_origin_path_publish(state, at, &carried_path))
            fact->complete = false;
    }
    return origins;
}

const uint64_t *backing_origin(ReturnedBacking *state, ASTNode *node)
{
    return backing_origin_impl(state, node);
}

/* A returned ref loan is normally allowed to remain a loan.  An explicit
 * Clone is different: if its checked result still depends on the argument,
 * treating the result as owned would break the Clone contract.  Trace only
 * the sealed local/value relation that carries this frame's origin; do not
 * reopen the program root or infer a second call graph. */
bool backing_value_contains_dependent_clone(ReturnedBacking *state,
    ASTNode *value, size_t depth)
{
    FunctionParamFlowIndexClaims *claims = state != NULL && state->fact != NULL
        ? state->fact->claims : NULL;
    if (state == NULL || value == NULL || claims == NULL ||
        depth > claims->count + 1)
        return false;
    switch (value->type) {
    case AST_IDENTIFIER: {
        uint32_t binding = semantic_param_publication_binding(
            state->store->ctx, value);
        ASTNode *definition = NULL;
        for (size_t i = 0; i < claims->count; i++) {
            ASTNode *candidate = claims->rows[i].node;
            if (candidate == NULL || candidate->type != AST_LET_DECL ||
                binding == 0 || ast_node_stable_id(candidate) != binding)
                continue;
            if (definition != NULL && definition != candidate)
                return false;
            definition = candidate;
        }
        return definition != NULL &&
            backing_value_contains_dependent_clone(state,
                ast_let_initializer(definition), depth + 1);
    }
    case AST_CALL: {
        uint32_t builtin = 0;
        bool clone = ast_call_semantic_callee_builtin_kind(value, &builtin) &&
            builtin == BUILTIN_CLONE;
        for (size_t p = 0; p < ast_call_arg_count(value); p++) {
            bool depends = false, retains = true;
            if (!semantic_param_publication_checked_backing_relation(
                    state->store->ctx, value, p, &depends, &retains) ||
                !depends)
                continue;
            if (clone && p == 0 && !retains)
                return true;
            if (backing_value_contains_dependent_clone(state,
                    ast_call_argument(value, p), depth + 1))
                return true;
        }
        return false;
    }
    case AST_MEMBER_ACCESS:
        return backing_value_contains_dependent_clone(state,
            ast_member_object(value), depth + 1);
    case AST_ARRAY_ACCESS:
        return backing_value_contains_dependent_clone(state,
            ast_array_access_array(value), depth + 1);
    case AST_CAST:
        return backing_value_contains_dependent_clone(state,
            ast_cast_operand(value), depth + 1);
    case AST_ARRAY_LITERAL:
        for (size_t i = 0; i < ast_array_literal_count(value); i++)
            if (backing_value_contains_dependent_clone(state,
                    ast_array_literal_element(value, i), depth + 1))
                return true;
        return false;
    case AST_TUPLE_LITERAL:
        for (size_t i = 0; i < ast_tuple_literal_count(value); i++)
            if (backing_value_contains_dependent_clone(state,
                    ast_tuple_literal_element(value, i), depth + 1))
                return true;
        return false;
    default:
        return false;
    }
}
/* A match binding names a part of the matched value, so it is a local that
 * carries the value's storage. A unit variant or literal pattern binds
 * nothing; any other pattern shape is not followed. */
void backing_match_bindings(ReturnedBacking *state, ASTNode *pattern, ASTNode *subject, const uint64_t *bits)
{
    size_t count = 0;
    if (pattern == NULL) return;
    if (pattern->type == AST_CALL) count = ast_call_arg_count(pattern);
    else if (pattern->type == AST_IDENTIFIER) count = 1;
    else if (pattern->type != AST_MEMBER_ACCESS && pattern->type != AST_NUMBER &&
             pattern->type != AST_STRING && pattern->type != AST_BOOLEAN) { state->fact->complete = false; return; }
    for (size_t a = 0; a < count; a++) {
        ASTNode *binding = pattern->type == AST_CALL ? ast_call_argument(pattern, a) : pattern;
        uint32_t id = binding != NULL && binding->type == AST_IDENTIFIER ? ast_node_stable_id(binding) : 0;
        if (pattern->type == AST_IDENTIFIER && ast_identifier_binding_syntax_id(binding) != id) return;
        if (id == 0 || ast_identifier_binding_syntax_id(binding) != id) { state->fact->complete = false; return; }
        FunctionParamFlowBackingBinding *row = backing_binding(state, id, true);
        if (row == NULL) { state->fact->complete = false; return; }
        row->local = true;
        backing_destination_alias(state, subject, id);
        row = backing_binding(state, id, false);
        if (row != NULL && bits != NULL) {
            bool grew = backing_merge(state->fact->origin_words, row->origins, bits);
            state->fact->changed |= grew && row->origin_read_epoch == state->fact->epoch;
            if (backing_any_origin(state, bits)) {
                FunctionParamFlowResultPath path = {.present = true};
                if (!backing_path_merge(state, row, &path)) return;
            }
        }
    }
}
