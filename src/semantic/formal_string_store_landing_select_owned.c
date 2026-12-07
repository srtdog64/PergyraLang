#include "formal_string_store_landing_owner_shared.h"

bool semantic_formal_string_store_landing_select_owned(SemanticContext *ctx, const ASTNode *call)
{
    const Type *element = call != NULL && ast_call_arg_count(call) == 2
        ? store_landing_receiver_element(ast_call_argument(call, 0), ctx)
        : NULL;
    if (!type_equals(element, TYPE_STRING) && call != NULL
        && ast_call_arg_count(call) == 2) {
        /* Summary finalization runs after the routine scope has gone away.
         * Its immutable publication is then the type owner; the type-check
         * path above remains the owner while the call itself is checked. */
        SemanticPublishedValue receiver = semantic_param_publication_value(
            ctx, ast_call_argument(call, 0));
        if (receiver.ok && !receiver.meta
            && type_is_constructed_named(receiver.type, "Array"))
            element = type_get_constructed_arg(receiver.type, 0);
    }
    if (call == NULL || ast_call_arg_count(call) != 2 ||
        ast_node_stable_id(call) == 0 || !type_equals(element, TYPE_STRING)) return false;
    if (!semantic_param_publication_inputs_ready(ctx))
        return store_landing_record_for_routine_kind(ctx, call,
            ctx->current_function_decl,
            store_landing_value_formal_id(ast_call_argument(call, 1), ctx),
            PGY_STRING_STORE_LANDING_OWNED_PUSH);

    const ASTNode *receiver = ast_call_argument(call, 0);
    uint32_t binding = receiver != NULL && receiver->type == AST_IDENTIFIER
        ? semantic_param_publication_binding(ctx, receiver) : 0;
    PublishedNode *selected = publication_node(ctx->function_param_publications,
        call, false);
    FunctionParamPublicationStore *publication =
        ctx->function_param_publications;
    if (binding == 0 || publication == NULL || selected == NULL
        || selected->caller == NULL || selected->caller_id == 0)
        return false;

    size_t selected_call = 0;
    for (size_t i = 0; i < publication->node_capacity; i++) {
        PublishedNode *candidate_row = &publication->nodes[i];
        ASTNode *candidate = (ASTNode *)candidate_row->node;
        if (candidate_row->id == 0 || candidate == NULL)
            continue;
        if (candidate_row->caller != selected->caller
            || candidate_row->caller_id != selected->caller_id
            || !candidate_row->execution_present
            || !candidate_row->reachable)
            continue;
        if (candidate == NULL || candidate->type != AST_CALL)
            continue;
        ASTNode *candidate_receiver = ast_call_arg_count(candidate) != 0
            ? ast_call_argument(candidate, 0) : NULL;
        if (candidate_receiver == NULL
            || candidate_receiver->type != AST_IDENTIFIER
            || semantic_param_publication_binding(
                ctx, candidate_receiver) != binding)
            continue;
        if (candidate_row != publication_result_current(ctx, candidate)
            || !semantic_param_publication_checked_call(ctx, candidate))
            return false;
        size_t stored_ordinal = SIZE_MAX;
        bool array_store = semantic_param_publication_checked_array_store(
            ctx, candidate, &stored_ordinal);
        uint32_t effect_kind = 0, effect_receiver = 0, effect_source = 0;
        bool effect = ast_call_semantic_collection_effect(candidate,
            &effect_kind, &effect_receiver, &effect_source);
        if (!effect) {
            if (!array_store) continue;
            ASTNode *pending_value = array_store && stored_ordinal == 1
                ? ast_call_argument(candidate, 1) : NULL;
            uint32_t pending_producer = 0;
            uint32_t pending_source = UINT32_MAX;
            if (stored_ordinal != 1
                || !store_landing_owned_array_candidate_recorded(
                    ctx, candidate)
                || pending_value == NULL || pending_value->type != AST_CALL
                || !semantic_collection_owned_string_call_result(
                    pending_value, ctx, &pending_producer)
                || pending_producer == 0
                || !semantic_indexed_string_borrow_source_current(
                    pending_value, ctx, &pending_source)
                || pending_source != 0)
                return false;
            if (candidate == call) selected_call++;
            continue;
        }
        if (effect_receiver != binding
            || !semantic_param_publication_checked_argument(
                ctx, candidate, 0))
            return false;
        if (effect_kind == PGY_COLLECTION_EFFECT_OWNED_STRING_SET) {
            if (ast_call_arg_count(candidate) != 3
                || !semantic_param_publication_checked_argument(
                    ctx, candidate, 2)
                || !semantic_collection_owned_string_set_effect_current(
                    candidate, ast_call_argument(candidate, 0), ctx))
                return false;
            continue;
        }
        const ASTNode *stored_value = ast_call_arg_count(candidate) == 3
            ? ast_call_argument(candidate, 2) : NULL;
        const ASTNode *stored_path =
            store_landing_compiler_clone_input(stored_value);
        if (stored_path == NULL)
            stored_path = stored_value;
        bool selected_shallow_set =
            effect_kind == PGY_COLLECTION_EFFECT_SHALLOW_MUTATION
            && effect_source == 0
            && ast_call_arg_count(candidate) == 3
            && collection_call_is_unshadowed_builtin(candidate, "ArraySet")
            && semantic_param_publication_checked_argument(ctx, candidate, 2)
            && stored_path != NULL
            && stored_path->type == AST_MEMBER_ACCESS
            && (store_landing_planned_kind(candidate, ctx,
                    PGY_STRING_STORE_LANDING_VALUE_COPY)
                || store_landing_selected_kind(ctx, candidate,
                    PGY_STRING_STORE_LANDING_VALUE_COPY));
        if (selected_shallow_set) {
            SemanticPublishedValue stored = semantic_param_publication_value(
                ctx, ast_call_argument(candidate, 2));
            if (!stored.ok || stored.meta
                || !type_equals(stored.type, TYPE_STRING)
                || !store_landing_record_for_routine_kind(ctx, candidate,
                    selected->caller, 0,
                    PGY_STRING_STORE_LANDING_OWNED_SET))
                return false;
            continue;
        }
        if (ast_call_arg_count(candidate) != 2) return false;
        if (!semantic_param_publication_checked_argument(ctx, candidate, 1))
            return false;
        ASTNode *callee = ast_call_callee(candidate);
        ASTNode *candidate_value = ast_call_argument(candidate, 1);
        if (callee == NULL || callee->type != AST_IDENTIFIER ||
            ast_identifier_binding_syntax_id(callee) != 0 ||
            ast_identifier_name(callee) == NULL ||
            strcmp(ast_identifier_name(callee), "ArrayPush") != 0 ||
            candidate_receiver == NULL || candidate_receiver->type != AST_IDENTIFIER ||
            semantic_param_publication_binding(ctx, candidate_receiver) != binding)
            continue;
        SemanticPublishedValue value = semantic_param_publication_value(ctx,
            candidate_value);
        if (!value.ok || value.meta || !type_equals(value.type, TYPE_STRING) ||
            ast_node_stable_id(candidate) == 0 ||
            effect_receiver != binding) return false;
        /* The collection-effect owner has already sealed this general
         * ArrayPush as an owned transfer from the exact String producer.  The
         * receiver's provisional all-elements-owned fact remains a separate
         * obligation: this landing turns that exact store into the explicit
         * owned-store route consumed by cleanup synthesis. */
        uint32_t independent_source = 0;
        if (store_landing_definition_birth_independent(
                ctx, candidate_value)) {
            if (candidate == call)
                selected_call++;
            continue;
        }
        bool independent =
            semantic_collection_owned_string_push_effect_current(
                candidate, candidate_receiver, ctx)
            && semantic_collection_owned_string_call_result(
                candidate_value, ctx, &independent_source)
            && independent_source != 0;
        if (independent) {
            /* The value already owns its String storage, so no Clone landing
             * is needed.  The Array still needs an owned-store plan: either
             * the exact local-Array candidate finalizer owns that proof, or
             * the receiver's current ownership fact admits the transfer. */
            if (candidate == call) {
                if (store_landing_owned_array_candidate_recorded(ctx, call)) {
                    selected_call++;
                } else if ((semantic_collection_owned_string_push_admissible(
                                candidate_receiver, ctx)
                            || (store_landing_planned_kind(candidate, ctx,
                                    PGY_STRING_STORE_LANDING_VALUE_COPY)
                                && semantic_collection_owned_string_empty_local_origin_for_routine(
                                    candidate_receiver, selected->caller, ctx)))
                    && store_landing_record_for_routine_kind(ctx, candidate,
                        selected->caller, 0,
                        PGY_STRING_STORE_LANDING_OWNED_PUSH)) {
                    selected_call++;
                }
            }
            continue;
        }
        /* Summary finalization runs after `current_function_decl` is
         * retired.  The publication row is the typed owner of this call's
         * caller, so preserve that identity in the landing receipt instead
         * of recording an ownerless store that a later round cannot batch. */
        if (effect_kind != PGY_COLLECTION_EFFECT_SHALLOW_MUTATION ||
            effect_source != 0 || !store_landing_record_for_routine_kind(
                ctx, candidate, selected->caller,
                store_landing_value_formal_id(candidate_value, ctx),
                PGY_STRING_STORE_LANDING_OWNED_PUSH))
            return false;
        if (candidate == call) selected_call++;
    }
    return selected_call == 1;
}

bool
semantic_formal_string_store_landing_select_deferred_result_copy(
    SemanticContext *ctx, const ASTNode *call)
{
    const ASTNode *receiver = call != NULL && ast_call_arg_count(call) == 2
        ? ast_call_argument(call, 0) : NULL;
    const ASTNode *value = call != NULL && ast_call_arg_count(call) == 2
        ? ast_call_argument(call, 1) : NULL;
    const Type *element = receiver != NULL
        ? store_landing_receiver_element((ASTNode *)receiver, ctx) : NULL;
    if (!type_equals(element, TYPE_STRING) && receiver != NULL) {
        SemanticPublishedValue published_receiver =
            semantic_param_publication_value(ctx, receiver);
        if (published_receiver.ok && !published_receiver.meta
            && type_is_constructed_named(
                published_receiver.type, "Array"))
            element = type_get_constructed_arg(
                published_receiver.type, 0);
    }
    FunctionParamPublicationStore *publication = ctx != NULL
        ? ctx->function_param_publications : NULL;
    PublishedNode *selected = publication != NULL && call != NULL
        ? publication_node(publication, call, false) : NULL;
    uint32_t binding = receiver != NULL && receiver->type == AST_IDENTIFIER
        ? semantic_param_publication_binding(ctx, receiver) : 0;
    uint32_t effect_kind = 0, effect_receiver = 0, effect_source = 0;
    ASTNode *callee = call != NULL ? ast_call_callee(call) : NULL;
    SemanticPublishedValue published_value =
        semantic_param_publication_value(ctx, value);
    uint32_t current_producer = 0;
    bool current_owned = ctx != NULL && value != NULL
        && semantic_collection_owned_string_call_result(
            value, ctx, &current_producer);
    bool cycle_withdrawn = ctx != NULL && value != NULL &&
        semantic_collection_owned_string_result_cycle_withdrawn_current(
            value, ctx);
    bool effect_present = call != NULL
        && ast_call_semantic_collection_effect(
            call, &effect_kind, &effect_receiver, &effect_source);
    bool common_ready = !(ctx == NULL || call == NULL
        || call->type != AST_CALL
        || ast_call_arg_count(call) != 2 || ast_node_stable_id(call) == 0
        || !type_equals(element, TYPE_STRING)
        || receiver == NULL || receiver->type != AST_IDENTIFIER
        || binding == 0 || value == NULL || value->type != AST_CALL
        || selected == NULL || selected->caller == NULL
        || selected->caller_id == 0
        || selected->caller_id != ast_node_stable_id(selected->caller)
        || !semantic_param_publication_checked_call(ctx, call)
        || !semantic_param_publication_checked_argument(ctx, call, 0)
        || !semantic_param_publication_checked_argument(ctx, call, 1)
        || !published_value.ok || published_value.meta
        || !type_equals(published_value.type, TYPE_STRING)
        || callee == NULL || callee->type != AST_IDENTIFIER
        || ast_identifier_binding_syntax_id(callee) != 0
        || ast_identifier_name(callee) == NULL
        || strcmp(ast_identifier_name(callee), "ArrayPush") != 0);
    if (!common_ready
        || (effect_present
            && (effect_kind != PGY_COLLECTION_EFFECT_OWNED_STRING_PUSH
                || effect_receiver != binding || effect_source == 0))
        || current_owned
        || current_producer != 0
        || cycle_withdrawn) {
        return false;
    }
    /* An absent effect is deliberate for a populated or mixed receiver: its
     * whole-array owner cannot promise uniform element ownership.  The exact
     * pending result receipt still proves where a value copy can stand.  Ask
     * the existing store-kind owner for the plan instead of manufacturing an
     * owned receiver effect or duplicating that policy here. */
    bool recorded = store_landing_record_for_routine(ctx, call,
        selected->caller, store_landing_value_formal_id(value, ctx));
    return recorded;
}

bool semantic_formal_string_store_landing_select_empty_local_receiver(
    SemanticContext *ctx, const ASTNode *receiver,
    const ArrayStorageReturnElementReceipt *receipt)
{
    FunctionParamPublicationStore *publication = ctx != NULL
        ? ctx->function_param_publications : NULL;
    PublishedNode *receiver_row = receiver != NULL && publication != NULL
        ? publication_node(publication, receiver, false) : NULL;
    const ASTNode *routine = receiver_row != NULL
        ? receiver_row->caller : NULL;
    uint32_t binding = receiver != NULL && receiver->type == AST_IDENTIFIER
        ? semantic_param_publication_binding(ctx, receiver) : 0;
    ASTNode *seed = NULL;
    uint32_t seed_id = UINT32_MAX;

    if (ctx == NULL || receiver == NULL
        || receiver->type != AST_IDENTIFIER || binding == 0
        || publication == NULL
        || !semantic_param_publication_inputs_ready(ctx)
        || receiver_row == NULL || receiver_row->node != receiver
        || receiver_row->id == 0
        || receiver_row->id != ast_node_stable_id(receiver)
        || !receiver_row->value_present || receiver_row->meta
        || routine == NULL || routine->type != AST_FUNC_DECL
        || receiver_row->caller_id == 0
        || receiver_row->caller_id != ast_node_stable_id(routine)
        || receipt == NULL || receipt->function_id == 0
        || receipt->function_id != receiver_row->caller_id
        || receipt->binding_id == 0 || receipt->binding_id != binding
        || receipt->empty_local_initializer == NULL
        || receipt->empty_local_initializer_id == 0
        || receipt->empty_local_initializer_id
            != ast_node_stable_id(receipt->empty_local_initializer))
        return false;
    PublishedNode *binding_row = publication_node_by_id(publication, binding);
    const ASTNode *declaration = binding_row != NULL
        ? binding_row->node : NULL;
    const ASTNode *initializer = declaration != NULL
        && declaration->type == AST_LET_DECL
        ? ast_let_initializer(declaration) : NULL;
    if (binding_row == NULL || binding_row->id != binding
        || declaration == NULL || ast_node_stable_id(declaration) != binding
        || ast_let_is_alias(declaration)
        || initializer != receipt->empty_local_initializer
        || initializer->type != AST_ARRAY_LITERAL
        || ast_array_literal_count(initializer) != 0)
        return false;

    for (size_t i = 0; i < publication->node_capacity; i++) {
        PublishedNode *candidate_row = &publication->nodes[i];
        ASTNode *candidate = (ASTNode *)candidate_row->node;
        if (candidate_row->id == 0 || candidate == NULL
            || candidate->type != AST_CALL
            || candidate_row != publication_result_current(ctx, candidate)
            || candidate_row->caller != routine
            || candidate_row->caller_id != receiver_row->caller_id
            || !candidate_row->execution_present || !candidate_row->reachable
            || !collection_call_is_unshadowed_builtin(candidate, "ArrayPush")
            || ast_call_arg_count(candidate) != 2
            || !semantic_param_publication_checked_call(ctx, candidate)
            || !semantic_param_publication_checked_argument(ctx, candidate, 0)
            || !semantic_param_publication_checked_argument(ctx, candidate, 1))
            continue;
        ASTNode *candidate_receiver = ast_call_argument(candidate, 0);
        uint32_t kind = 0, effect_receiver = 0, effect_source = 0;
        if (candidate_receiver == NULL
            || candidate_receiver->type != AST_IDENTIFIER
            || semantic_param_publication_binding(
                ctx, candidate_receiver) != binding
            || !ast_call_semantic_collection_effect(candidate, &kind,
                &effect_receiver, &effect_source)
            || kind != PGY_COLLECTION_EFFECT_SHALLOW_MUTATION
            || effect_receiver != binding || effect_source != 0)
            continue;
        uint32_t candidate_id = ast_node_stable_id(candidate);
        if (candidate_id != 0 && candidate_id < seed_id) {
            seed = candidate;
            seed_id = candidate_id;
        }
    }
    return seed != NULL
        && semantic_formal_string_store_landing_select_owned(ctx, seed);
}

bool semantic_formal_string_store_landing_select_value_copy(
    SemanticContext *ctx, const ASTNode *call)
{
    if (ctx == NULL)
        return false;
    const Type *element = call != NULL && ast_call_arg_count(call) == 2
        ? store_landing_receiver_element(ast_call_argument(call, 0), ctx)
        : NULL;
    if (!type_equals(element, TYPE_STRING) && call != NULL
        && ast_call_arg_count(call) == 2) {
        SemanticPublishedValue receiver = semantic_param_publication_value(
            ctx, ast_call_argument(call, 0));
        if (receiver.ok && !receiver.meta
            && type_is_constructed_named(receiver.type, "Array"))
            element = type_get_constructed_arg(receiver.type, 0);
    }
    if (call == NULL || ast_call_arg_count(call) != 2
        || ast_node_stable_id(call) == 0
        || !type_equals(element, TYPE_STRING))
        return false;
    return store_landing_record_for_routine_kind(ctx, call,
        ctx->current_function_decl,
        store_landing_value_formal_id(ast_call_argument(call, 1), ctx),
        PGY_STRING_STORE_LANDING_VALUE_COPY);
}

bool semantic_formal_string_store_landing_select(SemanticContext *ctx, const ASTNode *call,
    size_t ordinal, const ASTNode *root, const ASTNode *routine)
{
    /* Only a String a store builtin keeps, rooted at a by-value or `ref`
     * formal of the routine whose summary records the escape. */
    size_t value_ordinal = 0;
    if (root == NULL && call != NULL && ordinal < ast_call_arg_count(call)) {
        root = ast_call_argument(call, ordinal);
        while (root != NULL && (root->type == AST_MEMBER_ACCESS || root->type == AST_ARRAY_ACCESS))
            root = root->type == AST_MEMBER_ACCESS ? ast_member_object(root) : ast_array_access_array(root);
        if (root != NULL && root->type != AST_IDENTIFIER) root = NULL;
    }
    PublishedNode *row = publication_result_current(ctx, call);
    SemanticPublishedValue value = semantic_param_publication_value(ctx, ast_call_argument(call, ordinal));
    if (row == NULL || root == NULL || routine == NULL || routine->type != AST_FUNC_DECL ||
        !value.ok || value.meta || !type_equals(value.type, TYPE_STRING) || ast_node_stable_id(call) == 0)
        return true;
    if (!semantic_param_publication_checked_array_store(ctx, call, &value_ordinal)) {
        if (row->target_name == NULL || strcmp(row->target_name, "MapSet") != 0 || !row->stdlib ||
            row->argument_count != 3) return true;
        value_ordinal = 2;
    }
    if (ordinal != value_ordinal) return true;
    uint32_t formal_id = 0;
    for (size_t p = 0; p < ast_func_param_count(routine); p++) {
        FuncParam *param = ast_func_param(routine, p);
        if (param != NULL && ast_func_param_stable_id(param) == ast_identifier_binding_syntax_id(root) &&
            (param->mode == PARAM_MODE_DEFAULT || param->mode == PARAM_MODE_REF)) {
            formal_id = ast_func_param_stable_id(param);
        }
    }
    if (formal_id != 0) {
        return store_landing_record_for_routine(
            ctx, call, routine, formal_id);
    }
    return true;
}
