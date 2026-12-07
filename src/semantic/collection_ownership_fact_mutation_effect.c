#include "collection_ownership_fact_result_shared.h"

bool
semantic_collection_record_call_effect_from(ASTNode *call, ASTNode *receiver,
    PgyCollectionOwnershipEffectKind kind, uint32_t source_syntax_id, SemanticContext *ctx)
{
    Symbol *binding = NULL;
    uint32_t binding_id;
    bool member_push_provisional;
    PgyCollectionMemberPath direct_member_path;
    size_t direct_member_formal = SIZE_MAX;
    ParamMode direct_member_mode = PARAM_MODE_DEFAULT;
    if (call == NULL || call->type != AST_CALL || receiver == NULL
        || kind <= PGY_COLLECTION_EFFECT_NONE
        || kind > PGY_COLLECTION_EFFECT_OWNED_STRING_POP
        || (source_syntax_id != 0 && kind != PGY_COLLECTION_EFFECT_OWNED_STRING_PUSH))
        return false;
    PgyCollectionOwnershipFact *fact = receiver_collection_fact(receiver, ctx, &binding);
    bool selected_value_copy = kind == PGY_COLLECTION_EFFECT_SHALLOW_MUTATION
        && ast_call_arg_count(call) == 2
        && collection_call_is_unshadowed_builtin(call, "ArrayPush")
        && ast_call_semantic_callee_decl_id(call) == 0
        && ast_call_semantic_callee_value_binding_id(call) == 0
        && (semantic_formal_string_store_landing_value_copy(call, ctx)
            || semantic_loan_copy_landing_satisfied(
                ctx, ast_call_argument(call, 1)));
    bool selected_member_value_copy = fact != NULL
        && fact->origin == PGY_COLLECTION_ORIGIN_MEMBER_MOVE
        && selected_value_copy;
    bool pending_member_value_copy = fact != NULL
        && fact->origin == PGY_COLLECTION_ORIGIN_MEMBER_MOVE
        && kind == PGY_COLLECTION_EFFECT_SHALLOW_MUTATION
        && semantic_formal_string_store_landing_member_value_copy_candidate_recorded(
            ctx, call);
    bool member_value_copy_preserves_path =
        selected_member_value_copy || pending_member_value_copy;
    member_push_provisional = kind == PGY_COLLECTION_EFFECT_OWNED_STRING_PUSH
        && semantic_collection_owned_element_member_push_provisional(
            receiver, ctx);
    bool direct_parameter_member = member_push_provisional
        && collection_current_parameter_member_path(
            receiver, ctx, &direct_member_formal, &direct_member_mode,
            &direct_member_path);
    bool direct_local_member = member_push_provisional
        && !direct_parameter_member
        && collection_current_local_member_path(
            receiver, ctx, &direct_member_path);
    bool direct_member_receiver =
        direct_parameter_member || direct_local_member;
    if (fact == NULL) {
        if (direct_member_receiver) {
            binding_id = direct_member_path.field_ids[
                direct_member_path.field_count - 1];
            bool current = collection_effect_publish(call, kind, binding_id,
                source_syntax_id, ctx);
            if (!current
                || !semantic_collection_owned_element_requirement_record_member_push(
                    call, receiver, ctx))
                return false;
            return semantic_array_storage_record_return_element_effect(
                receiver, kind, current, false, ctx);
        }
        /* Parameter storage is decided by the interprocedural carriage
         * owner, but the exact store call still needs the same immutable
         * effect receipt as a local receiver.  The carriage consumer then
         * proves whether the formal preserves that effect; it must not
         * reconstruct the store from its spelling. */
        binding_id = receiver_binding_syntax_id(receiver, binding);
        if (binding == NULL || !binding->is_parameter ||
            !collection_array_string_type(binding->type) || binding_id == 0 ||
            binding->decl_syntax_id != binding_id)
            return !ast_call_semantic_collection_effect(
                call, NULL, NULL, NULL);
        bool current = collection_effect_publish(call, kind, binding_id,
            source_syntax_id, ctx);
        return semantic_array_storage_record_return_element_effect(
            receiver, kind, current, false, ctx);
    }
    bool owned_local_drop = kind == PGY_COLLECTION_EFFECT_DROP
        && (fact->element_ownership == PGY_STRING_ARRAY_OWNED_ELEMENTS
            || fact->element_ownership == PGY_STRING_ARRAY_MAP_KEYS_SNAPSHOT)
        && (fact->origin == PGY_COLLECTION_ORIGIN_MAP_KEYS
            || fact->origin == PGY_COLLECTION_ORIGIN_CLONE
            || fact->origin == PGY_COLLECTION_ORIGIN_OWNED_LITERAL
            || fact->origin == PGY_COLLECTION_ORIGIN_BINDING);
    bool owned_local_set = kind == PGY_COLLECTION_EFFECT_OWNED_STRING_SET
        && (fact->element_ownership == PGY_STRING_ARRAY_OWNED_ELEMENTS
            || fact->element_ownership == PGY_STRING_ARRAY_MAP_KEYS_SNAPSHOT)
        && (fact->origin == PGY_COLLECTION_ORIGIN_MAP_KEYS
            || fact->origin == PGY_COLLECTION_ORIGIN_CLONE
            || fact->origin == PGY_COLLECTION_ORIGIN_OWNED_LITERAL
            || fact->origin == PGY_COLLECTION_ORIGIN_BINDING);
    bool owned_local_pop = kind == PGY_COLLECTION_EFFECT_OWNED_STRING_POP
        && (fact->element_ownership == PGY_STRING_ARRAY_OWNED_ELEMENTS
            || fact->element_ownership == PGY_STRING_ARRAY_MAP_KEYS_SNAPSHOT)
        && (fact->origin == PGY_COLLECTION_ORIGIN_MAP_KEYS
            || fact->origin == PGY_COLLECTION_ORIGIN_CLONE
            || fact->origin == PGY_COLLECTION_ORIGIN_OWNED_LITERAL
            || fact->origin == PGY_COLLECTION_ORIGIN_BINDING);
    bool owned_local_push = kind == PGY_COLLECTION_EFFECT_OWNED_STRING_PUSH
        && (fact->element_ownership == PGY_STRING_ARRAY_OWNED_ELEMENTS
            || fact->element_ownership == PGY_STRING_ARRAY_MAP_KEYS_SNAPSHOT)
        && (fact->origin == PGY_COLLECTION_ORIGIN_MAP_KEYS
            || fact->origin == PGY_COLLECTION_ORIGIN_CLONE
            || fact->origin == PGY_COLLECTION_ORIGIN_OWNED_LITERAL
            || fact->origin == PGY_COLLECTION_ORIGIN_BINDING);
    bool borrowed_shallow =
        (fact->origin == PGY_COLLECTION_ORIGIN_BORROWED_LITERAL
            || fact->origin == PGY_COLLECTION_ORIGIN_BINDING)
        && fact->element_ownership == PGY_STRING_ARRAY_BORROWED_ELEMENTS
        && fact->disposition == PGY_COLLECTION_DISPOSITION_LIVE
        && kind == PGY_COLLECTION_EFFECT_SHALLOW_MUTATION
        && collection_call_is_unshadowed_builtin(call, "ArrayPush")
        && ast_call_semantic_callee_decl_id(call) == 0
        && ast_call_semantic_callee_value_binding_id(call) == 0
        && collection_private_push_recorded(ctx, call, receiver,
            receiver_binding_syntax_id(receiver, binding));
    bool owned_initializer_elements_shallow =
        fact->origin == PGY_COLLECTION_ORIGIN_UNKNOWN
        && fact->element_ownership == PGY_STRING_ARRAY_OWNERSHIP_UNKNOWN
        && fact->disposition == PGY_COLLECTION_DISPOSITION_LIVE
        && fact->return_elements_source != NULL
        && fact->return_elements_source_id != 0
        && fact->return_elements_source_id
            == ast_node_stable_id(fact->return_elements_source)
        && (fact->return_elements_source->type == AST_CALL
            || fact->return_elements_source->type == AST_ARRAY_LITERAL)
        && kind == PGY_COLLECTION_EFFECT_SHALLOW_MUTATION
        && source_syntax_id == 0
        && collection_call_is_unshadowed_builtin(call, "ArrayPush")
        && ast_call_semantic_callee_decl_id(call) == 0
        && ast_call_semantic_callee_value_binding_id(call) == 0;
    uint32_t current_owned_source = 0;
    bool owned_initializer_elements_push =
        fact->origin == PGY_COLLECTION_ORIGIN_UNKNOWN
        && fact->element_ownership == PGY_STRING_ARRAY_OWNERSHIP_UNKNOWN
        && fact->disposition == PGY_COLLECTION_DISPOSITION_LIVE
        && fact->return_elements_owned
        && fact->return_elements_source != NULL
        && fact->return_elements_source_id != 0
        && fact->return_elements_source_id
            == ast_node_stable_id(fact->return_elements_source)
        && kind == PGY_COLLECTION_EFFECT_OWNED_STRING_PUSH
        && source_syntax_id != 0
        && ast_call_arg_count(call) == 2
        && collection_call_is_unshadowed_builtin(call, "ArrayPush")
        && ast_call_semantic_callee_decl_id(call) == 0
        && ast_call_semantic_callee_value_binding_id(call) == 0
        && semantic_collection_owned_string_call_result(
            ast_call_argument(call, 1), ctx, &current_owned_source)
        && current_owned_source == source_syntax_id;
    bool call_result_candidate =
        fact->origin == PGY_COLLECTION_ORIGIN_UNKNOWN
        && fact->element_ownership == PGY_STRING_ARRAY_OWNERSHIP_UNKNOWN
        && fact->return_elements_owned
        && fact->return_elements_source != NULL
        && fact->return_elements_source->type == AST_CALL
        && fact->return_elements_source_id != 0
        && fact->return_elements_source_id
            == ast_node_stable_id(fact->return_elements_source)
        && ast_call_semantic_callee_declared_callable(
            fact->return_elements_source)
        && ast_call_semantic_callee_decl_id(
            fact->return_elements_source) != 0
        && ast_call_semantic_callee_value_binding_id(
            fact->return_elements_source) == 0;
    bool call_result_effect = call_result_candidate
        && source_syntax_id == 0
        && ast_call_semantic_callee_decl_id(call) == 0
        && ast_call_semantic_callee_value_binding_id(call) == 0
        && ((kind == PGY_COLLECTION_EFFECT_OWNED_STRING_PUSH
                && fact->disposition == PGY_COLLECTION_DISPOSITION_LIVE
                && ast_call_arg_count(call) == 2
                && collection_call_is_unshadowed_builtin(
                    call, "ArrayPushOwnedString"))
            || (kind == PGY_COLLECTION_EFFECT_OWNED_STRING_SET
                && fact->disposition == PGY_COLLECTION_DISPOSITION_LIVE
                && ast_call_arg_count(call) == 3
                && collection_call_is_unshadowed_builtin(
                    call, "ArraySetOwnedString"))
            || (kind == PGY_COLLECTION_EFFECT_OWNED_STRING_POP
                && fact->disposition == PGY_COLLECTION_DISPOSITION_LIVE
                && ast_call_arg_count(call) == 1
                && collection_call_is_unshadowed_builtin(call, "ArrayPop"))
            || (kind == PGY_COLLECTION_EFFECT_DROP
                && fact->disposition == PGY_COLLECTION_DISPOSITION_LIVE
                && ast_call_arg_count(call) == 1
                && collection_call_is_unshadowed_builtin(
                    call, "ArrayDropOwnedStrings")));
    if (fact->origin != PGY_COLLECTION_ORIGIN_EMPTY_LITERAL
        && !owned_local_drop && !owned_local_set && !owned_local_pop
        && !owned_local_push
        && !borrowed_shallow
        && !owned_initializer_elements_shallow
        && !owned_initializer_elements_push && !call_result_effect
        && !member_push_provisional) {
        return semantic_array_storage_record_return_element_effect(receiver,
            kind,
            !ast_call_semantic_collection_effect(call, NULL, NULL, NULL),
            member_value_copy_preserves_path, ctx);
    }
    if (fact->disposition != (owned_local_drop
            ? PGY_COLLECTION_DISPOSITION_RETIRED
            : PGY_COLLECTION_DISPOSITION_LIVE)) return false;
    binding_id = receiver_binding_syntax_id(receiver, binding);
    if (binding == NULL || !collection_array_string_type(binding->type) || binding_id == 0
        || binding->decl_syntax_id != binding_id) return false;
    /* The parser receipt stays write-once; only its exact recheck is valid. */
    bool current = collection_effect_publish(call, kind, binding_id,
        source_syntax_id, ctx);
    if (current && (call_result_effect
            || owned_initializer_elements_push))
        fact->call_result_effect_pending = true;
    if (current && call_result_effect
        && kind == PGY_COLLECTION_EFFECT_DROP)
        fact->disposition = PGY_COLLECTION_DISPOSITION_RETIRED;
    if (member_push_provisional) {
        /* The exact effect receipt is issued before the deferred aggregate
         * requirement consumes it.  This keeps the collection-effect owner
         * authoritative for both lowering shapes instead of asking the
         * requirement owner to infer ownership from the callee name. */
        if (!current
            || !semantic_collection_owned_element_requirement_record_member_push(
                call, receiver, ctx))
            return false;
        fact->return_elements_owned = true;
        fact->return_elements_source = NULL;
        fact->return_elements_source_id = 0;
    }
    return semantic_array_storage_record_return_element_effect(
        receiver, kind, current, member_value_copy_preserves_path, ctx);
}

bool
semantic_collection_member_value_copy_replay_ready(
    ASTNode *call, ASTNode *receiver, SemanticContext *ctx)
{
    if (semantic_collection_owned_element_member_value_copy_candidate_current(
            call, receiver, ctx, false))
        return true;

    PublishedNode *call_row = call != NULL
        ? publication_result_current(ctx, call) : NULL;
    uint32_t caller_id = call_row != NULL ? call_row->caller_id : 0;
    uint32_t binding_id = receiver != NULL
        && receiver->type == AST_IDENTIFIER
        ? ast_identifier_binding_syntax_id(receiver) : 0;
    PublishedNode *binding_row = ctx != NULL && binding_id != 0
        ? publication_node_by_id(ctx->function_param_publications, binding_id)
        : NULL;
    ASTNode *declaration = binding_row != NULL
        ? (ASTNode *)binding_row->node : NULL;
    ASTNode *initializer = declaration != NULL
        && declaration->type == AST_LET_DECL
        ? ast_let_initializer(declaration) : NULL;
    ASTNode *value = call != NULL && ast_call_arg_count(call) == 2
        ? ast_call_argument(call, 1) : NULL;
    uint32_t builtin = 0;
    const PgyCollectionOwnershipFact *fact = ctx != NULL
        ? semantic_collection_ownership_fact_find(
            ctx, caller_id, binding_id)
        : NULL;
    SemanticPublishedValue receiver_value =
        semantic_param_publication_value(ctx, receiver);

    if (!semantic_formal_string_store_landing_member_value_copy_selected(
            call, ctx)
        || call_row == NULL || call_row->node != call
        || call_row->id != ast_node_stable_id(call)
        || caller_id == 0 || call_row->caller == NULL
        || ast_node_stable_id(call_row->caller) != caller_id
        || !semantic_param_publication_checked_call(ctx, call)
        || !semantic_param_publication_checked_argument(ctx, call, 0)
        || !semantic_param_publication_checked_argument(ctx, call, 1)
        || receiver == NULL || receiver->type != AST_IDENTIFIER
        || ast_identifier_binding_syntax_id(receiver) != binding_id
        || !receiver_value.ok || receiver_value.meta
        || !type_is_constructed_named(receiver_value.type, "Array")
        || !type_equals(type_get_constructed_arg(
                receiver_value.type, 0), TYPE_STRING)
        || !collection_call_is_unshadowed_builtin(
            call, "ArrayPushOwnedString")
        || !ast_call_semantic_callee_builtin_kind(call, &builtin)
        || builtin != BUILTIN_ARRAY_PUSH_OWNED_STRING
        || !semantic_loan_copy_landing_satisfied(ctx, value)
        || fact == NULL || fact->function_syntax_id != caller_id
        || fact->binding_syntax_id != binding_id
        || (fact->disposition != PGY_COLLECTION_DISPOSITION_LIVE
            && fact->disposition != PGY_COLLECTION_DISPOSITION_RETIRED))
        return false;

    bool member_path_current =
        semantic_collection_owned_element_member_value_copy_candidate_current(
            call, receiver, ctx, true);
    if (member_path_current)
        return true;

    bool independent_clone = binding_row != NULL
        && binding_row->id == binding_id
        && declaration != NULL && declaration->type == AST_LET_DECL
        && ast_node_stable_id(declaration) == binding_id
        && !ast_let_is_alias(declaration)
        && initializer != NULL && initializer->type == AST_CALL
        && fact->origin == PGY_COLLECTION_ORIGIN_CLONE
        && fact->element_ownership == PGY_STRING_ARRAY_OWNED_ELEMENTS
        && fact->origin_syntax_id == ast_node_stable_id(initializer)
        && fact->source_binding_syntax_id == 0
        && fact->member_move_source == NULL
        && fact->member_move_source_id == 0
        && semantic_loan_copy_landing_satisfied(ctx, initializer);
    return independent_clone;
}

bool
semantic_collection_record_member_value_copy_replay_effect(
    ASTNode *call, ASTNode *receiver, SemanticContext *ctx)
{
    PublishedNode *call_row = call != NULL
        ? publication_result_current(ctx, call) : NULL;
    uint32_t binding_id = receiver != NULL
        && receiver->type == AST_IDENTIFIER
        ? ast_identifier_binding_syntax_id(receiver) : 0;

    if (!semantic_collection_member_value_copy_replay_ready(
            call, receiver, ctx)
        || call_row == NULL || call_row->caller_id == 0
        || binding_id == 0)
        return false;

    bool current = collection_effect_publish(call,
        PGY_COLLECTION_EFFECT_OWNED_STRING_PUSH, binding_id, 0, ctx);
    return semantic_array_storage_record_return_element_effect(
        receiver, PGY_COLLECTION_EFFECT_OWNED_STRING_PUSH,
        current, false, ctx);
}

static bool
owned_string_mutation_effect_current(
    const ASTNode *call,
    const ASTNode *receiver,
    SemanticContext *ctx,
    PgyCollectionOwnershipEffectKind expected_kind,
    size_t expected_arity,
    const char *expected_name)
{
    Symbol *binding = NULL;
    uint32_t kind = 0, receiver_id = 0, source_id = 0;
    uint32_t expected_receiver, current_source = 0;
    if (call == NULL || call->type != AST_CALL || receiver == NULL ||
        ast_call_arg_count(call) != expected_arity ||
        ast_call_argument(call, 0) != receiver ||
        !ast_call_semantic_collection_effect(call, &kind, &receiver_id,
            &source_id) || kind != (uint32_t)expected_kind)
        return false;
    (void)receiver_collection_fact((ASTNode *)receiver, ctx, &binding);
    expected_receiver = receiver_binding_syntax_id((ASTNode *)receiver,
        binding);
    if (expected_receiver == 0
        && expected_kind == PGY_COLLECTION_EFFECT_OWNED_STRING_PUSH) {
        PgyCollectionMemberPath direct_path;
        ASTNode *direct_function = NULL;
        size_t direct_formal = SIZE_MAX;
        ParamMode direct_mode = PARAM_MODE_DEFAULT;
        bool direct_current = collection_current_parameter_member_path(
            receiver, ctx, &direct_formal, &direct_mode, &direct_path);
        if (!direct_current)
            direct_current = collection_current_local_member_path(
                receiver, ctx, &direct_path);
        if (!direct_current)
            direct_current = collection_published_parameter_member_path(
                receiver, ctx, &direct_function, &direct_formal,
                &direct_mode, &direct_path);
        if (!direct_current)
            direct_current = collection_published_local_member_path(
                receiver, ctx, &direct_function, &direct_path);
        if (direct_current)
            expected_receiver = direct_path.field_ids[
                direct_path.field_count - 1];
    }
    if (expected_receiver == 0 || receiver_id != expected_receiver)
        return false;
    if (source_id == 0)
        return collection_call_is_unshadowed_builtin(call, expected_name);
    return expected_kind == PGY_COLLECTION_EFFECT_OWNED_STRING_PUSH
        && collection_call_is_unshadowed_builtin(call, "ArrayPush")
        && semantic_collection_owned_string_call_result(
            ast_call_argument(call, 1), ctx, &current_source)
        && current_source == source_id;
}

bool
semantic_collection_owned_string_push_effect_current(
    const ASTNode *call,
    const ASTNode *receiver,
    SemanticContext *ctx)
{
    return owned_string_mutation_effect_current(call, receiver, ctx,
        PGY_COLLECTION_EFFECT_OWNED_STRING_PUSH, 2,
        "ArrayPushOwnedString");
}

bool
semantic_collection_owned_string_set_effect_current(
    const ASTNode *call,
    const ASTNode *receiver,
    SemanticContext *ctx)
{
    return owned_string_mutation_effect_current(call, receiver, ctx,
        PGY_COLLECTION_EFFECT_OWNED_STRING_SET, 3,
        "ArraySetOwnedString");
}

bool
semantic_collection_owned_string_pop_effect_current(
    const ASTNode *call,
    const ASTNode *receiver,
    SemanticContext *ctx)
{
    return owned_string_mutation_effect_current(call, receiver, ctx,
        PGY_COLLECTION_EFFECT_OWNED_STRING_POP, 1, "ArrayPop");
}

bool
semantic_collection_owned_string_pop_receipt_ready(
    const ASTNode *call,
    const ASTNode *receiver)
{
    uint32_t kind = 0, receiver_id = 0, source_id = 0;
    return call != NULL && call->type == AST_CALL
        && receiver != NULL && receiver->type == AST_IDENTIFIER
        && ast_call_arg_count(call) == 1
        && ast_call_argument(call, 0) == receiver
        && collection_call_is_unshadowed_builtin(call, "ArrayPop")
        && ast_call_semantic_collection_effect(
            call, &kind, &receiver_id, &source_id)
        && kind == PGY_COLLECTION_EFFECT_OWNED_STRING_POP
        && receiver_id != 0
        && receiver_id == ast_identifier_binding_syntax_id(receiver)
        && source_id == 0;
}

ASTNode *
collection_direct_let_for_binding(ASTNode *body, uint32_t binding_syntax_id)
{
    if (body == NULL || body->type != AST_BLOCK || binding_syntax_id == 0)
        return NULL;
    for (size_t i = 0; i < ast_block_statement_count(body); i++) {
        ASTNode *stmt = ast_block_statement(body, i);
        if (stmt != NULL && stmt->type == AST_LET_DECL
            && ast_node_stable_id(stmt) == binding_syntax_id)
            return stmt;
    }
    return NULL;
}

bool
collection_owned_string_inputs_empty(const IndexedStringResultInputs *inputs)
{
    return inputs != NULL && !inputs->prepared && inputs->calls == NULL
        && inputs->dependencies == NULL && inputs->call_count == 0
        && inputs->call_capacity == 0 && inputs->sealed_calls == 0
        && inputs->dependency_count == 0 && inputs->dependency_capacity == 0
        && inputs->sealed_dependencies == 0 && inputs->option == NULL
        && inputs->permanents == NULL && inputs->permanent_count == 0
        && inputs->permanent_capacity == 0 && inputs->sealed_permanents == 0;
}

bool
collection_owned_string_call_fact_current(
    const ASTNode *call, SemanticContext *ctx, PublishedNode **row_out)
{
    if (row_out != NULL)
        *row_out = NULL;
    if (ctx == NULL || call == NULL || call->type != AST_CALL
        || !publication_generation_ready(ctx)
        || (!ctx->function_param_publications->pending
            && !ctx->function_param_publications->inputs_ready))
        return false;
    PublishedNode *row = publication_node(
        ctx->function_param_publications, call, false);
    if (row == NULL || row->node != call
        || row->id != ast_node_stable_id(call)
        || !publication_call_ready(ctx, row) || !row->value_present || row->meta
        || row->value_shape != AST_CALL || row->value_type != TYPE_STRING
        || !row->string_value)
        return false;
    for (size_t p = 0; p < row->argument_count; p++) {
        const PublishedCallArgument *arg = &row->arguments[p];
        PublishedNode *value = publication_node(
            ctx->function_param_publications, arg->node, false);
        if (value == NULL || value->node != arg->node || value->id != arg->id
            || !value->value_present || value->meta
            || value->value_type == NULL || value->value_type == TYPE_UNKNOWN
            || value->value_type != arg->type || value->value_shape != arg->shape
            || (arg->shape == AST_IDENTIFIER
                && value->binding_id != arg->binding)
            || (arg->shape == AST_CALL && !publication_call_ready(ctx, value)))
            return false;
    }
    if (row_out != NULL)
        *row_out = row;
    return true;
}
