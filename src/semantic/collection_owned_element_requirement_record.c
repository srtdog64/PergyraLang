#include "collection_owned_element_requirement_owner_shared.h"

bool
semantic_collection_owned_element_requirement_record_member_read(
    ASTNode *call, ASTNode *callee_decl, size_t argument_index,
    ASTNode *argument, ParamMode parameter_mode, SemanticContext *ctx)
{
    CollectionOwnedElementRequirementStore *store = ctx != NULL
        ? ctx->collection_owned_element_requirements : NULL;
    ASTNode *source_function = ctx != NULL
        ? ctx->current_function_decl : NULL;
    Symbol *binding = ctx != NULL && argument != NULL
        && argument->type == AST_IDENTIFIER
        ? scope_lookup(ctx->scope, ast_identifier_name(argument)) : NULL;
    uint32_t binding_id = argument != NULL
        ? ast_identifier_binding_syntax_id(argument) : 0;
    const PgyCollectionOwnershipFact *fact = binding != NULL
        && source_function != NULL
        ? semantic_collection_ownership_fact_find(ctx,
            ast_node_stable_id(source_function), binding_id) : NULL;
    size_t target_formal = SIZE_MAX;
    size_t source_formal = SIZE_MAX;
    ParamMode source_mode = PARAM_MODE_DEFAULT;
    uint32_t field_ids[PGY_COLLECTION_MEMBER_PATH_LIMIT] = {0};
    size_t field_count = 0;
    bool selected = ctx != NULL && call != NULL && callee_decl != NULL
        && semantic_param_publication_selected_formal_for_actual(
            ctx, call, callee_decl, argument_index, &target_formal);
    bool member_current = fact != NULL && binding != NULL
        && collection_member_move_call_entry_parameter_path(
            fact, binding, ctx, &source_formal, &source_mode,
            field_ids, &field_count);
    FuncParam *target_parameter = selected && callee_decl != NULL
        && target_formal < ast_func_param_count(callee_decl)
        ? ast_func_param(callee_decl, target_formal) : NULL;
    FuncParam *source_parameter = source_function != NULL
        && source_formal < ast_func_param_count(source_function)
        ? ast_func_param(source_function, source_formal) : NULL;

    if (ctx == NULL || store == NULL || store->program != ctx->program_root
        || (parameter_mode != PARAM_MODE_DEFAULT
            && parameter_mode != PARAM_MODE_REF)
        || call == NULL || call->type != AST_CALL
        || callee_decl == NULL || callee_decl->type != AST_FUNC_DECL
        || argument == NULL || argument->type != AST_IDENTIFIER
        || argument_index >= ast_call_arg_count(call)
        || ast_call_argument(call, argument_index) != argument
        || ast_node_stable_id(call) == 0
        || ast_node_stable_id(callee_decl) == 0
        || ast_call_semantic_callee_decl_id(call)
            != ast_node_stable_id(callee_decl)
        || ast_call_semantic_callee_value_binding_id(call) != 0
        || !ast_call_semantic_callee_declared_callable(call)
        || ast_call_semantic_callee_is_stdlib(call)
        || binding == NULL || binding_id == 0
        || binding->decl_syntax_id != binding_id
        || !selected || target_parameter == NULL
        || target_parameter->mode != parameter_mode
        || ast_func_param_stable_id(target_parameter) == 0
        || source_function == NULL
        || source_function->type != AST_FUNC_DECL
        || ast_node_stable_id(source_function) == 0
        || !member_current || source_parameter == NULL
        || source_parameter->mode != source_mode
        || ast_func_param_stable_id(source_parameter) == 0
        || fact == NULL || fact->member_move_source == NULL
        || fact->member_move_source_id == 0
        || ast_node_stable_id(fact->member_move_source)
            != fact->member_move_source_id
        || fact->source_binding_syntax_id == 0
        || fact->origin_syntax_id == 0
        || fact->source_birth_serial == 0
        || field_count == 0
        || field_count > PGY_COLLECTION_MEMBER_PATH_LIMIT)
        return collection_owned_requirement_failure(ctx, call,
            "missing moved-member declared-read identity");
    for (size_t i = 0; i < store->member_read_count; i++) {
        OwnedElementMemberRead *read = &store->member_reads[i];
        if (read->call != call || read->actual_ordinal != argument_index)
            continue;
        bool same = read->call_id == ast_node_stable_id(call)
            && read->callee_decl == callee_decl
            && read->callee_id == ast_node_stable_id(callee_decl)
            && read->argument == argument
            && read->argument_id == ast_node_stable_id(argument)
            && read->argument_binding_id == binding_id
            && read->target_formal_ordinal == target_formal
            && read->target_formal_id
                == ast_func_param_stable_id(target_parameter)
            && read->target_mode == parameter_mode
            && read->source_function == source_function
            && read->source_function_id
                == ast_node_stable_id(source_function)
            && read->source_formal_ordinal == source_formal
            && read->source_formal_id
                == ast_func_param_stable_id(source_parameter)
            && read->source_mode == source_mode
            && read->member_source == fact->member_move_source
            && read->member_source_id == fact->member_move_source_id
            && read->root_binding_id == fact->source_binding_syntax_id
            && read->leaf_field_id == fact->origin_syntax_id
            && read->source_birth_serial == fact->source_birth_serial
            && read->field_count == field_count
            && memcmp(read->field_ids, field_ids,
                field_count * sizeof(*field_ids)) == 0;
        if (!same)
            return collection_owned_requirement_failure(ctx, call,
                "moved-member declared-read identity changed");
        return true;
    }
    OwnedElementMemberRead *grown = collection_owned_requirement_rows_reserve(
        store->member_reads, &store->member_read_capacity,
        store->member_read_count + 1, sizeof(*store->member_reads));
    if (grown == NULL)
        return collection_owned_requirement_failure(ctx, call,
            "moved-member declared-read allocation failed");
    store->member_reads = grown;
    store->member_reads[store->member_read_count++] =
        (OwnedElementMemberRead){
            .call = call,
            .callee_decl = callee_decl,
            .argument = argument,
            .source_function = source_function,
            .member_source = fact->member_move_source,
            .call_id = ast_node_stable_id(call),
            .callee_id = ast_node_stable_id(callee_decl),
            .argument_id = ast_node_stable_id(argument),
            .argument_binding_id = binding_id,
            .target_formal_id = ast_func_param_stable_id(target_parameter),
            .source_function_id = ast_node_stable_id(source_function),
            .source_formal_id = ast_func_param_stable_id(source_parameter),
            .member_source_id = fact->member_move_source_id,
            .root_binding_id = fact->source_binding_syntax_id,
            .leaf_field_id = fact->origin_syntax_id,
            .source_birth_serial = fact->source_birth_serial,
            .actual_ordinal = argument_index,
            .target_formal_ordinal = target_formal,
            .source_formal_ordinal = source_formal,
            .field_count = field_count,
            .target_mode = parameter_mode,
            .source_mode = source_mode};
    memcpy(store->member_reads[store->member_read_count - 1].field_ids,
        field_ids, field_count * sizeof(*field_ids));
    return true;
}

bool
semantic_collection_owned_element_requirements_begin(
    ASTNode *program, SemanticContext *ctx)
{
    if (ctx == NULL || program == NULL || program->type != AST_PROGRAM
        || ast_node_stable_id(program) == 0)
        return collection_owned_requirement_failure(ctx, program, "missing program identity");
    semantic_collection_owned_element_requirements_destroy(
        ctx->collection_owned_element_requirements);
    ctx->collection_owned_element_requirements = calloc(1,
        sizeof(*ctx->collection_owned_element_requirements));
    if (ctx->collection_owned_element_requirements == NULL)
        return collection_owned_requirement_failure(ctx, program, "store allocation failed");
    ctx->collection_owned_element_requirements->program = program;
    return true;
}

bool
semantic_collection_owned_element_requirement_record_deep_drop(
    ASTNode *call, ASTNode *receiver, const Type *array_type,
    SemanticContext *ctx)
{
    Symbol *binding;
    uint32_t binding_id;
    size_t row;
    CollectionOwnedElementRequirementStore *store;

    /* Only the resolved stdlib deep-drop branch calls this entrypoint. A
     * same-spelling source function never reaches this semantic operation. */
    if (ctx == NULL || receiver == NULL
        || receiver->type != AST_IDENTIFIER || !collection_owned_is_string_array(array_type))
        return collection_owned_requirement_failure(ctx, call, "missing typed deep-drop receiver");
    binding = scope_lookup(ctx->scope, ast_identifier_name(receiver));
    if (binding == NULL)
        return collection_owned_requirement_failure(ctx, call, "missing deep-drop receiver binding");
    if (!binding->is_parameter
        || binding->param_mode != PARAM_MODE_OWN)
        return true;
    binding_id = ast_identifier_binding_syntax_id(receiver);
    store = ctx->collection_owned_element_requirements;
    if (store == NULL || store->program != ctx->program_root
        || call == NULL || call->type != AST_CALL
        || ast_node_stable_id(call) == 0
        || ast_call_semantic_callee_decl_id(call) != 0
        || ast_call_semantic_callee_declared_callable(call)
        || ast_call_semantic_callee_value_binding_id(call) != 0
        || binding_id == 0 || binding_id != binding->decl_syntax_id
        || own_formal_for_binding(ctx->current_function_decl, binding_id)
            == NULL)
        return collection_owned_requirement_failure(ctx, call, "missing deep-drop formal identity");
    if (!collection_owned_requirement_parameter_row(store,
            ast_node_stable_id(ctx->current_function_decl), binding_id, &row))
        return collection_owned_requirement_failure(ctx, call, "seed allocation or identity failed");
    store->parameters[row].requirements |= 3u;
    return true;
}

bool
semantic_collection_owned_element_requirement_record_storage_drop(
    ASTNode *call, ASTNode *receiver, SemanticContext *ctx)
{
    Symbol *binding = lookup_identifier_symbol(receiver, ctx);
    if (binding == NULL)
        return collection_owned_requirement_failure(ctx, call, "missing ArrayDrop binding identity");
    if (!binding->is_parameter)
        return true;
    CollectionOwnedElementRequirementStore *store = ctx->collection_owned_element_requirements;
    size_t row;
    if (store == NULL || binding->param_mode != PARAM_MODE_OWN
        || own_formal_for_binding(ctx->current_function_decl, binding->decl_syntax_id) == NULL
        || !collection_owned_requirement_parameter_row(store, ast_node_stable_id(ctx->current_function_decl),
            binding->decl_syntax_id, &row))
        return collection_owned_requirement_failure(ctx, call, "missing ArrayDrop own-formal identity");
    store->parameters[row].requirements |= 2u;
    return true;
}

bool
semantic_collection_owned_element_requirement_record_parameter_mutation(
    ASTNode *call, ASTNode *receiver, ASTNode *function_decl,
    size_t formal_index, SemanticContext *ctx)
{
    CollectionOwnedElementRequirementStore *store = ctx != NULL
        ? ctx->collection_owned_element_requirements : NULL;
    FuncParam *formal = function_decl != NULL
        && function_decl->type == AST_FUNC_DECL
        && formal_index < ast_func_param_count(function_decl)
        ? ast_func_param(function_decl, formal_index) : NULL;
    uint32_t function_id = function_decl != NULL
        ? ast_node_stable_id(function_decl) : 0;
    uint32_t formal_id = formal != NULL
        ? ast_func_param_stable_id(formal) : 0;
    size_t carrier_formal = SIZE_MAX;
    ParamMode carrier_mode = PARAM_MODE_DEFAULT;
    bool parameter_carrier = false;
    bool carrier_current = false;
    size_t row;

    if (semantic_param_publication_pending(ctx)) {
        carrier_current =
            semantic_collection_owned_element_parameter_carrier_current(
                receiver, function_decl, ctx, &carrier_formal, &carrier_mode,
                &parameter_carrier);
    } else if (formal != NULL && semantic_param_publication_inputs_ready(ctx)) {
        carrier_current =
            semantic_param_publication_array_parameter_value_current(
                ctx, receiver, function_decl, formal_index, formal->mode);
        if (carrier_current) {
            carrier_formal = formal_index;
            carrier_mode = formal->mode;
            parameter_carrier = true;
        }
    }

    if (store == NULL || store->program != ctx->program_root
        || call == NULL || call->type != AST_CALL
        || ast_node_stable_id(call) == 0
        || function_id == 0 || formal == NULL
        || (formal->mode != PARAM_MODE_OWN
            && formal->mode != PARAM_MODE_MUT_REF
            && formal->mode != PARAM_MODE_DEFAULT) || formal_id == 0
        || !carrier_current
        || !parameter_carrier || carrier_formal != formal_index
        || carrier_mode != formal->mode)
        return collection_owned_requirement_failure(ctx, call,
            "missing owned-mutation formal identity");
    if (!collection_owned_requirement_parameter_row(store,
            function_id, formal_id, &row))
        return collection_owned_requirement_failure(ctx, call,
            "owned-mutation requirement allocation failed");
    if (!collection_owned_requirement_bind_parameter_identity(
            store, row, function_decl, formal, formal_index))
        return collection_owned_requirement_failure(ctx, call,
            "owned-mutation formal identity changed");
    store->parameters[row].requirements |= 1u;
    return true;
}

bool
semantic_collection_owned_inout_actuals_issued(
    SemanticContext *ctx, ASTNode *function_decl, size_t formal_index)
{
    CollectionOwnedElementRequirementStore *store = ctx != NULL
        ? ctx->collection_owned_element_requirements : NULL;
    FuncParam *formal = function_decl != NULL
        && function_decl->type == AST_FUNC_DECL
        && formal_index < ast_func_param_count(function_decl)
        ? ast_func_param(function_decl, formal_index) : NULL;
    uint32_t function_id = function_decl != NULL
        ? ast_node_stable_id(function_decl) : 0;
    uint32_t formal_id = formal != NULL
        ? ast_func_param_stable_id(formal) : 0;
    size_t target = SIZE_MAX;
    bool concrete = false;

    if (store == NULL || store->program != ctx->program_root
        || formal == NULL || formal->mode != PARAM_MODE_MUT_REF
        || function_id == 0 || formal_id == 0
        || !collection_owned_is_string_array(
            semantic_type_resolution_lookup_resolved_type(ctx, formal->type)))
        return false;
    for (size_t i = 0; i < store->parameter_count; i++) {
        if (store->parameters[i].function_id != function_id
            || store->parameters[i].parameter_id != formal_id)
            continue;
        if (target != SIZE_MAX)
            return false;
        target = i;
    }
    if (target == SIZE_MAX)
        return false;
    for (size_t i = 0; i < store->actual_count; i++) {
        const OwnedElementActualSnapshot *actual = &store->actuals[i];
        if (actual->target != target
            || actual->parameter_mode != PARAM_MODE_MUT_REF)
            continue;
        if (actual->forwarded_formal)
            continue;
        concrete = true;
        if (actual->argument == NULL || actual->argument_id == 0
            || ast_node_stable_id(actual->argument) != actual->argument_id
            || !actual->element_use.owned
            || actual->element_use.function_id == 0
            || ((actual->element_use.dependency_call == NULL)
                != (actual->element_use.dependency_call_id == 0))
            || (actual->element_use.dependency_call != NULL
                && ast_node_stable_id(actual->element_use.dependency_call)
                    != actual->element_use.dependency_call_id)
            || actual->element_ownership ==
                PGY_STRING_ARRAY_BORROWED_ELEMENTS)
            return false;
    }
    return concrete;
}

/* After the requirement finalizer: the formal (any mode) carries a release
 * requirement, its own or one forwarded from a callee it hands it to. */
bool
semantic_collection_owned_parameter_release_required(
    SemanticContext *ctx, ASTNode *function_decl, size_t formal_index)
{
    CollectionOwnedElementRequirementStore *store = ctx != NULL
        ? ctx->collection_owned_element_requirements : NULL;
    FuncParam *formal = function_decl != NULL
        && function_decl->type == AST_FUNC_DECL
        && formal_index < ast_func_param_count(function_decl)
        ? ast_func_param(function_decl, formal_index) : NULL;
    uint32_t function_id = function_decl != NULL ? ast_node_stable_id(function_decl) : 0;
    uint32_t parameter_id = formal != NULL ? ast_func_param_stable_id(formal) : 0;
    if (store == NULL || function_id == 0 || parameter_id == 0)
        return false;
    for (size_t i = 0; i < store->parameter_count; i++) {
        const OwnedElementParameter *row = &store->parameters[i];
        if (row->function_id == function_id && row->parameter_id == parameter_id)
            return (row->requirements & 2u) != 0;
    }
    return false;
}

bool
semantic_collection_owned_parameter_releases_storage(
    SemanticContext *ctx, ASTNode *function_decl, size_t formal_index)
{
    CollectionOwnedElementRequirementStore *store = ctx != NULL
        ? ctx->collection_owned_element_requirements : NULL;
    FuncParam *formal = function_decl != NULL
        && function_decl->type == AST_FUNC_DECL
        && formal_index < ast_func_param_count(function_decl)
        ? ast_func_param(function_decl, formal_index) : NULL;
    uint32_t function_id = function_decl != NULL
        ? ast_node_stable_id(function_decl) : 0;
    uint32_t parameter_id = formal != NULL
        ? ast_func_param_stable_id(formal) : 0;
    if (store == NULL || store->program != ctx->program_root
        || function_id == 0 || parameter_id == 0
        || formal->mode != PARAM_MODE_OWN)
        return false;
    for (size_t i = 0; i < store->parameter_count; i++) {
        const OwnedElementParameter *row = &store->parameters[i];
        if (row->function_id == function_id
            && row->parameter_id == parameter_id)
            return (row->requirements & 2u) != 0;
    }
    return false;
}
