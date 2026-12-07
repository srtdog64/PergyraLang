#include "collection_owned_element_requirement_owner_shared.h"

bool
semantic_collection_owned_element_requirement_record_argument(
    ASTNode *call, ASTNode *callee_decl, size_t argument_index, size_t formal_index,
    ASTNode *argument, const Type *argument_type, ParamMode parameter_mode,
    SemanticContext *ctx)
{
    CollectionOwnedElementRequirementStore *store;
    FuncParam *target_parameter;
    uint32_t function_id;
    uint32_t caller_id;
    uint32_t binding_id = 0;
    size_t target;
    PgyStringArrayOwnership ownership = PGY_STRING_ARRAY_OWNERSHIP_UNKNOWN;

    bool exclusive_storage = false;
    uint32_t pending_binding_id = 0;
    size_t pending_sequence = 0;
    ArrayStorageReturnElementReceipt element_use = {0};
    bool forwarded_formal = false;
    bool detached_member_requires_release = false;
    ASTNode *aggregate_member_function = NULL;
    const ASTNode *aggregate_member_source = NULL;
    uint32_t aggregate_member_function_id = 0;
    uint32_t aggregate_member_formal_id = 0;
    uint32_t aggregate_member_source_id = 0;
    uint32_t aggregate_member_source_binding_id = 0;
    uint32_t aggregate_member_leaf_field_id = 0;
    uint64_t aggregate_member_source_birth_serial = 0;
    uint32_t aggregate_member_field_ids[PGY_COLLECTION_MEMBER_PATH_LIMIT] = {0};
    size_t aggregate_member_formal_ordinal = SIZE_MAX;
    size_t aggregate_member_field_count = 0;
    size_t aggregate_member_pending_sequence = SIZE_MAX;
    ParamMode aggregate_member_formal_mode = PARAM_MODE_DEFAULT;
    bool aggregate_member_premise = false;
    bool array = type_is_constructed_named(argument_type, "Array");
    bool string_array = collection_owned_is_string_array(argument_type);
    /* Every own Array handoff needs a final currency snapshot for its call,
     * formal, type and storage identity. Element-ownership evidence remains
     * String-specific below. */
    bool own_transfer = parameter_mode == PARAM_MODE_OWN && array;
    bool inout_string = parameter_mode == PARAM_MODE_MUT_REF && string_array;
    bool default_string = parameter_mode == PARAM_MODE_DEFAULT && string_array;
    Symbol *detached_binding = ctx != NULL && argument != NULL
        && argument->type == AST_IDENTIFIER
        ? scope_lookup(ctx->scope, ast_identifier_name(argument)) : NULL;
    uint32_t detached_binding_id = detached_binding != NULL
        ? ast_identifier_binding_syntax_id(argument) : 0;
    /* The same finalizer owns the release proof for a detached field of any
     * Array element type.  String-element requirements reach this store
     * already; a plain Array needs this exact storage-only route so a
     * later-declared callee cannot turn a provisional detach grant into
     * unproved cleanup authority. */
    bool detached_member_own = parameter_mode == PARAM_MODE_OWN && array
        && detached_binding != NULL && detached_binding_id != 0
        && detached_binding_id == detached_binding->decl_syntax_id
        && !detached_binding->is_host_field && !detached_binding->is_consumed
        && !detached_binding->has_escaped_array_storage
        && detached_binding->has_exclusive_array_storage
        && detached_binding->array_storage_member_move_source != NULL
        && detached_binding->array_storage_member_move_source_id != 0
        && detached_binding->array_storage_member_move_root_binding_id != 0;
    if (!collection_owned_record_default_aggregate_actual(call, callee_decl,
            argument_index, formal_index, argument, argument_type,
            parameter_mode, ctx))
        return false;
    if ((!own_transfer && !inout_string && !default_string
            && !detached_member_own)
        || !array)
        return true;
    store = ctx != NULL ? ctx->collection_owned_element_requirements : NULL;
    function_id = ast_node_stable_id(callee_decl);
    caller_id = ctx != NULL ? ast_node_stable_id(ctx->current_function_decl) : 0;
    /* An intent has typed value bindings rather than FuncParam rows.  Its
     * transitive storage effect is owned by function_param_flow_intent_call,
     * while each action call records its ordinary routine requirements when
     * the intent body is checked.  Validate this exact intent actual here but
     * do not manufacture a second parameter identity or requirement graph. */
    if (callee_decl != NULL && callee_decl->type == AST_INTENT_DECL) {
        size_t binding_count = 0;
        ASTNode **bindings = ast_intent_decl_bindings(
            callee_decl, &binding_count);
        ASTNode *binding = formal_index < binding_count
            ? bindings[formal_index] : NULL;
        if (store == NULL || store->program != ctx->program_root
            || call == NULL || call->type != AST_CALL || argument == NULL
            || ast_node_stable_id(call) == 0 || function_id == 0
            || ast_call_semantic_callee_decl_id(call) != function_id
            || !ast_call_semantic_callee_declared_callable(call)
            || ast_call_semantic_callee_value_binding_id(call) != 0
            || ast_call_semantic_callee_is_stdlib(call)
            || argument_index >= ast_call_arg_count(call)
            || ast_call_argument(call, argument_index) != argument
            || ast_node_stable_id(argument) == 0
            || binding == NULL || binding->type != AST_INTENT_VALUE
            || ast_node_stable_id(binding) == 0
            || parameter_mode != PARAM_MODE_DEFAULT)
            return collection_owned_requirement_failure(ctx, call,
                "missing intent collection-call value-binding identity");
        return true;
    }
    if (store == NULL || store->program != ctx->program_root
        || call == NULL || call->type != AST_CALL || argument == NULL
        || ast_node_stable_id(call) == 0
        || ((own_transfer || inout_string) && caller_id == 0)
        || callee_decl == NULL || callee_decl->type != AST_FUNC_DECL
        || function_id == 0
        || ast_call_semantic_callee_decl_id(call) != function_id
        || !ast_call_semantic_callee_declared_callable(call)
        || ast_call_semantic_callee_value_binding_id(call) != 0
        || ast_call_semantic_callee_is_stdlib(call)
        || formal_index >= ast_func_param_count(callee_decl)
        || argument_index >= ast_call_arg_count(call)
        || ast_call_argument(call, argument_index) != argument
        || ast_node_stable_id(argument) == 0)
        return collection_owned_requirement_failure(ctx, call, "missing collection-call declaration identity");
    target_parameter = ast_func_param(callee_decl, formal_index);
    if (target_parameter == NULL || target_parameter->mode != parameter_mode
        || ast_func_param_stable_id(target_parameter) == 0
        || target_parameter->type == NULL
        || ast_node_stable_id(target_parameter->type) == 0)
        return collection_owned_requirement_failure(ctx, call, "missing collection-call formal identity");
    /* Own temporaries remain governed by the existing named-source boundary.
     * A default Array<String> temporary is retained as an exact call actual;
     * finalization asks for its immutable element receipt only when the
     * callee's mutation requirement is active. */
    if (argument->type != AST_IDENTIFIER && own_transfer)
        return true;
    if (argument->type != AST_IDENTIFIER && inout_string)
        return collection_owned_requirement_failure(
            ctx, call, "inout Array<String> actual is not a named place");
    /* Parameter placeholders may still be UNKNOWN for forward declarations.
     * Only an exact typed deep-drop seed will activate this target later. */
    if (!collection_owned_requirement_parameter_row(store, function_id,
            ast_func_param_stable_id(target_parameter), &target))
        return collection_owned_requirement_failure(ctx, call, "target allocation failed");
    if (!collection_owned_requirement_bind_parameter_identity(
            store, target, callee_decl, target_parameter, formal_index))
        return collection_owned_requirement_failure(ctx, call,
            "collection-call target formal identity changed");
    if (argument->type == AST_IDENTIFIER) {
        Symbol *binding = scope_lookup(ctx->scope, ast_identifier_name(argument));
        const PgyCollectionOwnershipFact *fact;
        binding_id = ast_identifier_binding_syntax_id(argument);
        if (binding == NULL || binding_id == 0
            || binding_id != binding->decl_syntax_id)
            return collection_owned_requirement_failure(ctx, call, "missing actual binding identity");
        if (own_transfer && collection_owned_is_string_array(argument_type)
            && !semantic_indexed_string_borrow_owner_transfer_allowed(argument, ctx)) return false;
        if (own_transfer && (binding->is_host_field || (binding->is_parameter
            && binding->param_mode != PARAM_MODE_OWN)))
            return collection_owned_requirement_failure(ctx, call, "borrowed or hosted array cannot be transferred by own");
        /* An own handoff consumes storage even when the callee has no
         * element-drop seed. Do not forward a known stored descriptor alias. */
        if (own_transfer && binding->has_escaped_array_storage) {
            semantic_error_with_hints(ctx, PGY_CODE_SEM_BORROW_ESCAPE,
                PGY_CAUSE_BORROW_ESCAPE, PGY_FIX_USE_MOVE_OR_RETAIN_BINDING,
                argument, "An own Array argument cannot transfer escaped array storage from '%s'",
                binding->name != NULL ? binding->name : "<array>");
            return false;
        }
        fact = semantic_collection_ownership_fact_find(ctx, caller_id, binding_id);
        exclusive_storage = binding->has_exclusive_array_storage;
        detached_member_requires_release = exclusive_storage
            && binding->array_storage_member_move_source != NULL
            && binding->array_storage_member_move_source_id != 0
            && binding->array_storage_member_move_root_binding_id != 0;
        if (semantic_array_storage_has_pending(binding)
            || (fact != NULL && fact->return_elements_source != NULL)
            || semantic_array_storage_has_pending_elements(ctx, binding_id)) {
            pending_binding_id = binding->decl_syntax_id;
            pending_sequence = semantic_array_storage_pending_sequence(ctx);
        }
        if (fact != NULL) {
            ownership = fact->element_ownership;
        } else if (own_transfer && !binding->is_parameter
            && collection_owned_is_string_array(argument_type)) {
            return collection_owned_requirement_failure(ctx, call, "missing local collection fact");
        }
        if (inout_string && fact != NULL) {
            size_t source_formal = SIZE_MAX;
            ParamMode source_mode = PARAM_MODE_DEFAULT;
            size_t source_field_count = 0;
            uint32_t source_fields[PGY_COLLECTION_MEMBER_PATH_LIMIT] = {0};
            ASTNode *source_function = ctx->current_function_decl;
            bool current_member =
                collection_member_move_pending_call_parameter_path(
                    fact, binding, ctx, call, callee_decl,
                    argument_index, formal_index,
                    &source_formal, &source_mode,
                    source_fields, &source_field_count,
                    &aggregate_member_pending_sequence);
            FuncParam *source_parameter = current_member
                && source_function != NULL
                && source_formal < ast_func_param_count(source_function)
                ? ast_func_param(source_function, source_formal) : NULL;
            if (current_member && source_parameter != NULL
                && source_field_count != 0
                && source_field_count <= PGY_COLLECTION_MEMBER_PATH_LIMIT
                && ast_node_stable_id(source_function) != 0
                && ast_func_param_stable_id(source_parameter) != 0
                && source_parameter->mode == source_mode
                && fact->member_move_source != NULL
                && fact->member_move_source_id != 0
                && ast_node_stable_id(fact->member_move_source)
                    == fact->member_move_source_id) {
                aggregate_member_function = source_function;
                aggregate_member_source = fact->member_move_source;
                aggregate_member_function_id =
                    ast_node_stable_id(source_function);
                aggregate_member_formal_id =
                    ast_func_param_stable_id(source_parameter);
                aggregate_member_source_id = fact->member_move_source_id;
                aggregate_member_source_binding_id =
                    fact->source_binding_syntax_id;
                aggregate_member_leaf_field_id = fact->origin_syntax_id;
                aggregate_member_source_birth_serial =
                    fact->source_birth_serial;
                memcpy(aggregate_member_field_ids, source_fields,
                    source_field_count * sizeof(*source_fields));
                aggregate_member_formal_ordinal = source_formal;
                aggregate_member_field_count = source_field_count;
                aggregate_member_formal_mode = source_mode;
                aggregate_member_premise = true;
                if (!collection_owned_require_prior_member_reads(store,
                        aggregate_member_function_id,
                        aggregate_member_formal_id,
                        aggregate_member_source,
                        aggregate_member_source_id,
                        aggregate_member_source_binding_id,
                        aggregate_member_leaf_field_id,
                        aggregate_member_source_birth_serial,
                        aggregate_member_field_ids,
                        aggregate_member_field_count))
                    return collection_owned_requirement_failure(ctx, call,
                        "moved-member read prefix identity changed");
            }
        }
        size_t source_formal = SIZE_MAX;
        ParamMode source_mode = PARAM_MODE_DEFAULT;
        bool parameter_carrier = false;
        bool default_forward = default_string
            && ctx->current_function_decl != NULL
            && semantic_collection_owned_element_parameter_carrier_current(
                argument, ctx->current_function_decl, ctx,
                &source_formal, &source_mode, &parameter_carrier);
        if (default_string && parameter_carrier && !default_forward)
            return collection_owned_requirement_failure(ctx, call,
                "default Array<String> carrier identity is not current");
        if (default_forward
            || (binding->is_parameter
                && (binding->param_mode == PARAM_MODE_OWN
                    || (inout_string
                        && binding->param_mode == PARAM_MODE_MUT_REF)))) {
            forwarded_formal = true;
            size_t source;
            OwnedElementForwardingEdge *grown;
            ASTNode *source_function = ctx->current_function_decl;
            FuncParam *source_parameter = default_forward
                && source_formal < ast_func_param_count(source_function)
                ? ast_func_param(source_function, source_formal)
                : formal_for_binding(source_function, binding_id,
                    binding->param_mode);
            uint32_t source_id = source_parameter != NULL
                ? ast_func_param_stable_id(source_parameter) : 0;
            size_t source_ordinal = default_forward ? source_formal : SIZE_MAX;
            if (!default_forward && source_parameter != NULL) {
                for (size_t i = 0;
                     i < ast_func_param_count(source_function); i++)
                    if (ast_func_param(source_function, i) == source_parameter) {
                        source_ordinal = i;
                        break;
                    }
            }
            if (source_parameter == NULL || source_id == 0
                || source_ordinal == SIZE_MAX
                || (default_forward && source_parameter->mode != source_mode)
                || !collection_owned_requirement_parameter_row(
                    store, caller_id, source_id, &source)
                || !collection_owned_requirement_bind_parameter_identity(
                    store, source, source_function, source_parameter,
                    source_ordinal))
                return collection_owned_requirement_failure(ctx, call, "forwarding source identity failed");
            if (store->edge_count == SIZE_MAX)
                return collection_owned_requirement_failure(ctx, call, "forwarding edge allocation failed");
            grown = collection_owned_requirement_rows_reserve(store->edges,
                &store->edge_capacity, store->edge_count + 1,
                sizeof(*store->edges));
            if (grown == NULL)
                return collection_owned_requirement_failure(ctx, call, "forwarding edge allocation failed");
            store->edges = grown;
            store->edges[store->edge_count++] =
                (OwnedElementForwardingEdge){source, target};
        }
    }
    /* A direct aggregate field does not have an Array binding whose element
     * receipt can be replayed.  Preserve the already-owned typed member path
     * instead; finalization delegates its proof to the aggregate member owner
     * after every caller and return edge has been published. */
    if (default_string && argument->type == AST_MEMBER_ACCESS
        && !forwarded_formal) {
        PgyCollectionMemberPath member_path;
        size_t source_formal = SIZE_MAX;
        ParamMode source_mode = PARAM_MODE_DEFAULT;
        ASTNode *source_function = ctx->current_function_decl;
        bool parameter_member = collection_current_parameter_member_path(
            argument, ctx, &source_formal, &source_mode, &member_path);
        bool local_member = !parameter_member
            && collection_current_local_member_path(
                argument, ctx, &member_path);
        FuncParam *source_parameter = parameter_member
            && source_function != NULL
            && source_formal < ast_func_param_count(source_function)
            ? ast_func_param(source_function, source_formal) : NULL;
        if ((parameter_member || local_member)
            && source_function != NULL
            && source_function->type == AST_FUNC_DECL
            && ast_node_stable_id(source_function) != 0
            && member_path.root != NULL
            && member_path.root_binding_id != 0
            && member_path.field_count != 0
            && member_path.field_count <= PGY_COLLECTION_MEMBER_PATH_LIMIT
            && (!parameter_member
                || (source_parameter != NULL
                    && source_parameter->mode == source_mode
                    && ast_func_param_stable_id(source_parameter)
                        == member_path.root_binding_id))) {
            aggregate_member_function = source_function;
            aggregate_member_source = argument;
            aggregate_member_function_id =
                ast_node_stable_id(source_function);
            aggregate_member_formal_id = parameter_member
                ? ast_func_param_stable_id(source_parameter) : 0;
            aggregate_member_source_id = ast_node_stable_id(argument);
            aggregate_member_source_binding_id =
                member_path.root_binding_id;
            aggregate_member_leaf_field_id =
                member_path.field_ids[member_path.field_count - 1];
            aggregate_member_source_birth_serial = 0;
            memcpy(aggregate_member_field_ids, member_path.field_ids,
                member_path.field_count * sizeof(*member_path.field_ids));
            aggregate_member_formal_ordinal = parameter_member
                ? source_formal : SIZE_MAX;
            aggregate_member_field_count = member_path.field_count;
            aggregate_member_formal_mode = source_mode;
            aggregate_member_premise = true;
        }
    }
    if ((own_transfer || default_string)
        && collection_owned_is_string_array(argument_type)
        && !forwarded_formal
        && !semantic_array_storage_capture_element_use(
            argument, ctx, &element_use)
        && own_transfer)
        return collection_owned_requirement_failure(ctx, call,
            "missing current element-use identity");
    if (inout_string && !forwarded_formal)
        (void)semantic_array_storage_capture_element_use(
            argument, ctx, &element_use);
    if (store->actual_count == SIZE_MAX)
        return collection_owned_requirement_failure(ctx, call, "actual snapshot allocation failed");
    OwnedElementActualSnapshot *grown = collection_owned_requirement_rows_reserve(store->actuals,
        &store->actual_capacity, store->actual_count + 1,
        sizeof(*store->actuals));
    if (grown == NULL)
        return collection_owned_requirement_failure(ctx, call, "actual snapshot allocation failed");
    store->actuals = grown;
    store->actuals[store->actual_count++] = (OwnedElementActualSnapshot){
        .call = call, .call_id = ast_node_stable_id(call),
        .callee_decl = callee_decl, .callee_id = function_id,
        .ordinal = argument_index, .formal_ordinal = formal_index, .formal = target_parameter,
        .formal_id = ast_func_param_stable_id(target_parameter),
        .formal_type = target_parameter->type,
        .formal_type_id = ast_node_stable_id(target_parameter->type),
        .argument = argument, .argument_id = ast_node_stable_id(argument),
        .argument_type = argument_type, .target = target,
        .parameter_mode = parameter_mode,
        .element_ownership = ownership, .exclusive_storage = exclusive_storage,
        .pending_binding_id = pending_binding_id,
        .element_use = element_use,
        .forwarded_formal = forwarded_formal,
        .aggregate_member_function = aggregate_member_function,
        .aggregate_member_source = aggregate_member_source,
        .aggregate_member_function_id = aggregate_member_function_id,
        .aggregate_member_formal_id = aggregate_member_formal_id,
        .aggregate_member_source_id = aggregate_member_source_id,
        .aggregate_member_source_binding_id =
            aggregate_member_source_binding_id,
        .aggregate_member_leaf_field_id = aggregate_member_leaf_field_id,
        .aggregate_member_source_birth_serial =
            aggregate_member_source_birth_serial,
        .aggregate_member_formal_ordinal = aggregate_member_formal_ordinal,
        .aggregate_member_field_count = aggregate_member_field_count,
        .aggregate_member_pending_sequence =
            aggregate_member_pending_sequence,
        .aggregate_member_formal_mode = aggregate_member_formal_mode,
        .aggregate_member_premise = aggregate_member_premise,
        .detached_member_requires_release = detached_member_requires_release,
        .pending_sequence = pending_sequence};
    if (aggregate_member_premise)
        memcpy(store->actuals[store->actual_count - 1]
                .aggregate_member_field_ids,
            aggregate_member_field_ids,
            aggregate_member_field_count
                * sizeof(*aggregate_member_field_ids));
    if (own_transfer && collection_owned_is_string_array(argument_type))
        semantic_indexed_string_borrow_invalidate_deep_drop(argument, ctx);
    return !ctx->has_error;
}

/* The inout call itself may replace the caller's element-ownership fact, so
 * finalization cannot replay the pre-call premise through the post-call fact.
 * Validate the immutable receipt issued at the exact argument instead.  The
 * receipt still fails closed on caller, binding, dependency and publication
 * drift; a borrowed premise was never issued as owned in the first place. */
bool
collection_owned_inout_element_premise_current(
    SemanticContext *ctx, const OwnedElementActualSnapshot *actual)
{
    const ArrayStorageReturnElementReceipt *receipt;
    PublishedNode *row;
    const ASTNode *dependency;

    if (ctx == NULL || actual == NULL || actual->argument == NULL)
        return false;
    receipt = &actual->element_use;
    if (!receipt->owned || receipt->function_id == 0
        || (receipt->dependency_call == NULL)
            != (receipt->dependency_call_id == 0))
        return false;
    row = publication_node(ctx->function_param_publications,
        actual->argument, false);
    if (row == NULL || row->node != actual->argument
        || row->id == 0 || row->id != actual->argument_id
        || row->id != ast_node_stable_id(actual->argument)
        || !row->value_present || row->meta || row->value_type == NULL
        || row->value_type == TYPE_UNKNOWN
        || !type_equals(row->value_type, actual->argument_type)
        || row->caller == NULL || row->caller_id != receipt->function_id
        || row->caller_id != ast_node_stable_id(row->caller))
        return false;
    if (actual->argument->type != AST_IDENTIFIER
        || receipt->binding_id == 0
        || receipt->binding_id
            != ast_identifier_binding_syntax_id(actual->argument)
        || row->binding_id != receipt->binding_id)
        return false;
    dependency = receipt->dependency_call;
    if (dependency == NULL)
        return true;
    if (receipt->dependency_call_id != ast_node_stable_id(dependency)
        || (dependency->type != AST_CALL
            && dependency->type != AST_ARRAY_LITERAL))
        return false;
    if (dependency->type == AST_CALL)
        return semantic_array_storage_owned_string_result_current(
            ctx, dependency);
    const ASTNode *nested = NULL;
    return semantic_array_storage_return_elements_owned(
            (ASTNode *)dependency, ctx, &nested)
        && nested == NULL;
}
