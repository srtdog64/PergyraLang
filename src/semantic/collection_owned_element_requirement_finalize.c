#include "collection_owned_element_requirement_owner_shared.h"

/* A reused inout place cannot be wrapped in Clone at the call.  When the
 * exact call-entry receipt says this local still comes from its
 * initializer, select that initializer only if the local itself is read later
 * or its source is an inout parameter whose storage must be restored to the
 * caller.  A last-use local keeps the ordinary borrowed-element refusal. */
static bool
collection_owned_select_reused_inout_initializer_copy(
    SemanticContext *ctx, const OwnedElementActualSnapshot *actual,
    const ASTNode **selected_initializer)
{
    FunctionParamPublicationStore *publication;
    FunctionParamFlowSummaryStore *flow;
    FunctionParamFlowProgramPointIndex *index = NULL;
    PublishedNode *argument_row;
    PublishedNode *binding_row;
    PublishedNode *initializer_row;
    const ASTNode *declaration;
    const ASTNode *initializer;
    uint32_t binding_id;
    size_t source_formal = SIZE_MAX;

    if (selected_initializer != NULL)
        *selected_initializer = NULL;
    if (ctx == NULL || actual == NULL || actual->argument == NULL
        || actual->argument->type != AST_IDENTIFIER
        || actual->argument_id == 0
        || actual->argument_id != ast_node_stable_id(actual->argument)
        || actual->element_use.empty_local_initializer != NULL
        || !semantic_param_publication_inputs_ready(ctx))
        return false;
    publication = ctx->function_param_publications;
    argument_row = publication != NULL
        ? publication_node(publication, actual->argument, false) : NULL;
    binding_id = semantic_param_publication_binding(ctx, actual->argument);
    binding_row = publication != NULL && binding_id != 0
        ? publication_node_by_id(publication, binding_id) : NULL;
    declaration = binding_row != NULL ? binding_row->node : NULL;
    initializer = declaration != NULL && declaration->type == AST_LET_DECL
        ? ast_let_initializer(declaration) : NULL;
    initializer_row = publication != NULL && initializer != NULL
        ? publication_node(publication, initializer, false) : NULL;
    if (publication == NULL || argument_row == NULL
        || argument_row->node != actual->argument
        || argument_row->id != actual->argument_id
        || !argument_row->value_present || argument_row->meta
        || argument_row->binding_id != binding_id
        || argument_row->caller == NULL
        || argument_row->caller->type != AST_FUNC_DECL
        || argument_row->caller_id == 0
        || argument_row->caller_id
            != ast_node_stable_id(argument_row->caller)
        || argument_row->caller_id != actual->element_use.function_id
        || binding_id == 0
        || binding_id != ast_identifier_binding_syntax_id(actual->argument)
        || binding_row == NULL || binding_row->id != binding_id
        || declaration == NULL || declaration->type != AST_LET_DECL
        || ast_node_stable_id(declaration) != binding_id
        || ast_let_is_alias(declaration)
        || initializer == NULL || ast_node_stable_id(initializer) == 0
        || initializer_row == NULL || initializer_row->node != initializer
        || initializer_row->id != ast_node_stable_id(initializer)
        || !initializer_row->value_present || initializer_row->meta
        || initializer_row->caller != argument_row->caller
        || initializer_row->caller_id != argument_row->caller_id
        || !type_equals(initializer_row->value_type, actual->argument_type)
        || semantic_loan_copy_landing_satisfied(ctx, initializer)
        || !semantic_loan_copy_landing_carrier_copies(ctx, initializer))
        return false;
    flow = function_param_flow_store_get(
        &(SlotFunctionLookup){ctx, ctx->program_root});
    bool index_ready = flow != NULL && !flow->failed && !flow->solving
        && !flow->validating_current
        && function_param_flow_program_point_index_build(
            flow, (ASTNode *)argument_row->caller, &index)
        && index != NULL && index->claims != NULL;
    bool still_initializer = index_ready
        && function_param_flow_binding_still_initializer_at_call(
            ctx, index->claims, actual->call, binding_id,
            ast_func_body(argument_row->caller));
    bool read_after = index_ready
        && function_param_flow_binding_read_after_call(
            ctx, index->claims, actual->call, binding_id,
            ast_func_body(argument_row->caller));
    for (size_t i = 0;
         i < ast_func_param_count(argument_row->caller); i++) {
        FuncParam *formal = ast_func_param(argument_row->caller, i);
        if (formal != NULL && initializer_row->binding_id != 0
            && ast_func_param_stable_id(formal)
                == initializer_row->binding_id) {
            source_formal = i;
            break;
        }
    }
    bool inout_source_must_restore = source_formal != SIZE_MAX
        && semantic_param_publication_array_parameter_value_current(
            ctx, initializer, argument_row->caller, source_formal,
            PARAM_MODE_MUT_REF);
    if (!still_initializer
        || (!read_after && !inout_source_must_restore)
        || !semantic_loan_copy_landing_select_carrier(ctx, initializer))
        return false;
    if (selected_initializer != NULL)
        *selected_initializer = initializer;
    return true;
}

static bool
collection_owned_inout_aggregate_member_premise_current(
    SemanticContext *ctx, CollectionOwnedElementRequirementStore *store,
    const OwnedElementActualSnapshot *actual)
{
    if (ctx == NULL || store == NULL || actual == NULL
        || !actual->aggregate_member_premise
        || actual->argument == NULL
        || actual->argument->type != AST_IDENTIFIER
        || actual->element_use.binding_id == 0
        || actual->element_use.binding_id
            != ast_identifier_binding_syntax_id(actual->argument)
        || actual->aggregate_member_function == NULL
        || actual->aggregate_member_function->type != AST_FUNC_DECL
        || actual->aggregate_member_function_id == 0
        || ast_node_stable_id(actual->aggregate_member_function)
            != actual->aggregate_member_function_id
        || actual->aggregate_member_formal_ordinal
            >= ast_func_param_count(actual->aggregate_member_function)
        || actual->aggregate_member_field_count == 0
        || actual->aggregate_member_field_count
            > PGY_COLLECTION_MEMBER_PATH_LIMIT
        || actual->aggregate_member_source == NULL
        || actual->aggregate_member_source_id == 0
        || ast_node_stable_id(actual->aggregate_member_source)
            != actual->aggregate_member_source_id
        || actual->aggregate_member_source_binding_id == 0
        || actual->aggregate_member_leaf_field_id == 0
        || actual->aggregate_member_source_birth_serial == 0
        || actual->aggregate_member_pending_sequence == SIZE_MAX) {
        return collection_owned_requirement_failure(ctx,
            actual != NULL ? actual->argument : NULL,
            "aggregate member element-premise identity changed");
    }
    FuncParam *source_parameter = ast_func_param(
        actual->aggregate_member_function,
        actual->aggregate_member_formal_ordinal);
    if (source_parameter == NULL
        || source_parameter->mode != actual->aggregate_member_formal_mode
        || ast_func_param_stable_id(source_parameter)
            != actual->aggregate_member_formal_id)
        return collection_owned_requirement_failure(ctx, actual->argument,
            "aggregate member element-premise formal changed");
    /* The inout call may replace the local collection fact.  The exact
     * pre-call edge and member path above are immutable receipts; replaying
     * the post-call fact as MEMBER_MOVE would reject that legitimate
     * replacement.  Keep storage and element-prefix preservation separate
     * and fail closed if the issued call-entry receipt is no longer current. */
    if (!semantic_array_storage_pending_call_entry_current(ctx,
            actual->element_use.binding_id, actual->call,
            actual->callee_decl, actual->ordinal,
            actual->formal_ordinal,
            actual->aggregate_member_pending_sequence)
        || !semantic_array_storage_pending_preserved(ctx,
            actual->element_use.binding_id,
            actual->aggregate_member_pending_sequence)
        || !semantic_array_storage_pending_owned_elements(ctx,
            actual->element_use.binding_id,
            actual->aggregate_member_pending_sequence))
        return false;
    return collection_owned_validate_aggregate_member_requirement(
        ctx, store, actual->aggregate_member_function_id,
        actual->aggregate_member_formal_id,
        actual->aggregate_member_field_ids,
        actual->aggregate_member_field_count, actual->argument);
}

static bool
collection_owned_required_member_reads_current(
    SemanticContext *ctx, CollectionOwnedElementRequirementStore *store)
{
    for (size_t i = 0; i < store->member_read_count; i++) {
        const OwnedElementMemberRead *read = &store->member_reads[i];
        PgyCollectionMemberPath path;
        ASTNode *source_function = NULL;
        size_t source_formal = SIZE_MAX;
        ParamMode source_mode = PARAM_MODE_DEFAULT;
        size_t target_formal = SIZE_MAX;
        if (!read->required)
            continue;
        bool source_current = collection_published_member_move_parameter_path(
            read->member_source, ctx, &source_function, &source_formal,
            &source_mode, &path);
        FuncParam *target_parameter = read->callee_decl != NULL
            && read->target_formal_ordinal
                < ast_func_param_count(read->callee_decl)
            ? ast_func_param(read->callee_decl,
                read->target_formal_ordinal) : NULL;
        FuncParam *source_parameter = read->source_function != NULL
            && read->source_formal_ordinal
                < ast_func_param_count(read->source_function)
            ? ast_func_param(read->source_function,
                read->source_formal_ordinal) : NULL;
        if (read->call == NULL || read->call->type != AST_CALL
            || read->call_id == 0
            || ast_node_stable_id(read->call) != read->call_id
            || read->callee_decl == NULL
            || read->callee_decl->type != AST_FUNC_DECL
            || read->callee_id == 0
            || ast_node_stable_id(read->callee_decl) != read->callee_id
            || ast_call_semantic_callee_decl_id(read->call)
                != read->callee_id
            || ast_call_semantic_callee_value_binding_id(read->call) != 0
            || !ast_call_semantic_callee_declared_callable(read->call)
            || ast_call_semantic_callee_is_stdlib(read->call)
            || read->actual_ordinal >= ast_call_arg_count(read->call)
            || ast_call_argument(read->call, read->actual_ordinal)
                != read->argument
            || read->argument == NULL
            || read->argument->type != AST_IDENTIFIER
            || read->argument_id == 0
            || ast_node_stable_id(read->argument) != read->argument_id
            || read->argument_binding_id == 0
            || ast_identifier_binding_syntax_id(read->argument)
                != read->argument_binding_id
            || !semantic_param_publication_checked_argument(
                ctx, read->call, read->actual_ordinal)
            || !semantic_param_publication_formal_for_actual(ctx,
                read->call, read->actual_ordinal, &target_formal)
            || target_formal != read->target_formal_ordinal
            || target_parameter == NULL
            || target_parameter->mode != read->target_mode
            || (read->target_mode != PARAM_MODE_DEFAULT
                && read->target_mode != PARAM_MODE_REF)
            || ast_func_param_stable_id(target_parameter)
                != read->target_formal_id
            || read->source_function == NULL
            || read->source_function->type != AST_FUNC_DECL
            || read->source_function_id == 0
            || ast_node_stable_id(read->source_function)
                != read->source_function_id
            || source_parameter == NULL
            || source_parameter->mode != read->source_mode
            || ast_func_param_stable_id(source_parameter)
                != read->source_formal_id
            || !source_current
            || source_function != read->source_function
            || source_formal != read->source_formal_ordinal
            || source_mode != read->source_mode
            || path.root_binding_id != read->root_binding_id
            || read->member_source_id == 0
            || ast_node_stable_id(read->member_source)
                != read->member_source_id
            || read->leaf_field_id == 0
            || read->field_count == 0
            || read->field_count > PGY_COLLECTION_MEMBER_PATH_LIMIT
            || path.field_count != read->field_count
            || path.field_ids[path.field_count - 1]
                != read->leaf_field_id
            || read->source_birth_serial == 0
            || memcmp(path.field_ids, read->field_ids,
                read->field_count * sizeof(*read->field_ids)) != 0)
            return collection_owned_requirement_failure(ctx, read->call,
                "moved-member declared-read identity changed before finalization");
        if (!semantic_param_publication_routine_inputs_current(
                ctx, read->callee_decl, true)
            || function_param_flow_array_preservation_failures(ctx,
                read->callee_decl, read->target_formal_ordinal) != 0
            || (function_param_flow_summary_for_param(ctx,
                    read->callee_decl, read->target_formal_ordinal)
                & ~SLOT_PARAM_SUMMARY_READ) != 0) {
            semantic_error_with_hints(ctx, PGY_CODE_SEM_BORROW_ESCAPE,
                PGY_CAUSE_BORROW_ESCAPE,
                PGY_FIX_USE_MOVE_OR_RETAIN_BINDING,
                read->call,
                "A moved aggregate Array<String> member used by a later owned-element mutation requires this intervening call to be read-only");
            return false;
        }
    }
    return true;
}

bool
semantic_collection_owned_element_requirements_finalize(SemanticContext *ctx)
{
    CollectionOwnedElementRequirementStore *store = ctx != NULL
        ? ctx->collection_owned_element_requirements : NULL;
    size_t remaining;
    bool changed = true;
    if (store == NULL || store->program != ctx->program_root)
        return collection_owned_requirement_failure(ctx, ctx != NULL ? ctx->program_root : NULL,
            "missing analyzed-program store");
    if (store->edge_count == SIZE_MAX)
        return collection_owned_requirement_failure(ctx, store->program, "forwarding bound overflow");
    remaining = store->edge_count + 1;
    while (changed && remaining > 0) {
        changed = false;
        for (size_t i = 0; i < store->edge_count; i++) {
            OwnedElementForwardingEdge edge = store->edges[i];
            unsigned merged = store->parameters[edge.source].requirements
                | store->parameters[edge.target].requirements;
            if (merged != store->parameters[edge.source].requirements) {
                store->parameters[edge.source].requirements = merged;
                changed = true;
            }
        }
        remaining--;
    }
    if (changed)
        return collection_owned_requirement_failure(ctx, store->program, "forwarding did not converge");
    for (size_t i = 0; i < store->parameter_count; i++) {
        OwnedElementParameter *parameter = &store->parameters[i];
        if ((parameter->requirements & 1u) == 0
            || !parameter->identity_present
            || parameter->parameter_mode != PARAM_MODE_DEFAULT)
            continue;
        if (parameter->function == NULL
            || parameter->function->type != AST_FUNC_DECL
            || ast_node_stable_id(parameter->function)
                != parameter->function_id
            || parameter->parameter == NULL
            || parameter->formal_ordinal
                >= ast_func_param_count(parameter->function)
            || ast_func_param(parameter->function,
                    parameter->formal_ordinal)
                != parameter->parameter
            || ast_func_param_stable_id(parameter->parameter)
                != parameter->parameter_id
            || parameter->parameter->mode != PARAM_MODE_DEFAULT)
            return collection_owned_requirement_failure(ctx,
                parameter->function,
                "default Array<String> mutation formal identity changed");
        if (!semantic_default_aggregate_formal_moves(ctx,
                parameter->function, parameter->formal_ordinal)) {
            semantic_error_with_hints(ctx, PGY_CODE_SEM_BORROW_ESCAPE,
                PGY_CAUSE_BORROW_ESCAPE,
                PGY_FIX_USE_MOVE_OR_RETAIN_BINDING,
                parameter->function,
                "Owned String mutation requires default Array<String> parameter syntax %u of callable syntax %u to move at every call",
                parameter->parameter_id, parameter->function_id);
            return false;
        }
    }
    if (!collection_owned_required_member_reads_current(ctx, store))
        return false;
    if (!collection_owned_validate_member_pushes(ctx, store))
        return false;
    for (size_t i = 0; i < store->actual_count; i++) {
        OwnedElementActualSnapshot actual = store->actuals[i];
        SemanticPublishedValue current;
        size_t mapped_formal = 0;
        if (actual.target >= store->parameter_count || actual.call == NULL
            || actual.call->type != AST_CALL || actual.call_id == 0
            || ast_node_stable_id(actual.call) != actual.call_id
            || !semantic_param_publication_checked_argument(ctx, actual.call, actual.ordinal)
            || actual.argument == NULL || actual.argument_id == 0
            || ast_call_argument(actual.call, actual.ordinal) != actual.argument
            || actual.argument_id != ast_node_stable_id(actual.argument)
            || actual.callee_decl == NULL || actual.callee_decl->type != AST_FUNC_DECL
            || actual.callee_id == 0
            || ast_node_stable_id(actual.callee_decl) != actual.callee_id
            || ast_call_semantic_callee_decl_id(actual.call) != actual.callee_id
            || !ast_call_semantic_callee_declared_callable(actual.call)
            || ast_call_semantic_callee_value_binding_id(actual.call) != 0
            || ast_call_semantic_callee_is_stdlib(actual.call)
            || !semantic_param_publication_formal_for_actual(ctx, actual.call,
                actual.ordinal, &mapped_formal) || mapped_formal != actual.formal_ordinal
            || actual.formal_ordinal >= ast_func_param_count(actual.callee_decl)
            || ast_func_param(actual.callee_decl, actual.formal_ordinal) != actual.formal
            || actual.formal == NULL || actual.formal_id == 0
            || ast_func_param_stable_id(actual.formal) != actual.formal_id
            || actual.formal->mode != actual.parameter_mode
            || (actual.parameter_mode != PARAM_MODE_OWN
                && actual.parameter_mode != PARAM_MODE_MUT_REF
                && actual.parameter_mode != PARAM_MODE_DEFAULT)
            || actual.formal->type != actual.formal_type
            || actual.formal_type_id == 0
            || ast_node_stable_id(actual.formal_type) != actual.formal_type_id
            || store->parameters[actual.target].function_id != actual.callee_id
            || store->parameters[actual.target].parameter_id != actual.formal_id)
            return collection_owned_requirement_failure(ctx, actual.call,
                "owned-call identity or formal changed before finalization");
        current = semantic_param_publication_value(ctx, actual.argument);
        if (!current.ok || current.meta || current.type == NULL
            || !type_is_constructed_named(current.type, "Array")
            || !type_equals(current.type, actual.argument_type))
            return collection_owned_requirement_failure(ctx, actual.argument,
                "owned-call actual type changed before finalization");
        OwnedElementParameter target = store->parameters[actual.target];
        if (actual.parameter_mode == PARAM_MODE_DEFAULT) {
            if ((target.requirements & 1u) == 0
                || actual.forwarded_formal)
                continue;
            if (!semantic_default_aggregate_formal_moves(ctx,
                    actual.callee_decl, actual.formal_ordinal)) {
                semantic_error_with_hints(ctx,
                    PGY_CODE_SEM_BORROW_ESCAPE,
                    PGY_CAUSE_BORROW_ESCAPE,
                    PGY_FIX_USE_MOVE_OR_RETAIN_BINDING,
                    actual.call,
                    "Owned String mutation requires default Array<String> parameter syntax %u of callable syntax %u to move at this call",
                    target.parameter_id, target.function_id);
                return false;
            }
            bool elements_current =
                semantic_array_storage_element_use_current(
                    actual.argument, ctx, &actual.element_use);
            if (!elements_current && actual.aggregate_member_premise
                && actual.argument->type == AST_MEMBER_ACCESS)
                elements_current =
                    collection_owned_validate_direct_member_actual_elements(
                        ctx, store, &actual);
            if (!elements_current
                || actual.element_ownership ==
                    PGY_STRING_ARRAY_BORROWED_ELEMENTS) {
                /* The requirement remains authoritative: a current round
                 * with shallow elements is still refused. For one exact
                 * empty local, ask the String-store owner to select all
                 * reached pushes for owned replay; the fixed point will
                 * reissue this immutable argument receipt on the next round. */
                (void)semantic_formal_string_store_landing_select_empty_local_receiver(
                    ctx, actual.argument, &actual.element_use);
                if (ctx->has_error)
                    return false;
                semantic_error_with_hints(ctx,
                    PGY_CODE_SEM_BORROW_ESCAPE,
                    PGY_CAUSE_BORROW_ESCAPE,
                    PGY_FIX_USE_MOVE_OR_RETAIN_BINDING,
                    actual.argument,
                    "A moving default Array<String> actual requires current owned elements at callable syntax %u parameter syntax %u",
                    target.function_id, target.parameter_id);
                return false;
            }
            continue;
        }
        if (actual.parameter_mode == PARAM_MODE_MUT_REF) {
            if ((target.requirements & 1u) == 0 || actual.forwarded_formal)
                continue;
            bool elements_current =
                collection_owned_inout_element_premise_current(ctx, &actual);
            if (!elements_current && actual.aggregate_member_premise)
                elements_current =
                    collection_owned_inout_aggregate_member_premise_current(
                        ctx, store, &actual);
            if (!elements_current
                || actual.element_ownership ==
                    PGY_STRING_ARRAY_BORROWED_ELEMENTS) {
                /* The call-entry receipt is the only authority that can prove
                 * this exact local began as an empty owned array after the
                 * inout result has replaced its current collection fact. Ask
                 * the existing String-store owner to select the reached
                 * shallow pushes; the fixed point rechecks this requirement
                 * against their owned replay in the next round. */
                (void)semantic_formal_string_store_landing_select_empty_local_receiver(
                    ctx, actual.argument, &actual.element_use);
                if (ctx->has_error)
                    return false;
                const ASTNode *selected_initializer = NULL;
                if (collection_owned_select_reused_inout_initializer_copy(
                        ctx, &actual, &selected_initializer)) {
                    semantic_loan_copy_landing_error_with_hints(ctx,
                        PGY_CODE_SEM_BORROW_ESCAPE,
                        PGY_CAUSE_BORROW_ESCAPE,
                        PGY_FIX_USE_MOVE_OR_RETAIN_BINDING,
                        selected_initializer,
                        "An inout Array<String> local used after the call requires an independent owned copy at its current initializer");
                    semantic_loan_copy_landing_refusal_tail_seal(ctx);
                    return false;
                }
                semantic_error_with_hints(ctx, PGY_CODE_SEM_BORROW_ESCAPE,
                    PGY_CAUSE_BORROW_ESCAPE,
                    PGY_FIX_USE_MOVE_OR_RETAIN_BINDING,
                    actual.argument,
                    "An inout Array<String> replacement for '%s' parameter '%s' requires current owned elements at callable syntax %u parameter syntax %u",
                    ast_declaration_name(actual.callee_decl),
                    actual.formal->name != NULL ? actual.formal->name : "<parameter>",
                    target.function_id, target.parameter_id);
                return false;
            }
            continue;
        }
        if (actual.detached_member_requires_release
            && !semantic_collection_owned_parameter_releases_storage(
                ctx, actual.callee_decl, actual.formal_ordinal)) {
            semantic_error_with_hints(ctx, PGY_CODE_SEM_BORROW_ESCAPE,
                PGY_CAUSE_BORROW_ESCAPE, PGY_FIX_USE_MOVE_OR_RETAIN_BINDING,
                actual.argument,
                "A detached aggregate field may cross own parameter syntax %u only when callable syntax %u retires its storage",
                actual.formal_id, actual.callee_id);
            return false;
        }
        const ASTNode *dependency = actual.element_use.dependency_call;
        bool storage_dependency = dependency != NULL && dependency->type == AST_CALL;
        if (storage_dependency && !semantic_array_storage_owned_result_current(ctx, dependency)) {
            semantic_error_with_hints(ctx, PGY_CODE_SEM_BORROW_ESCAPE,
                PGY_CAUSE_BORROW_ESCAPE, PGY_FIX_USE_MOVE_OR_RETAIN_BINDING,
                actual.argument, "An own Array actual requires current returned storage");
            return false;
        }
        if ((target.requirements & 1u) != 0 && !actual.forwarded_formal && collection_owned_is_string_array(actual.argument_type)
            && !semantic_array_storage_element_use_current(actual.argument, ctx, &actual.element_use)) {
            semantic_error_with_hints(ctx, PGY_CODE_SEM_BORROW_ESCAPE,
                PGY_CAUSE_BORROW_ESCAPE, PGY_FIX_USE_MOVE_OR_RETAIN_BINDING,
                actual.argument, "An own Array<String> actual requires current owned elements");
            return false;
        }
        /* UNKNOWN stays bootstrap debt. This ratchet grants no permission:
         * it only falsifies a known borrowed actual at a required boundary. */
        if (actual.pending_binding_id != 0 &&
            (actual.argument == NULL || actual.argument->type != AST_IDENTIFIER
             || actual.argument_id == 0
             || actual.argument_id != ast_node_stable_id(actual.argument)
             || ast_identifier_binding_syntax_id(actual.argument) != actual.pending_binding_id
             || !semantic_array_storage_pending_preserved(ctx,
                 actual.pending_binding_id, actual.pending_sequence))) {
            semantic_error_with_hints(ctx, PGY_CODE_SEM_BORROW_ESCAPE,
                PGY_CAUSE_BORROW_ESCAPE, PGY_FIX_USE_MOVE_OR_RETAIN_BINDING,
                actual.argument, "An own Array handoff requires preserved storage after prior calls");
            return false;
        }
        if (collection_owned_is_string_array(actual.argument_type) && actual.pending_binding_id != 0
            && !semantic_array_storage_pending_owned_elements(ctx,
                actual.pending_binding_id, actual.pending_sequence)) {
            semantic_error_with_hints(ctx, PGY_CODE_SEM_BORROW_ESCAPE,
                PGY_CAUSE_BORROW_ESCAPE, PGY_FIX_USE_MOVE_OR_RETAIN_BINDING,
                actual.argument, "An own Array<String> handoff requires current owned elements after prior result births");
            return false;
        }
        bool exclusive = actual.exclusive_storage || storage_dependency;
        if ((target.requirements & 2u) != 0 && !exclusive) {
            semantic_error_with_hints(ctx, PGY_CODE_SEM_BORROW_ESCAPE,
                PGY_CAUSE_BORROW_ESCAPE, PGY_FIX_USE_MOVE_OR_RETAIN_BINDING,
                actual.argument,
                "ArrayDrop release obligation in '%s' requires exclusive owned storage at callable syntax %u parameter syntax %u",
                ast_declaration_name(actual.callee_decl), target.function_id,
                target.parameter_id);
            return false;
        }
        if ((target.requirements & 1u) == 0 || actual.element_ownership !=
                PGY_STRING_ARRAY_BORROWED_ELEMENTS)
            continue;
        semantic_error_with_hints(ctx, PGY_CODE_SEM_BORROW_ESCAPE,
            PGY_CAUSE_BORROW_ESCAPE, PGY_FIX_USE_MOVE_OR_RETAIN_BINDING,
            actual.argument,
            "Borrowed String elements cannot cross own parameter syntax %u of callable syntax %u.\n"
            "Reason:\n"
            "- the exact callee or its own-formal forwarding path deep-releases String elements\n"
            "- storage transfer does not transfer a borrowed element lifetime\n"
            "Fix:\n"
            "- Clone into a named owned snapshot before this call\n"
            "- or produce uniformly owned elements with ArrayPushOwnedString",
            target.parameter_id, target.function_id);
        return false;
    }
    return true;
}
