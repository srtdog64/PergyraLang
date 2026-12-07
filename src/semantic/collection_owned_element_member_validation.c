#include "collection_owned_element_member_requirement_owner_shared.h"

bool
aggregate_requirement_validate(
    SemanticContext *ctx, CollectionOwnedElementRequirementStore *store,
    uint32_t function_id, uint32_t formal_id,
    const uint32_t *field_ids, size_t field_count,
    const OwnedElementAggregateRequirementVisit *parent,
    ASTNode *site, bool *proof_cycle_seen)
{
    size_t memo_index = SIZE_MAX;
    if (function_id == 0 || formal_id == 0 || field_ids == NULL
        || field_count == 0
        || field_count > PGY_COLLECTION_MEMBER_PATH_LIMIT)
        return collection_owned_requirement_failure(ctx, site,
            "default aggregate member-push requirement identity is incomplete");
    for (const OwnedElementAggregateRequirementVisit *visit = parent;
         visit != NULL; visit = visit->parent)
        if (aggregate_requirement_same(
                visit, function_id, formal_id, field_ids, field_count)) {
            for (const OwnedElementAggregateRequirementVisit *mark = parent;
                 mark != NULL; mark = mark->parent) {
                if (mark->cycle_seen != NULL)
                    *mark->cycle_seen = true;
                if (mark == visit)
                    break;
            }
            if (proof_cycle_seen != NULL)
                *proof_cycle_seen = true;
            return true;
        }
    for (size_t i = 0; i < store->aggregate_requirement_memo_count; i++) {
        OwnedElementAggregateRequirementMemo *memo =
            &store->aggregate_requirement_memos[i];
        if (!aggregate_requirement_memo_same(
                memo, function_id, formal_id, field_ids, field_count))
            continue;
        if (memo->state == OWNED_ELEMENT_AGGREGATE_REQUIREMENT_PROVED)
            return true;
        if (memo->state == OWNED_ELEMENT_AGGREGATE_REQUIREMENT_REFUTED)
            return false;
        if (memo->state == OWNED_ELEMENT_AGGREGATE_REQUIREMENT_UNCACHED) {
            memo->state = OWNED_ELEMENT_AGGREGATE_REQUIREMENT_VISITING;
            memo_index = i;
            break;
        }
        return collection_owned_requirement_failure(ctx, site,
            "aggregate requirement cycle escaped its active visit chain");
    }
    if (memo_index == SIZE_MAX
        && store->aggregate_requirement_memo_count == SIZE_MAX)
        return collection_owned_requirement_failure(ctx, site,
            "default aggregate requirement memo bound overflow");
    if (memo_index == SIZE_MAX) {
        OwnedElementAggregateRequirementMemo *grown =
            collection_owned_requirement_rows_reserve(
                store->aggregate_requirement_memos,
                &store->aggregate_requirement_memo_capacity,
                store->aggregate_requirement_memo_count + 1,
                sizeof(*store->aggregate_requirement_memos));
        if (grown == NULL)
            return collection_owned_requirement_failure(ctx, site,
                "default aggregate requirement memo allocation failed");
        store->aggregate_requirement_memos = grown;
        memo_index = store->aggregate_requirement_memo_count++;
        store->aggregate_requirement_memos[memo_index] =
            (OwnedElementAggregateRequirementMemo){
                .function_id = function_id,
                .formal_id = formal_id,
                .field_count = field_count,
                .state = OWNED_ELEMENT_AGGREGATE_REQUIREMENT_VISITING};
        memcpy(store->aggregate_requirement_memos[memo_index].field_ids,
            field_ids, field_count * sizeof(*field_ids));
    }
    bool cycle_seen = false;
    OwnedElementAggregateRequirementVisit visit = {
        function_id, formal_id, field_ids, field_count,
        &cycle_seen, parent};
    const OwnedElementAggregateActualIndexBucket *bucket =
        collection_owned_actual_index_find(store, function_id, formal_id);
    for (size_t link = bucket != NULL ? bucket->head_plus_one : 0;
         link != 0;) {
        size_t i = link - 1;
        link = store->aggregate_actual_next_plus_one[i];
        const OwnedElementAggregateActual *actual =
            &store->aggregate_actuals[i];
        if (actual->callee_id != function_id
            || actual->formal_id != formal_id
            || !aggregate_actual_current(ctx, actual)) {
            store->aggregate_requirement_memos[memo_index].state =
                OWNED_ELEMENT_AGGREGATE_REQUIREMENT_REFUTED;
            return collection_owned_requirement_failure(ctx, actual->call,
                "default aggregate call changed before owned-field validation");
        }
        if (actual->caller_is_intent) {
            semantic_error_with_hints(ctx, PGY_CODE_SEM_BORROW_ESCAPE,
                PGY_CAUSE_BORROW_ESCAPE, PGY_FIX_USE_MOVE_OR_RETAIN_BINDING,
                actual->argument,
                "Intent aggregate argument %zu cannot satisfy an owned String-array field requirement without a routine-owned source proof",
                actual->argument_ordinal + 1);
            store->aggregate_requirement_memos[memo_index].state =
                OWNED_ELEMENT_AGGREGATE_REQUIREMENT_REFUTED;
            return false;
        }
        if (!aggregate_value_proves(ctx, store, actual->caller,
                actual->argument, 0, field_ids, field_count,
                NULL, &visit, NULL)) {
            semantic_error_with_hints(ctx, PGY_CODE_SEM_BORROW_ESCAPE,
                PGY_CAUSE_BORROW_ESCAPE, PGY_FIX_USE_MOVE_OR_RETAIN_BINDING,
                actual->argument,
                "Moving aggregate parameter %zu requires every definition and return at its String-array field path to preserve owned elements",
                actual->formal_ordinal + 1);
            store->aggregate_requirement_memos[memo_index].state =
                OWNED_ELEMENT_AGGREGATE_REQUIREMENT_REFUTED;
            return false;
        }
    }
    store->aggregate_requirement_memos[memo_index].state =
        cycle_seen
            ? OWNED_ELEMENT_AGGREGATE_REQUIREMENT_UNCACHED
            : OWNED_ELEMENT_AGGREGATE_REQUIREMENT_PROVED;
    return true;
}

bool
semantic_collection_owned_element_member_value_copy_candidate_current(
    ASTNode *call, ASTNode *receiver, SemanticContext *ctx,
    bool planned_replay)
{
    CollectionOwnedElementRequirementStore *store = ctx != NULL
        ? ctx->collection_owned_element_requirements : NULL;
    PublishedNode *call_row = call != NULL
        ? publication_result_current(ctx, call) : NULL;
    ASTNode *function = call_row != NULL
        ? (ASTNode *)call_row->caller : NULL;
    ASTNode *value = call != NULL && ast_call_arg_count(call) == 2
        ? ast_call_argument(call, 1) : NULL;
    SemanticPublishedValue published_value =
        semantic_param_publication_value(ctx, value);
    uint32_t call_builtin = 0;
    bool source_push = collection_call_is_unshadowed_builtin(
        call, "ArrayPush");
    bool lowered_replay = planned_replay
        && collection_call_is_unshadowed_builtin(
            call, "ArrayPushOwnedString")
        && ast_call_semantic_callee_builtin_kind(call, &call_builtin)
        && call_builtin == BUILTIN_ARRAY_PUSH_OWNED_STRING
        && semantic_loan_copy_landing_satisfied(ctx, value);
    const ASTNode *member_source = receiver;
    const PgyCollectionOwnershipFact *fact = NULL;
    uint32_t receiver_binding_id = 0;

    if (ctx == NULL || store == NULL || store->program != ctx->program_root
        || !semantic_param_publication_inputs_ready(ctx)
        || call == NULL || call->type != AST_CALL
        || ast_call_arg_count(call) != 2
        || ast_call_argument(call, 0) != receiver
        || ast_node_stable_id(call) == 0
        || call_row == NULL || call_row->node != call
        || call_row->id != ast_node_stable_id(call)
        || function == NULL || function->type != AST_FUNC_DECL
        || call_row->caller_id != ast_node_stable_id(function)
        || !semantic_param_publication_checked_call(ctx, call)
        || !semantic_param_publication_checked_argument(ctx, call, 0)
        || !semantic_param_publication_checked_argument(ctx, call, 1)
        || (!source_push && !lowered_replay)
        || value == NULL || !published_value.ok || published_value.meta
        || !type_equals(published_value.type, TYPE_STRING))
        return false;

    if (receiver != NULL && receiver->type == AST_IDENTIFIER) {
        receiver_binding_id = ast_identifier_binding_syntax_id(receiver);
        PublishedNode *binding_row = publication_node_by_id(
            ctx->function_param_publications, receiver_binding_id);
        ASTNode *declaration = binding_row != NULL
            ? (ASTNode *)binding_row->node : NULL;
        fact = semantic_collection_ownership_fact_find(ctx,
            ast_node_stable_id(function), receiver_binding_id);
        if (receiver_binding_id == 0 || declaration == NULL
            || declaration->type != AST_LET_DECL
            || ast_node_stable_id(declaration) != receiver_binding_id
            || ast_let_is_alias(declaration)
            || fact == NULL
            || fact->function_syntax_id != ast_node_stable_id(function)
            || fact->binding_syntax_id != receiver_binding_id
            || fact->origin != PGY_COLLECTION_ORIGIN_MEMBER_MOVE
            || (fact->disposition != PGY_COLLECTION_DISPOSITION_LIVE
                && fact->disposition != PGY_COLLECTION_DISPOSITION_RETIRED)
            || fact->member_move_source == NULL
            || fact->member_move_source_id == 0
            || ast_node_stable_id(fact->member_move_source)
                != fact->member_move_source_id
            || ast_let_initializer(declaration) != fact->member_move_source)
            return false;
        member_source = fact->member_move_source;
    } else if (receiver == NULL || receiver->type != AST_MEMBER_ACCESS) {
        return false;
    }

    ASTNode *path_function = NULL;
    PgyCollectionMemberPath path;
    size_t formal = SIZE_MAX;
    ParamMode mode = PARAM_MODE_DEFAULT;
    bool parameter_path = collection_published_parameter_member_path(
        member_source, ctx, &path_function, &formal, &mode, &path);
    bool local_path = !parameter_path
        && collection_published_local_member_path(
            member_source, ctx, &path_function, &path);
    if ((!parameter_path && !local_path) || path_function != function
        || path.root == NULL || path.root->type != AST_IDENTIFIER
        || path.root_binding_id == 0 || path.field_count == 0
        || path.field_count > PGY_COLLECTION_MEMBER_PATH_LIMIT
        || (fact != NULL
            && (fact->source_binding_syntax_id != path.root_binding_id
                || fact->origin_syntax_id
                    != path.field_ids[path.field_count - 1])))
        return false;

    if (!collection_owned_element_graph_index_build(ctx, store))
        return false;
    if (local_path) {
        return aggregate_value_proves(ctx, store, function,
            (ASTNode *)path.root, path.root_binding_id,
            path.field_ids, path.field_count, NULL, NULL, NULL);
    }

    FuncParam *parameter = formal < ast_func_param_count(function)
        ? ast_func_param(function, formal) : NULL;
    if (parameter == NULL || parameter->mode != mode
        || (mode != PARAM_MODE_DEFAULT && mode != PARAM_MODE_MUT_REF)
        || ast_func_param_stable_id(parameter) != path.root_binding_id)
        return false;
    if (mode == PARAM_MODE_DEFAULT
        && !semantic_default_aggregate_formal_moves(ctx, function, formal)) {
        semantic_error_with_hints(ctx, PGY_CODE_SEM_BORROW_ESCAPE,
            PGY_CAUSE_BORROW_ESCAPE, PGY_FIX_USE_MOVE_OR_RETAIN_BINDING,
            call,
            "A copied String store on an aggregate field requires every call to move parameter syntax %u of callable syntax %u",
            ast_func_param_stable_id(parameter), ast_node_stable_id(function));
        return false;
    }
    return aggregate_requirement_validate(ctx, store,
        ast_node_stable_id(function), ast_func_param_stable_id(parameter),
        path.field_ids, path.field_count, NULL, call, NULL);
}

bool
collection_owned_validate_aggregate_member_requirement(
    SemanticContext *ctx, CollectionOwnedElementRequirementStore *store,
    uint32_t function_id, uint32_t formal_id,
    const uint32_t *field_ids, size_t field_count, ASTNode *site)
{
    if (!collection_owned_element_graph_index_build(ctx, store))
        return false;
    return aggregate_requirement_validate(ctx, store,
        function_id, formal_id, field_ids, field_count,
        NULL, site, NULL);
}

bool
collection_owned_validate_direct_member_actual_elements(
    SemanticContext *ctx, CollectionOwnedElementRequirementStore *store,
    const OwnedElementActualSnapshot *actual)
{
    PgyCollectionMemberPath path;
    ASTNode *function = NULL;
    size_t formal = SIZE_MAX;
    ParamMode mode = PARAM_MODE_DEFAULT;
    bool local_current;
    bool parameter_current;

    if (ctx == NULL || store == NULL || actual == NULL
        || !actual->aggregate_member_premise
        || actual->argument == NULL
        || actual->argument->type != AST_MEMBER_ACCESS
        || actual->aggregate_member_source != actual->argument
        || actual->aggregate_member_source_id == 0
        || actual->aggregate_member_source_id != actual->argument_id
        || ast_node_stable_id(actual->aggregate_member_source)
            != actual->aggregate_member_source_id
        || actual->aggregate_member_function == NULL
        || actual->aggregate_member_function->type != AST_FUNC_DECL
        || actual->aggregate_member_function_id == 0
        || ast_node_stable_id(actual->aggregate_member_function)
            != actual->aggregate_member_function_id
        || actual->aggregate_member_source_binding_id == 0
        || actual->aggregate_member_field_count == 0
        || actual->aggregate_member_field_count
            > PGY_COLLECTION_MEMBER_PATH_LIMIT)
        return collection_owned_requirement_failure(ctx,
            actual != NULL ? actual->argument : NULL,
            "direct aggregate member element-premise identity changed");

    local_current = actual->aggregate_member_formal_ordinal == SIZE_MAX
        && collection_published_local_member_path(
            actual->argument, ctx, &function, &path);
    parameter_current = !local_current
        && collection_published_parameter_member_path(
            actual->argument, ctx, &function, &formal, &mode, &path);
    if ((!local_current && !parameter_current)
        || function != actual->aggregate_member_function
        || path.root_binding_id
            != actual->aggregate_member_source_binding_id
        || path.field_count != actual->aggregate_member_field_count
        || path.field_ids[path.field_count - 1]
            != actual->aggregate_member_leaf_field_id
        || memcmp(path.field_ids, actual->aggregate_member_field_ids,
            path.field_count * sizeof(*path.field_ids)) != 0)
        return collection_owned_requirement_failure(ctx, actual->argument,
            "direct aggregate member element-premise path changed");

    if (local_current) {
        if (actual->aggregate_member_formal_id != 0
            || actual->aggregate_member_source_birth_serial != 0
            || path.root == NULL
            || path.root->type != AST_IDENTIFIER
            || ast_identifier_binding_syntax_id(path.root)
                != path.root_binding_id
            || !collection_owned_element_graph_index_build(ctx, store))
            return false;
        return aggregate_value_proves(ctx, store, function,
            (ASTNode *)path.root, path.root_binding_id,
            path.field_ids, path.field_count, NULL, NULL, NULL);
    }

    FuncParam *parameter = formal < ast_func_param_count(function)
        ? ast_func_param(function, formal) : NULL;
    if (formal != actual->aggregate_member_formal_ordinal
        || mode != actual->aggregate_member_formal_mode
        || parameter == NULL || parameter->mode != mode
        || ast_func_param_stable_id(parameter)
            != actual->aggregate_member_formal_id
        || actual->aggregate_member_formal_id
            != path.root_binding_id)
        return collection_owned_requirement_failure(ctx, actual->argument,
            "direct aggregate member element-premise formal changed");
    return collection_owned_validate_aggregate_member_requirement(
        ctx, store, actual->aggregate_member_function_id,
        actual->aggregate_member_formal_id,
        actual->aggregate_member_field_ids,
        actual->aggregate_member_field_count, actual->argument);
}

bool
collection_owned_validate_member_pushes(
    SemanticContext *ctx, CollectionOwnedElementRequirementStore *store)
{
    if (store->member_push_count != 0
        && !collection_owned_element_graph_index_build(ctx, store))
        return false;
    for (size_t i = 0; i < store->member_push_count; i++) {
        OwnedElementMemberPush row = store->member_pushes[i];
        PgyCollectionMemberPath direct_path;
        ASTNode *direct_function = NULL;
        size_t direct_formal = SIZE_MAX;
        ParamMode direct_mode = PARAM_MODE_DEFAULT;
        bool direct_local_current = row.direct_member_receiver
            && row.local_result_root
            && collection_published_local_member_path(
                row.receiver, ctx, &direct_function, &direct_path);
        bool direct_parameter_current = row.direct_member_receiver
            && !row.local_result_root
            && collection_published_parameter_member_path(
                row.receiver, ctx, &direct_function, &direct_formal,
                &direct_mode, &direct_path);
        bool direct_current =
            direct_local_current || direct_parameter_current;
        const PgyCollectionOwnershipFact *fact =
            semantic_collection_ownership_fact_find(
                ctx, row.function_id, row.receiver_binding_id);
        FuncParam *parameter = row.function != NULL
            && row.function->type == AST_FUNC_DECL
            && row.formal_ordinal < ast_func_param_count(row.function)
            ? ast_func_param(row.function, row.formal_ordinal) : NULL;
        if (row.call == NULL || row.call->type != AST_CALL
            || row.call_id == 0
            || ast_node_stable_id(row.call) != row.call_id)
            return collection_owned_requirement_failure(ctx, row.call,
                "aggregate member-push call identity changed before finalization");
        if (row.receiver == NULL
            || (row.direct_member_receiver
                ? row.receiver->type != AST_MEMBER_ACCESS
                : row.receiver->type != AST_IDENTIFIER)
            || row.receiver_id == 0
            || ast_node_stable_id(row.receiver) != row.receiver_id
            || ast_call_arg_count(row.call) != 2
            || ast_call_argument(row.call, 0) != row.receiver
            || (!row.direct_member_receiver
                && ast_identifier_binding_syntax_id(row.receiver)
                    != row.receiver_binding_id)
            || (row.direct_member_receiver
                && (!direct_current
                    || direct_function != row.function
                    || direct_path.field_count != row.field_count
                    || direct_path.root_binding_id != row.root_binding_id
                    || direct_path.field_ids[direct_path.field_count - 1]
                        != row.receiver_binding_id
                    || (!row.local_result_root
                        && (direct_formal != row.formal_ordinal
                            || direct_mode != row.formal_mode))
                    || memcmp(direct_path.field_ids, row.field_ids,
                        row.field_count * sizeof(*row.field_ids)) != 0)))
            return collection_owned_requirement_failure(ctx, row.call,
                "aggregate member-push receiver identity changed before finalization");
        if (row.function == NULL || row.function->type != AST_FUNC_DECL
            || row.function_id == 0
            || ast_node_stable_id(row.function) != row.function_id
            || (row.local_result_root
                && (row.root_value == NULL
                    || row.root_value->type != AST_IDENTIFIER
                    || row.root_value_id == 0
                    || ast_node_stable_id(row.root_value)
                        != row.root_value_id
                    || ast_identifier_binding_syntax_id(row.root_value)
                        != row.root_binding_id
                    || row.formal_id != 0
                    || row.formal_ordinal != SIZE_MAX))
            || (row.direct_member_receiver
                && (row.root_value != direct_path.root
                    || row.root_value_id == 0
                    || ast_node_stable_id(row.root_value)
                        != row.root_value_id
                    || (!row.local_result_root
                        && (parameter == NULL
                            || row.root_binding_id
                                != ast_func_param_stable_id(parameter)))))
            || (!row.local_result_root
                && (parameter == NULL
                    || parameter->mode != row.formal_mode
                    || (row.formal_mode != PARAM_MODE_DEFAULT
                        && row.formal_mode != PARAM_MODE_MUT_REF)
                    || ast_func_param_stable_id(parameter)
                        != row.formal_id)))
            return collection_owned_requirement_failure(ctx, row.call,
                "aggregate member-push formal identity changed before finalization");
        bool constructor_transfer_pending = fact != NULL
            && !row.direct_member_receiver
            && fact->disposition == PGY_COLLECTION_DISPOSITION_LIVE
            && semantic_collection_owned_member_constructor_source(
                row.receiver, ctx);
        if ((!row.direct_member_receiver
                && (fact == NULL
                    || fact->origin != PGY_COLLECTION_ORIGIN_MEMBER_MOVE
                    || (fact->disposition
                            != PGY_COLLECTION_DISPOSITION_RETIRED
                        && !constructor_transfer_pending)
                    || fact->binding_syntax_id != row.receiver_binding_id
                    || fact->source_binding_syntax_id != row.root_binding_id
                    || fact->origin_syntax_id != row.leaf_field_id
                    || fact->source_birth_serial != row.source_birth_serial
                    || fact->member_move_source != row.member_source
                    || fact->member_move_source_id != row.member_source_id))
            || (row.direct_member_receiver
                && (row.member_source != row.receiver
                    || row.member_source_id != row.receiver_id
                    || row.source_birth_serial != 0
                    || row.leaf_field_id != row.receiver_binding_id)))
            return collection_owned_requirement_failure(ctx, row.call,
                "aggregate member-push collection fact changed before finalization");
        if (row.member_source == NULL
            || ast_node_stable_id(row.member_source) != row.member_source_id)
            return collection_owned_requirement_failure(ctx, row.call,
                "aggregate member-push source path changed before finalization");
        if (!semantic_param_publication_checked_call(ctx, row.call))
            return collection_owned_requirement_failure(ctx, row.call,
                "aggregate member-push call publication is not current");
        if (!semantic_collection_owned_string_push_effect_current(
                row.call, row.receiver, ctx))
            return collection_owned_requirement_failure(ctx, row.call,
                "aggregate member-push collection effect is not current");
        if (!row.local_result_root
            && row.formal_mode == PARAM_MODE_DEFAULT
            && !semantic_default_aggregate_formal_moves(
                ctx, row.function, row.formal_ordinal)) {
            semantic_error_with_hints(ctx, PGY_CODE_SEM_BORROW_ESCAPE,
                PGY_CAUSE_BORROW_ESCAPE, PGY_FIX_USE_MOVE_OR_RETAIN_BINDING,
                row.call,
                "ArrayPushOwnedString on a moved aggregate field requires every call to move parameter syntax %u of callable syntax %u",
                row.formal_id, row.function_id);
            return false;
        }
        if (row.field_count == 0
            || row.field_count > PGY_COLLECTION_MEMBER_PATH_LIMIT)
            return false;
        if (row.local_result_root) {
            if (!aggregate_value_proves(ctx, store, row.function,
                    (ASTNode *)row.root_value, row.root_binding_id,
                    row.field_ids, row.field_count,
                    NULL, NULL, NULL)) {
                semantic_error_with_hints(ctx,
                    PGY_CODE_SEM_BORROW_ESCAPE,
                    PGY_CAUSE_BORROW_ESCAPE,
                    PGY_FIX_USE_MOVE_OR_RETAIN_BINDING,
                    row.call,
                    "ArrayPushOwnedString on an aggregate result field requires every return at that field path to preserve owned elements");
                return false;
            }
        } else if (!aggregate_requirement_validate(ctx, store,
                row.function_id, row.formal_id,
                row.field_ids, row.field_count, NULL, row.call, NULL)) {
            return false;
        }
    }
    return true;
}
