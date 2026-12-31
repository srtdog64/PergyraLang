#include "function_param_flow_backing_dependencies_shared.h"
static void backing_consumers_impl(ReturnedBacking *state, ASTNode *node)
{
    if (node == NULL || state->fact->analysis_unsupported) return;
    bool selector = node->type == AST_MEMBER_ACCESS || node->type == AST_ARRAY_ACCESS;
    bool selector_reachable = true;
    bool explicit_unreachable = state->loan_seed == NULL && selector &&
        semantic_param_publication_execution(state->store->ctx, node, &selector_reachable) && !selector_reachable;
    if (state->loan_seed == NULL && (node->type == AST_BINARY || node->type == AST_UNARY ||
        selector) && !explicit_unreachable) {
        bool empty = false;
        if (state->fact->origin_count != 1 || state->fact->origin_words != 1 ||
            !function_param_flow_consumer_empty_current(state->store->ctx,
                state->fact->claims, node, &empty)) { state->fact->complete = false; return; }
        if (empty) return;
    }
    if (node != state->loan_seed &&
        (node->type == AST_STRING || node->type == AST_NUMBER || node->type == AST_BOOLEAN ||
         node->type == AST_IDENTIFIER)) {
        if (state->fact->origin_count != 1 || state->fact->origin_words != 1 ||
            ast_node_stable_id(node) == 0 ||
            !function_param_flow_claim_record(state->store->ctx, state->fact->claims, node))
            state->fact->complete = false;
        else if (node->type == AST_IDENTIFIER) {
            SemanticPublishedValue value = semantic_param_publication_value(state->store->ctx, node);
            if (!value.ok || (!value.meta && semantic_param_publication_binding(state->store->ctx, node) == 0 &&
                !semantic_param_publication_slot_token_operand(state->store->ctx, node)))
                state->fact->complete = false;
        }
        return;
    }
    size_t at = backing_node(state, node);
    if (at == SIZE_MAX || !backing_work(state, at)) return;
    FunctionParamFlowBackingFact *fact = state->fact;
    if (fact->nodes[at].visit_epoch == fact->epoch) return;
    fact->nodes[at].visit_epoch = fact->epoch;
    if (node == state->loan_seed) state->loan_seed_seen = true;
    bool reachable;
    if (semantic_param_publication_execution(state->store->ctx, node, &reachable) && !reachable) return;
    ASTNode *previous_consumer = state->consumer;
    state->consumer = node;
    switch (node->type) {
    case AST_BLOCK:
        for (size_t i = 0; i < ast_block_statement_count(node); i++) backing_consumers(state, ast_block_statement(node, i));
        break;
    case AST_DEFER_STMT: backing_consumers(state, ast_defer_body(node)); break;
    case AST_FOR_LOOP: {
        backing_consumers(state, ast_for_range_start(node));
        backing_consumers(state, ast_for_range_end(node));
        uint32_t binding = ast_node_stable_id(node);
        if (binding == 0 || ast_for_variable(node) == NULL ||
            backing_iteration_binding_row(state, binding) == NULL) {
            fact->complete = false;
            break;
        }
        ASTNode *iterable = ast_for_iterable(node);
        if (iterable != NULL) {
            backing_consumers(state, iterable);
        }
        backing_consumers(state, ast_for_body(node));
        break;
    }
    case AST_WHILE_LOOP: backing_consumers(state, ast_while_condition(node)); backing_consumers(state, ast_while_body(node)); break;
    case AST_WITH_STMT: backing_consumers(state, ast_with_body(node)); break;
    case AST_BREAK: case AST_CONTINUE: break;
    case AST_LET_DESTRUCTURE: case AST_LET_DECL: {
        SemanticPublishedSlotBirth birth;
        if (semantic_param_publication_owned_slot_binding(state->store->ctx, node, &birth)) {
            FunctionParamFlowBackingBinding *slot = backing_binding(state, birth.slot_binding_id, true);
            if (slot != NULL) slot->local = true;
            if (birth.token_type != NULL && birth.token_binding_id != 0) {
                FunctionParamFlowBackingBinding *token = backing_binding(state, birth.token_binding_id, true);
                if (token != NULL) token->local = true;
            }
            ASTNode *initializer = node->type == AST_LET_DECL ? ast_let_initializer(node) : ast_let_destructure_initializer(node);
            backing_consumers(state, initializer);
            break;
        }
        if (node->type != AST_LET_DECL) { fact->complete = false; break; }
        FunctionParamFlowBackingBinding *local = backing_binding(state, ast_node_stable_id(node), true);
        if (local != NULL) local->local = true;
        if (!semantic_param_publication_channel_binding(state->store->ctx, node) &&
            !semantic_param_publication_empty_collection_binding(state->store->ctx, node))
            backing_destination_alias(state, ast_let_initializer(node), ast_node_stable_id(node));
        const uint64_t *bits = backing_origin(state, ast_let_initializer(node));
        local = backing_binding(state, ast_node_stable_id(node), false);
        if (local != NULL && bits != NULL) {
            bool grew = backing_merge(fact->origin_words, local->origins, bits);
            fact->changed |= grew && local->origin_read_epoch == fact->epoch;
            if (backing_any_origin(state, bits)) {
                FunctionParamFlowResultPath path = {0};
                if (!backing_value_origin_path(state, ast_let_initializer(node),
                        &path) || !path.present ||
                    !backing_path_merge(state, local, &path))
                    fact->complete = false;
            }
        }
        backing_consumers(state, ast_let_initializer(node)); break;
    }
    case AST_ASSIGNMENT: {
        ASTNode *target = ast_assignment_target(node);
        if (target != NULL && target->type == AST_IDENTIFIER) backing_destination_alias(state, ast_assignment_value(node), semantic_param_publication_binding(state->store->ctx, target));
        const uint64_t *bits = backing_origin(state, ast_assignment_value(node));
        FunctionParamFlowProgramPointIndex *index;
        bool indexed = function_param_flow_program_point_index_read_sealed(
            state->store, state->decl, &index);
        bool replacement = indexed && function_param_flow_local_replacement(state->store->ctx, index, node);
        bool carried = bits != NULL && state->loan_seed == NULL && (bits[0] & UINT64_C(1)) != 0;
        bool landing_ready = !carried ||
            semantic_formal_store_landing_select_assigned(
                state->store->ctx, state->decl, state->fact->input_id,
                target, ast_assignment_value(node));
        if (!indexed || !landing_ready) fact->complete = false;
        if (bits != NULL) backing_store(state, target, bits, replacement, ast_assignment_value(node));
        backing_consumers(state, ast_assignment_value(node));
        break;
    }
    case AST_CALL:
        /* A sparse return-loan walk starts at the produced call value. The
         * seed call's arguments are evaluated before that value exists, so
         * replaying them as downstream consumers feeds the result relation
         * back into its own source and invents an escape. Source ownership is
         * proved separately before this walk; only later calls consume the
         * loan. */
        if (node == state->loan_seed) break;
        ASTNode *direct = semantic_param_publication_direct_callee(state->store->ctx, node);
        if (direct == NULL && function_param_flow_intent_call(state, node)) break;
        if (direct == NULL && semantic_param_publication_slice_view_receiver(state->store->ctx, node) != NULL) {
            backing_consumers(state, semantic_param_publication_slice_view_receiver(state->store->ctx, node));
            for (size_t p = 0; p < ast_call_arg_count(node); p++) backing_consumers(state, ast_call_argument(node, p));
            break;
        }
        if (direct == NULL && ast_call_semantic_callee_declared_callable(node) &&
            !semantic_param_publication_bodyless_selected_call_current(state->store->ctx, node)) {
            fact->complete = false; break;
        }
        /* A function value borrows each argument for the call and keeps,
         * returns, changes and releases none of it: every function that
         * becomes a value is checked for this (function_value_borrow_owner).
         * So its arguments are only read here. */
        if (ast_call_semantic_callee_value_binding_id(node) != 0) {
            for (size_t p = 0; p < ast_call_arg_count(node) && fact->complete; p++)
                if (!semantic_param_publication_checked_argument(state->store->ctx, node, p) ||
                    backing_origin(state, ast_call_argument(node, p)) == NULL)
                    fact->complete = false;
            for (size_t p = 0; p < ast_call_arg_count(node) && fact->complete; p++)
                backing_consumers(state, ast_call_argument(node, p));
            break;
        }
        if (direct == NULL && function_param_flow_backing_unsupported_call(state->store, fact, node)) break;
        /* The typed publication owns call admission, including qualified
         * enum payload constructors. Argument traversal below still applies
         * their checked backing relations and nested call effects. */
        if (!semantic_param_publication_checked_call(state->store->ctx, node)) {
            fact->complete = false; break;
        }
        if (direct != NULL) {
            ASTNode *receiver = NULL;
            if (!semantic_param_publication_instance_receiver(state->store->ctx, node, &receiver)) {
                fact->complete = false; break;
            }
            if (receiver != NULL) {
                backing_consumers(state, receiver);
                const uint64_t *bits = backing_origin(state, receiver);
                if (bits == NULL) fact->complete = false;
                else if (backing_any_origin(state, bits) && !function_param_flow_receiver_independent(state, node)) {
                    /* The receiver's storage escapes or moves into another
                     * argument as the receiver formal's summary says. */
                    size_t entry = backing_receiver_summary(state, node, receiver);
                    FuncParam *self = ast_func_param(direct, 0);
                    if (entry == SIZE_MAX || self == NULL) { fact->complete = false; break; }
                    unsigned outward_effects = SLOT_PARAM_SUMMARY_NONE;
                    if (!function_param_flow_entry_outward_effects_current(
                            state->store, entry, &outward_effects)) {
                        fact->complete = false;
                        break;
                    }
                    backing_effect(state, bits, outward_effects &
                        (SLOT_PARAM_SUMMARY_CALL_ESCAPE |
                         SLOT_PARAM_SUMMARY_CHANNEL_ESCAPE));
                    if (self->mode == PARAM_MODE_OWN)
                        backing_effect(state, bits, SLOT_PARAM_SUMMARY_CALL_ESCAPE);
                    if (self->mode == PARAM_MODE_MUT_REF &&
                        !backing_inout_argument_leaves_input(state))
                        backing_movement_effect(state, bits,
                            SLOT_PARAM_SUMMARY_CALL_ESCAPE);
                    for (size_t p = 0; p < ast_call_arg_count(node) && fact->complete; p++) {
                        size_t formal = 0;
                        if (!semantic_param_publication_formal_for_actual(state->store->ctx, node, p, &formal) ||
                            formal >= state->store->entries[entry].output_count) { fact->complete = false; break; }
                        FuncParam *output = ast_func_param(direct, formal);
                        if (output == NULL) { fact->complete = false; break; }
                        if ((output->mode == PARAM_MODE_REF || output->mode == PARAM_MODE_MUT_REF) &&
                            state->store->entries[entry].output_dependencies[formal])
                            backing_store(state, ast_call_argument(node, p), bits, false, NULL);
                    }
                }
                if (!fact->complete) break;
            }
        }
        bool physical_store = state->private_stores_closed &&
            semantic_param_publication_private_physical_array_mutation(
            state->store->ctx, node, state->decl);
        if (state->private_stores_closed && (physical_store ||
            semantic_param_publication_private_array_push(state->store->ctx, node, state->decl))) {
            /* Physical mutation transfers no backing.  A selected whole-value
             * landing makes a String store independent at this exact edge, so
             * the returned local must not keep the source formal's backing. */
            const uint64_t *bits = physical_store ? NULL : backing_origin(state, ast_call_argument(node, 1));
            bool carries = bits != NULL && (bits[0] & UINT64_C(1)) != 0;
            bool landing_ready = !carries ||
                semantic_formal_store_landing_select_held(
                    state->store->ctx, node, 1);
            bool landing_copies = carries && (
                semantic_formal_store_landing_selects_value(
                    state->store->ctx, node, ast_call_argument(node, 1)) ||
                semantic_collection_owned_string_push_effect_current(
                    node, ast_call_argument(node, 0), state->store->ctx));
            if (!landing_ready) {
                fact->complete = false;
                function_param_flow_fail(state->store, node,
                    "private String store landing receipt could not be recorded");
            }
            ASTNode *landing_root = ast_call_argument(node, 1);
            while (landing_root != NULL && (landing_root->type == AST_MEMBER_ACCESS ||
                    landing_root->type == AST_ARRAY_ACCESS))
                landing_root = landing_root->type == AST_MEMBER_ACCESS
                    ? ast_member_object(landing_root)
                    : ast_array_access_array(landing_root);
            if (state->loan_seed != NULL && landing_copies &&
                landing_root != NULL && landing_root->type == AST_IDENTIFIER &&
                state->escape_site == NULL) {
                state->escape_site = node;
                state->escape_carrier = ast_call_argument(node, 1);
            }
            /* The ordinary summary publishes the post-copy backing.  A
             * sparse loan walk still needs the pre-copy relation so it can
             * locate the exact store and prove where that loan ends. */
            if (bits != NULL && (state->loan_seed != NULL || !landing_copies))
                backing_store(state, ast_call_argument(node, 0), bits, false, NULL);
            for (size_t p = 0; p < ast_call_arg_count(node); p++)
                backing_consumers(state, ast_call_argument(node, p));
            break;
        }
        size_t stored = 0;
        bool array_store = semantic_param_publication_checked_array_store(state->store->ctx, node, &stored);
        ASTNode *held_root = array_store ? ast_call_argument(node, 0) : NULL;
        while (held_root != NULL && (held_root->type == AST_MEMBER_ACCESS || held_root->type == AST_ARRAY_ACCESS))
            held_root = held_root->type == AST_MEMBER_ACCESS ? ast_member_object(held_root) : ast_array_access_array(held_root);
        uint32_t held_id = held_root == NULL ? 0 : semantic_param_publication_binding(state->store->ctx, held_root);
        FunctionParamFlowBackingBinding *holder = held_id == 0 ? NULL : backing_binding(state, held_id, false);
        bool held = holder != NULL && holder->local;
        bool mutable_output_holder = false;
        for (size_t p = 0; holder != NULL && !held && p < ast_func_param_count(state->decl); p++) {
            FuncParam *param = ast_func_param(state->decl, p);
            bool selected = param != NULL &&
                ast_func_param_stable_id(param) == holder->binding;
            held = selected && param->mode != PARAM_MODE_REF;
            mutable_output_holder = selected &&
                param->mode == PARAM_MODE_MUT_REF;
        }
        if (held) {
            /* The pushed or set value lives in the Array afterwards, so its
             * backing goes where that Array goes. The Array is a local or a
             * parameter of this call; an inout one is an output, which the
             * store reports as a call escape. */
            for (size_t p = 0; p < ast_call_arg_count(node); p++)
                if (!semantic_param_publication_checked_argument(state->store->ctx, node, p)) fact->complete = false;
            const uint64_t *bits = fact->complete ? backing_origin(state, ast_call_argument(node, stored)) : NULL;
            if (bits == NULL) { fact->complete = false; break; }
            /* A local or output Array owns what it stores. When the value
             * still carries this formal's backing, the exact store edge is
             * the copy boundary whether or not the Array later leaves the
             * routine (2026-10-20_formal_storage_kept_by_output_is_copied). */
            bool carries = (bits[0] & UINT64_C(1)) != 0;
            /* A value-copy plan closes only a receiver whose continued
             * lifetime this frame owns: a proved private store graph or an
             * explicit inout output. A local already exposed to an opaque
             * call remains an escape even if its later store is copyable. */
            ASTNode *stored_argument = ast_call_argument(node, stored);
            SemanticPublishedValue stored_published =
                semantic_param_publication_value(state->store->ctx,
                    stored_argument);
            bool nominal_value = stored_published.ok &&
                !stored_published.meta && stored_published.type != NULL &&
                stored_published.type->kind == TYPE_KIND_CLASS &&
                (stored_published.type->nominal_flavor == TYPE_NOMINAL_STRUCT ||
                 stored_published.type->nominal_flavor == TYPE_NOMINAL_CLASS);
            bool fixed_slot_store = array_store && stored == 2;
            bool private_local_holder =
                (nominal_value || fixed_slot_store) && holder != NULL &&
                holder->local &&
                semantic_param_publication_private_array_store_receiver(
                    state->store->ctx, node, state->decl);
            bool landing_scope_closed = state->private_stores_closed ||
                private_local_holder || mutable_output_holder;
            bool materialized_copy = semantic_loan_copy_landing_satisfied(
                state->store->ctx, stored_argument);
            bool landing_ready = !carries || !landing_scope_closed ||
                materialized_copy ||
                semantic_formal_store_landing_select_held(
                    state->store->ctx, node, stored);
            bool planned_copy = landing_scope_closed &&
                semantic_formal_store_landing_selects_value(
                    state->store->ctx, node, stored_argument);
            bool landing_copies = carries && (
                materialized_copy ||
                semantic_collection_owned_string_push_effect_current(
                    node, ast_call_argument(node, 0), state->store->ctx) ||
                planned_copy);
            if (!landing_ready) {
                fact->complete = false;
                function_param_flow_fail(state->store, node,
                    "formal String store landing receipt could not be recorded");
            }
            ASTNode *stored_value = ast_call_argument(node, stored);
            ASTNode *landing_root = stored_value;
            while (landing_root != NULL && (landing_root->type == AST_MEMBER_ACCESS ||
                    landing_root->type == AST_ARRAY_ACCESS))
                landing_root = landing_root->type == AST_MEMBER_ACCESS
                    ? ast_member_object(landing_root)
                    : ast_array_access_array(landing_root);
            /* A named carrier is already materialized before this store.  In
             * a sparse return-loan walk, expose the selected store as its
             * first copy boundary so the producer call is not cloned too.
             * A direct call stays under the call-result landing policy. */
            if (state->loan_seed != NULL && landing_copies &&
                landing_root != NULL && landing_root->type == AST_IDENTIFIER &&
                state->escape_site == NULL) {
                state->escape_site = node;
                state->escape_carrier = stored_value;
            }
            /* Keep the relation in a loan proof, where the selected store is
             * the observable end of the loan.  The public routine summary
             * instead describes the independent value after that copy. */
            if (state->loan_seed != NULL || !landing_copies)
                backing_store(state, ast_call_argument(node, 0), bits, false,
                    ast_call_argument(node, stored));
            for (size_t p = 0; p < ast_call_arg_count(node); p++)
                backing_consumers(state, ast_call_argument(node, p));
            break;
        }
        size_t collection_stored = 0;
        bool collection_change =
            semantic_param_publication_checked_collection_change(
                state->store->ctx, node, &collection_stored);
        for (size_t i = 0; i < ast_call_arg_count(node); i++) {
            if (!semantic_param_publication_checked_argument(state->store->ctx, node, i)) { fact->complete = false; break; }
            ASTNode *arg = ast_call_argument(node, i);
            if (i == 1 && semantic_array_storage_independent_physical_hof_result(node, state->store->ctx)) {
                backing_consumers(state, arg); continue;
            }
            const uint64_t *bits = backing_origin(state, arg);
            bool local = semantic_param_publication_argument_borrowed_for_call(state->store->ctx, node, i) ||
                semantic_typed_map_query_receiver_read(state->store->ctx, node, i) ||
                semantic_param_publication_checked_array_pop(state->store->ctx, node);
            /* A checked HashMap/Set/List/Queue mutator changes its receiver
             * in place; it does not publish that receiver through an opaque
             * call boundary.  The mutation summary remains owned by the
             * typed operation and slot walk, while stored value backing is
             * handled independently at its exact argument. */
            local |= collection_change && i == 0;
            ASTNode *receiver = ast_call_argument(node, 0);
            uint32_t owner_id = state->loan_seed != NULL ? state->loan_owner_slot_id : state->fact->input_id;
            bool owner_store = i == 1 && owner_id != 0 &&
                semantic_param_publication_checked_slot_write(state->store->ctx, node) &&
                receiver != NULL && receiver->type == AST_IDENTIFIER &&
                semantic_param_publication_binding(state->store->ctx, receiver) == owner_id;
            bool depends = false, retains = true;
            local |= semantic_param_publication_checked_backing_relation(state->store->ctx, node, i, &depends, &retains) && !retains;
            ASTNode *callee = semantic_param_publication_callee(state->store->ctx, node, i);
            size_t formal = 0;
            if (callee != NULL && !semantic_param_publication_formal_for_actual(
                    state->store->ctx, node, i, &formal)) { fact->complete = false; break; }
            bool self = callee == state->decl && !state->decl->is_async_decl && arg->type == AST_IDENTIFIER &&
                ast_func_param(callee, formal)->mode == PARAM_MODE_REF &&
                semantic_param_publication_binding(state->store->ctx, arg) == ast_func_param_stable_id(ast_func_param(callee, formal));
            for (size_t p = 0; self && p < ast_func_param_count(callee); p++) if (ast_func_param(callee, p)->mode == PARAM_MODE_MUT_REF) self = false;
            if (bits != NULL && backing_any_origin(state, bits) && !local && !self && !owner_store) {
                if (callee == NULL) {
                    if (!function_param_flow_backing_unsupported_call(state->store, fact, node))
                        backing_effect(state, bits, SLOT_PARAM_SUMMARY_CALL_ESCAPE);
                }
                else {
                    FuncParam *param = ast_func_param(callee, formal);
                    /* A copy can stand in for an argument a by-value formal receives;
                     * inout is the caller's place, own and ref take a named variable. */
                    ASTNode *carrier = param != NULL && param->mode == PARAM_MODE_DEFAULT ? arg : NULL;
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
                    SemanticPublishedValue actual =
                        semantic_param_publication_value(state->store->ctx,
                            arg);
                    bool aggregate_storage = actual.ok && !actual.meta &&
                        !semantic_ownership_type_holds_no_container(
                            actual.type, state->store->ctx);
                    bool preserves_storage = state->loan_seed == NULL ||
                        !relation_ready || (actual.ok && (!aggregate_storage ||
                            function_param_flow_preserves_array_storage(
                                state->store->ctx, callee, formal)));
                    unsigned escape_effect = outward_ready ? outward_effects &
                        (SLOT_PARAM_SUMMARY_CALL_ESCAPE |
                         SLOT_PARAM_SUMMARY_CHANNEL_ESCAPE) : 0;
                    /* A loan handed to a formal whose settled storage proof
                     * fails changes the loan's owner: the move owner sees only
                     * access paths.  A recursive edge can expose a provisional
                     * preservation failure before its backing relation closes;
                     * do not make that transient answer a monotone CALL fact. */
                    if (param == NULL || param->mode == PARAM_MODE_OWN ||
                        (state->loan_seed != NULL && relation_ready &&
                         !preserves_storage))
                        escape_effect |= SLOT_PARAM_SUMMARY_CALL_ESCAPE;
                    FuncParam *input = ast_func_param(state->decl,
                        state->fact->input_ordinal);
                    bool movable_input = input != NULL &&
                        (input->mode == PARAM_MODE_DEFAULT ||
                         input->mode == PARAM_MODE_OWN);
                    /* An own sink consumes an owned/default input during the
                     * nested synchronous call; it does not retain that
                     * backing past the current routine's return. Keep the
                     * public CALL movement without publishing false outward
                     * retention. A ref/inout frame has no such authority:
                     * its own-sink handoff remains an outward escape unless
                     * copy landing first makes the local carrier independent. */
                    if (owned_sink && movable_input)
                        backing_movement_effect_carried(state, bits,
                            SLOT_PARAM_SUMMARY_CALL_ESCAPE, carrier);
                    else
                        backing_effect_carried(state, bits, escape_effect,
                            carrier);
                    if (param != NULL && param->mode == PARAM_MODE_MUT_REF &&
                        !backing_inout_argument_leaves_input(state))
                        backing_movement_effect_carried(state, bits,
                            SLOT_PARAM_SUMMARY_CALL_ESCAPE, carrier);
                    if (!relation_ready)
                        function_param_flow_callee_unfinished(&state->lookup, node, i, fact);
                    else if (!outward_ready) {
                        fact->complete = false;
                        break;
                    }
                    for (size_t p = 0; !owned_sink &&
                        p < ast_call_arg_count(node); p++) {
                        size_t output_formal = 0;
                        if (!semantic_param_publication_formal_for_actual(
                                state->store->ctx, node, p, &output_formal)) { fact->complete = false; break; }
                        FuncParam *output = ast_func_param(callee, output_formal);
                        if (output == NULL) { fact->complete = false; break; }
                        if (output->mode != PARAM_MODE_MUT_REF && output->mode != PARAM_MODE_REF) continue;
                        if (output->mode == PARAM_MODE_REF && output->type != NULL && ast_type_name(output->type) != NULL &&
                            strcmp(ast_type_name(output->type), "String") == 0) continue;
                        bool retained = false;
                        if (!function_param_flow_output_dependency_for_call(&state->lookup, node, i, p, &retained))
                            function_param_flow_callee_unfinished(&state->lookup, node, i, fact);
                        else if (retained) backing_store(state, ast_call_argument(node, p), bits, false, NULL);
                    }
                }
            }
            backing_consumers(state, arg);
        }
        break;
    case AST_RETURN: {
        if (state->checking_declared_result) {
            state->result_return_seen = true;
            if (ast_return_value(node) == NULL) fact->complete = false;
        }
        const uint64_t *bits = backing_origin(state, ast_return_value(node));
        if (bits != NULL) {
            if (backing_any_origin(state, bits)) {
                if (backing_value_contains_dependent_clone(state,
                        ast_return_value(node), 0))
                    fact->returned_dependent_clone = true;
                FunctionParamFlowResultPath returned = {0};
                if (!backing_value_origin_path(state, ast_return_value(node),
                        &returned) || !returned.present ||
                    !function_param_flow_result_path_join(
                        &fact->result_path, &returned)) {
                    fact->complete = false;
                    break;
                }
            }
            backing_effect_carried(state, bits,
                SLOT_PARAM_SUMMARY_RETURN_ESCAPE, ast_return_value(node));
        }
        backing_consumers(state, ast_return_value(node));
        break;
    }
    case AST_CHANNEL_SEND: {
        const uint64_t *bits = backing_origin(state, ast_channel_send_value(node));
        if (bits != NULL) backing_effect(state, bits, SLOT_PARAM_SUMMARY_CHANNEL_ESCAPE);
        backing_consumers(state, ast_channel_send_value(node)); break;
    }
    case AST_IF_STMT:
        backing_consumers(state, ast_if_condition(node)); backing_consumers(state, ast_if_then_branch(node));
        backing_consumers(state, ast_if_else_branch(node)); break;
    case AST_MATCH_STMT: {
        ASTNode *subject = ast_match_subject(node);
        backing_consumers(state, subject);
        const uint64_t *bits = backing_origin(state, subject);
        if (bits == NULL) { fact->complete = false; break; }
        for (size_t c = 0; c < ast_match_case_count(node) && fact->complete; c++) {
            ASTNode *arm = ast_match_case_at(node, c);
            if (arm == NULL || arm->type != AST_MATCH_CASE) { fact->complete = false; break; }
            for (size_t p = 0; p < ast_match_case_pattern_count(arm); p++)
                backing_match_bindings(state, ast_match_case_pattern_at(arm, p), subject, bits);
            backing_consumers(state, ast_match_case_guard(arm));
            backing_consumers(state, ast_match_case_body(arm));
        }
        backing_consumers(state, ast_match_default_body(node));
        break;
    }
    case AST_BINARY: backing_consumers(state, ast_binary_left(node)); backing_consumers(state, ast_binary_right(node)); break;
    case AST_UNARY: backing_consumers(state, ast_unary_operand(node)); break;
    case AST_CAST:
        if (!semantic_param_publication_checked_numeric_cast(state->store->ctx, node)) fact->complete = false;
        backing_consumers(state, ast_cast_operand(node)); break;
    case AST_MEMBER_ACCESS:
        if (!semantic_param_publication_checked_unit_enum_selection(state->store->ctx, node))
            backing_consumers(state, ast_member_object(node));
        break;
    case AST_ARRAY_ACCESS: backing_consumers(state, ast_array_access_array(node)); backing_consumers(state, ast_array_access_index(node)); break;
    case AST_ARRAY_LITERAL: case AST_TUPLE_LITERAL:
        for (size_t i = 0; i < (node->type == AST_ARRAY_LITERAL ? ast_array_literal_count(node) : ast_tuple_literal_count(node)); i++)
            backing_consumers(state, node->type == AST_ARRAY_LITERAL ? ast_array_literal_element(node, i) : ast_tuple_literal_element(node, i));
        break;
    case AST_SET_LITERAL:
        for (size_t i = 0; i < ast_set_literal_count(node); i++)
            backing_consumers(state, ast_set_literal_element(node, i));
        break;
    case AST_IDENTIFIER: case AST_NUMBER: case AST_STRING: case AST_BOOLEAN: break;
    case AST_PARALLEL_BLOCK:
        /* Every replica of a join body reads a primitive element and may
         * write only its own Array element, so one walk covers them all. */
        if (!ast_parallel_is_join_form(node)) { fact->complete = false; break; }
        backing_consumers(state, ast_parallel_join_collection(node));
        backing_consumers(state, ast_parallel_join_range_end(node));
        for (size_t t = 0; t < ast_parallel_task_count(node); t++) backing_consumers(state, ast_parallel_task(node, t));
        break;
    case AST_GIVE_STMT: backing_consumers(state, ast_give_value(node)); break;
    default: fact->complete = false; break;
    }
    state->consumer = previous_consumer;
}

void backing_consumers(ReturnedBacking *state, ASTNode *node)
{
    backing_consumers_impl(state, node);
}
