#include "collection_owned_element_member_requirement_owner_shared.h"

static FuncParam *
aggregate_formal_for_binding(ASTNode *function, uint32_t binding_id,
                             size_t *ordinal_out)
{
    if (ordinal_out != NULL) *ordinal_out = SIZE_MAX;
    if (function == NULL || function->type != AST_FUNC_DECL
        || binding_id == 0)
        return NULL;
    for (size_t i = 0; i < ast_func_param_count(function); i++) {
        FuncParam *formal = ast_func_param(function, i);
        if (formal == NULL
            || ast_func_param_stable_id(formal) != binding_id)
            continue;
        if (ordinal_out != NULL) *ordinal_out = i;
        return formal;
    }
    return NULL;
}

static ASTNode *
aggregate_frame_actual(SemanticContext *ctx,
                       const OwnedElementAggregateCallFrame *frame,
                       size_t formal_ordinal)
{
    ASTNode *selected = NULL;
    if (frame == NULL || frame->call == NULL
        || frame->call->type != AST_CALL
        || frame->callee == NULL || frame->callee->type != AST_FUNC_DECL
        || !semantic_param_publication_checked_call(ctx, frame->call))
        return NULL;
    for (size_t i = 0; i < ast_call_arg_count(frame->call); i++) {
        size_t mapped = SIZE_MAX;
        if (!semantic_param_publication_formal_for_actual(
                ctx, frame->call, i, &mapped))
            return NULL;
        if (mapped != formal_ordinal)
            continue;
        if (selected != NULL
            || !semantic_param_publication_checked_argument(
                ctx, frame->call, i))
            return NULL;
        selected = ast_call_argument(frame->call, i);
    }
    return selected;
}

static bool
aggregate_constructor_proves(
    SemanticContext *ctx, CollectionOwnedElementRequirementStore *store,
    ASTNode *function, ASTNode *value,
    const uint32_t *field_ids, size_t field_count,
    const OwnedElementAggregateCallFrame *frame,
    const OwnedElementAggregateRequirementVisit *requirements,
    const OwnedElementAggregateValueVisit *parent)
{
    PublishedNode *published = publication_result_current(ctx, value);
    const SemanticNominalResultSnapshot *mapping = published != NULL
        ? published->nominal_result : NULL;
    if (mapping == NULL
        || !semantic_nominal_result_snapshot_current(ctx, value, mapping)) {
        return false;
    }
    const SemanticNominalResultField *selected = NULL;
    ASTNode *actual = NULL;
    for (size_t i = 0; i < mapping->field_count; i++) {
        const SemanticNominalResultField *candidate = &mapping->fields[i];
        if (candidate->field_id != field_ids[0])
            continue;
        if (selected != NULL || i >= ast_call_arg_count(value))
            return false;
        selected = candidate;
        actual = ast_call_argument(value, i);
    }
    if (selected == NULL || actual == NULL)
        return false;
    Type *field_type = semantic_host_resolve_type_ref(
        selected->type_node, ctx);
    if (field_count == 1) {
        bool string_array = collection_owned_is_string_array(field_type);
        bool current = selected->string_array_elements_present
            && selected->string_array_elements.owned
            && semantic_array_storage_transferred_element_use_current(
                actual, ctx, &selected->string_array_elements);
        bool ready = string_array
            && selected->string_array_elements_present
            && selected->string_array_elements.owned
            && current;
        if (!ready && semantic_loan_copy_landing_satisfied(ctx, actual))
            ready = true;
        /* A constructor must not silently turn a shallow Array<String>
         * descriptor into an owned field.  The field must own its elements;
         * an input whose elements are not proved owned takes the call
         * hand-off rule's element-axis action for a field formal (Keep),
         * whatever its origin and later use: an owned-element Clone where
         * Clone can copy the complete actual.  Select that exact occurrence
         * for the driver's next landed analysis.  The deferred diagnostic
         * keeps this analysis unusable; only the reloaded AST with the Clone
         * may establish `ready`. */
        if (!ready
            && pgy_call_handoff_action_any_use(
                    pgy_call_handoff_kind(PGY_CALL_HANDOFF_MEMBER_KEEP),
                    PGY_CALL_HANDOFF_CONTEXT_SYNC,
                    PGY_CALL_HANDOFF_ELEMENTS_OWNED_REQUIRED)
                == PGY_CALL_HANDOFF_ACTION_OWNED_ELEMENT_CLONE
            && semantic_loan_copy_landing_carrier_copies(ctx, actual)
            && semantic_loan_copy_landing_select_carrier(ctx, actual)) {
            semantic_loan_copy_landing_error_with_hints(ctx,
                PGY_CODE_SEM_BORROW_ESCAPE,
                PGY_CAUSE_BORROW_ESCAPE,
                PGY_FIX_USE_MOVE_OR_RETAIN_BINDING,
                actual,
                "An aggregate String-array field requires an independent owned copy of its source storage");
            semantic_loan_copy_landing_refusal_tail_seal(ctx);
            return true;
        }
        return ready;
    }
    bool nested = semantic_default_aggregate_value(ctx, field_type)
        && !type_is_constructed_named(field_type, "Array")
        && aggregate_value_proves(ctx, store, function, actual, 0,
            field_ids + 1, field_count - 1, frame, requirements, parent);
    return nested;
}

static bool
aggregate_return_current(SemanticContext *ctx,
                         const OwnedElementAggregateReturn *row)
{
    if (row == NULL)
        return false;
    bool identity = row->statement != NULL
        && row->statement->type == AST_RETURN
        && row->statement_id != 0
        && ast_node_stable_id(row->statement) == row->statement_id
        && row->value != NULL && row->value_id != 0
        && ast_node_stable_id(row->value) == row->value_id
        && ast_return_value(row->statement) == row->value
        && row->function != NULL && row->function->type == AST_FUNC_DECL
        && row->function_id != 0
        && ast_node_stable_id(row->function) == row->function_id
        && row->value_type != NULL && row->value_type != TYPE_UNKNOWN;
    bool inputs = identity
        && semantic_param_publication_routine_inputs_current(
            ctx, row->function, true);
    bool result = inputs
        && semantic_param_publication_routine_result_current(
            ctx, row->function, row->value_type);
    SemanticPublishedValue value = identity
        ? semantic_param_publication_value(ctx, row->value)
        : (SemanticPublishedValue){0};
    bool binding = identity
        && ((row->value->type == AST_IDENTIFIER
                && (row->value_binding_id != 0 || value.meta))
            || (row->value->type != AST_IDENTIFIER
                && row->value_binding_id == 0));
    bool current = result && binding && value.ok && !value.meta
        && type_equals(value.type, row->value_type);
    return current;
}

static bool
aggregate_local_proves(
    SemanticContext *ctx, CollectionOwnedElementRequirementStore *store,
    ASTNode *function, uint32_t binding_id,
    const uint32_t *field_ids, size_t field_count,
    const OwnedElementAggregateCallFrame *frame,
    const OwnedElementAggregateRequirementVisit *requirements,
    const OwnedElementAggregateValueVisit *parent)
{
    for (const OwnedElementAggregateValueVisit *visit = parent;
         visit != NULL; visit = visit->parent) {
        if (aggregate_value_visit_same(visit,
                ast_node_stable_id(function), binding_id, true,
                field_ids, field_count)) {
            aggregate_value_cycle_mark(store, parent, visit);
            for (const OwnedElementAggregateValueVisit *mark = parent;
                 mark != NULL; mark = mark->parent) {
                if (mark->cycle_seen != NULL)
                    *mark->cycle_seen = true;
                if (mark == visit)
                    break;
            }
            return true;
        }
    }
    size_t memo_index = SIZE_MAX;
    OwnedElementAggregateMemoLookup memo =
        collection_owned_proof_memo_begin(ctx, store, function,
            OWNED_ELEMENT_AGGREGATE_PROOF_LOCAL,
            ast_node_stable_id(function), binding_id,
            frame != NULL ? ast_node_stable_id(frame->call) : 0,
            field_ids, field_count, &memo_index);
    if (memo == OWNED_ELEMENT_AGGREGATE_MEMO_ERROR
        || memo == OWNED_ELEMENT_AGGREGATE_MEMO_REFUTED) {
        return false;
    }
    if (memo == OWNED_ELEMENT_AGGREGATE_MEMO_PROVED)
        return true;
    if (memo == OWNED_ELEMENT_AGGREGATE_MEMO_VISITING
        && parent != NULL && parent->cycle_seen != NULL) {
        *parent->cycle_seen = true;
        return true;
    }
    if (memo == OWNED_ELEMENT_AGGREGATE_MEMO_VISITING)
        return true;
    bool cycle_seen = false;
    OwnedElementAggregateValueVisit visit = {
        ast_node_stable_id(function), binding_id, true,
        field_ids, field_count, &cycle_seen, memo_index, parent};
    FunctionParamPublicationStore *publication =
        ctx->function_param_publications;
    PublishedNode *definition = publication_node_by_id(
        publication, binding_id);
    ASTNode *declaration = definition != NULL
        ? (ASTNode *)definition->node : NULL;
    if (declaration == NULL || declaration->type != AST_LET_DECL
        || ast_node_stable_id(declaration) != binding_id
        || ast_let_initializer(declaration) == NULL) {
        return collection_owned_proof_memo_resolve(
            store, memo_index, false, false);
    }
    if (!aggregate_value_proves(ctx, store, function,
            ast_let_initializer(declaration), 0, field_ids, field_count,
            frame, requirements, &visit)) {
        return collection_owned_proof_memo_resolve(
            store, memo_index, false, false);
    }
    const OwnedElementAggregateAssignmentIndexBucket *bucket =
        collection_owned_assignment_index_find(store,
            ast_node_stable_id(function), binding_id);
    for (size_t link = bucket != NULL ? bucket->head_plus_one : 0;
         link != 0;) {
        const OwnedElementAggregateAssignmentIndexRow *indexed =
            &store->aggregate_assignment_rows[link - 1];
        PublishedNode *row = (PublishedNode *)indexed->publication;
        link = indexed->next_plus_one;
        if (row->node == NULL
            || !semantic_param_publication_assignment_replacement(
                ctx, row->node)
            || row->caller != function
            || row->caller_id != ast_node_stable_id(function)) {
            return collection_owned_proof_memo_resolve(
                store, memo_index, false, false);
        }
        if (!aggregate_value_proves(ctx, store, function,
                (ASTNode *)row->assignment_rhs, 0, field_ids, field_count,
                 frame, requirements, &visit)) {
            return collection_owned_proof_memo_resolve(
                store, memo_index, false, false);
        }
    }
    return collection_owned_proof_memo_resolve(
        store, memo_index, true, !cycle_seen);
}

static bool
aggregate_call_result_proves(
    SemanticContext *ctx, CollectionOwnedElementRequirementStore *store,
    ASTNode *caller, ASTNode *call,
    const uint32_t *field_ids, size_t field_count,
    const OwnedElementAggregateRequirementVisit *requirements,
    const OwnedElementAggregateValueVisit *parent)
{
    const Type *result_type = NULL;
    ASTNode *callee = semantic_param_publication_declared_result(
        ctx, call, &result_type);
    if (callee == NULL || result_type == NULL
        || !semantic_default_aggregate_value(ctx, result_type)
        || type_is_constructed_named(result_type, "Array"))
        return false;
    for (const OwnedElementAggregateValueVisit *visit = parent;
         visit != NULL; visit = visit->parent) {
        if (aggregate_value_visit_same(visit,
                ast_node_stable_id(caller), ast_node_stable_id(call), false,
                field_ids, field_count)) {
            aggregate_value_cycle_mark(store, parent, visit);
            for (const OwnedElementAggregateValueVisit *mark = parent;
                 mark != NULL; mark = mark->parent) {
                if (mark->cycle_seen != NULL)
                    *mark->cycle_seen = true;
                if (mark == visit)
                    break;
            }
            return true;
        }
    }
    size_t memo_index = SIZE_MAX;
    OwnedElementAggregateMemoLookup memo =
        collection_owned_proof_memo_begin(ctx, store, call,
            OWNED_ELEMENT_AGGREGATE_PROOF_CALL_RESULT,
            ast_node_stable_id(caller), ast_node_stable_id(call),
            0,
            field_ids, field_count, &memo_index);
    if (memo == OWNED_ELEMENT_AGGREGATE_MEMO_ERROR
        || memo == OWNED_ELEMENT_AGGREGATE_MEMO_REFUTED) {
        return false;
    }
    if (memo == OWNED_ELEMENT_AGGREGATE_MEMO_PROVED)
        return true;
    if (memo == OWNED_ELEMENT_AGGREGATE_MEMO_VISITING
        && parent != NULL && parent->cycle_seen != NULL) {
        *parent->cycle_seen = true;
        return true;
    }
    if (memo == OWNED_ELEMENT_AGGREGATE_MEMO_VISITING)
        return true;
    bool cycle_seen = false;
    OwnedElementAggregateValueVisit visit = {
        ast_node_stable_id(caller), ast_node_stable_id(call), false,
        field_ids, field_count, &cycle_seen, memo_index, parent};
    OwnedElementAggregateCallFrame next = {
        call, callee, caller};
    bool saw_return = false;
    const OwnedElementAggregateReturnIndexBucket *bucket =
        collection_owned_return_index_find(
            store, ast_node_stable_id(callee));
    for (size_t link = bucket != NULL ? bucket->head_plus_one : 0;
         link != 0;) {
        size_t i = link - 1;
        link = store->aggregate_return_next_plus_one[i];
        const OwnedElementAggregateReturn *row =
            &store->aggregate_returns[i];
        saw_return = true;
        bool current = row->function == callee
            && aggregate_return_current(ctx, row)
            && type_equals(row->value_type, result_type);
        bool proves = current
            && aggregate_value_proves(ctx, store, callee, row->value,
                row->value_binding_id, field_ids, field_count,
                &next, requirements, &visit);
        if (!proves) {
            return collection_owned_proof_memo_resolve(
                store, memo_index, false, false);
        }
    }
    return collection_owned_proof_memo_resolve(
        store, memo_index, saw_return, saw_return && !cycle_seen);
}

bool
aggregate_value_proves(
    SemanticContext *ctx, CollectionOwnedElementRequirementStore *store,
    ASTNode *function, ASTNode *value, uint32_t value_binding_id,
    const uint32_t *field_ids, size_t field_count,
    const OwnedElementAggregateCallFrame *frame,
    const OwnedElementAggregateRequirementVisit *requirements,
    const OwnedElementAggregateValueVisit *parent)
{
    SemanticPublishedValue published;
    if (function == NULL || function->type != AST_FUNC_DECL
        || ast_node_stable_id(function) == 0 || value == NULL
        || field_ids == NULL || field_count == 0
        || field_count > PGY_COLLECTION_MEMBER_PATH_LIMIT
        || !semantic_param_publication_routine_inputs_current(
            ctx, function, true))
    {
        return false;
    }
    published = semantic_param_publication_value(ctx, value);
    if (!published.ok || published.meta || published.type == NULL
        || !semantic_default_aggregate_value(ctx, published.type)
        || type_is_constructed_named(published.type, "Array")) {
        return false;
    }
    if (value->type == AST_CALL) {
        PublishedNode *call = publication_result_current(ctx, value);
        if (call != NULL && call->nominal_result != NULL)
            return aggregate_constructor_proves(ctx, store, function,
                value, field_ids, field_count, frame, requirements, parent);
        uint32_t builtin = 0;
        bool depends = true;
        bool retains = true;
        if (ast_call_arg_count(value) == 1
            && ast_call_semantic_callee_builtin_kind(value, &builtin)
            && builtin == BUILTIN_CLONE
            && semantic_param_publication_checked_result_relation(
                ctx, value, 0, &depends, &retains)
            && !depends && !retains
            && semantic_param_publication_clone_independent(
                ctx, published.type))
            return true;
        return aggregate_call_result_proves(ctx, store, function,
            value, field_ids, field_count, requirements, parent);
    }
    if (value->type == AST_MEMBER_ACCESS) {
        ASTNode *caller = NULL;
        ASTNode *receiver = NULL;
        SemanticPublishedSelectedField selected = {0};
        uint32_t expanded[PGY_COLLECTION_MEMBER_PATH_LIMIT];
        if (field_count == PGY_COLLECTION_MEMBER_PATH_LIMIT
            || !semantic_param_publication_member_projection_field_current(
                ctx, value, &caller, &receiver, NULL, &selected)
            || caller != function || receiver == NULL
            || selected.field_id == 0
            || selected.field_type == NULL
            || !type_equals(selected.field_type, published.type)
            || !semantic_default_aggregate_value(ctx, selected.nominal_type)
            || type_is_constructed_named(selected.nominal_type, "Array")) {
            return false;
        }
        expanded[0] = selected.field_id;
        memcpy(expanded + 1, field_ids,
            field_count * sizeof(*field_ids));
        return aggregate_value_proves(ctx, store, function, receiver, 0,
            expanded, field_count + 1, frame, requirements, parent);
    }
    if (value->type != AST_IDENTIFIER)
        return false;
    uint32_t published_binding_id = ast_identifier_binding_syntax_id(value);
    uint32_t binding_id = value_binding_id != 0
        ? value_binding_id : published_binding_id;
    if (binding_id == 0
        || (published_binding_id != 0
            && published_binding_id != binding_id))
        return false;
    size_t formal_ordinal = SIZE_MAX;
    FuncParam *formal = aggregate_formal_for_binding(
        function, binding_id, &formal_ordinal);
    if (formal != NULL) {
        if (formal->mode == PARAM_MODE_REF)
            return false;
        if (frame != NULL && frame->callee == function) {
            ASTNode *actual = aggregate_frame_actual(
                ctx, frame, formal_ordinal);
            return actual != NULL
                && aggregate_value_proves(ctx, store, frame->caller, actual,
                    0, field_ids, field_count, NULL,
                    requirements, parent);
        }
        return aggregate_requirement_validate(ctx, store,
            ast_node_stable_id(function), binding_id,
            field_ids, field_count, requirements, value,
            parent != NULL ? parent->cycle_seen : NULL);
    }
    return aggregate_local_proves(ctx, store, function, binding_id,
        field_ids, field_count, frame, requirements, parent);
}
