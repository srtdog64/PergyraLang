#include "collection_owned_element_member_requirement_owner_shared.h"

static bool
collection_owned_local_member_result_path_current(
    const PgyCollectionOwnershipFact *fact, const Symbol *binding,
    SemanticContext *ctx, PgyCollectionMemberPath *path_out)
{
    PgyCollectionMemberPath path;
    ASTNode *function = ctx != NULL ? ctx->current_function_decl : NULL;
    bool traced = fact != NULL && fact->member_move_source != NULL
        && collection_member_move_path_identity(
            fact->member_move_source, ctx, &path);
    const ASTNode *root = traced ? path.root : NULL;
    const char *root_name = root != NULL && root->type == AST_IDENTIFIER
        ? ast_identifier_name(root) : NULL;
    Symbol *root_binding = root_name != NULL && ctx != NULL
        && ctx->scope != NULL
        ? scope_lookup(ctx->scope, root_name) : NULL;
    FunctionParamPublicationStore *publication = ctx != NULL
        ? ctx->function_param_publications : NULL;
    PublishedNode *root_row = root != NULL && publication != NULL
        ? publication_node(publication, root, false) : NULL;
    PublishedNode *definition = traced && publication != NULL
        ? publication_node_by_id(publication, path.root_binding_id) : NULL;
    ASTNode *declaration = definition != NULL
        ? (ASTNode *)definition->node : NULL;

    if (path_out != NULL) memset(path_out, 0, sizeof(*path_out));
    if (ctx == NULL || fact == NULL || binding == NULL
        || path_out == NULL || function == NULL
        || function->type != AST_FUNC_DECL
        || !semantic_param_publication_pending(ctx)
        || fact->function_syntax_id != ast_node_stable_id(function)
        || fact->origin != PGY_COLLECTION_ORIGIN_MEMBER_MOVE
        || fact->disposition != PGY_COLLECTION_DISPOSITION_LIVE
        || fact->binding_syntax_id == 0
        || binding->decl_syntax_id != fact->binding_syntax_id
        || binding->is_parameter || binding->is_host_field
        || binding->is_consumed
        || semantic_array_storage_has_pending(binding)
        || fact->member_move_source == NULL
        || fact->member_move_source_id == 0
        || ast_node_stable_id(fact->member_move_source)
            != fact->member_move_source_id
        || fact->source_birth_serial == 0 || !traced
        || path.root_binding_id != fact->source_binding_syntax_id
        || path.field_count == 0
        || path.field_ids[path.field_count - 1]
            != fact->origin_syntax_id
        || root == NULL || root_binding == NULL
        || root_binding->decl_syntax_id != path.root_binding_id
        || root_binding->is_parameter || root_binding->is_host_field
        || root_binding->is_consumed
        || root_binding->birth_serial != fact->source_birth_serial
        || !semantic_default_aggregate_value(ctx, root_binding->type)
        || type_is_constructed_named(root_binding->type, "Array")
        || root_row == NULL || root_row->node != root
        || root_row->id != ast_node_stable_id(root)
        || !root_row->value_present || root_row->meta
        || root_row->binding_id != path.root_binding_id
        || root_row->caller != function
        || root_row->caller_id != ast_node_stable_id(function)
        || !type_equals(root_row->value_type, root_binding->type)
        || declaration == NULL || declaration->type != AST_LET_DECL
        || ast_node_stable_id(declaration) != path.root_binding_id
        || ast_let_is_alias(declaration)
        || ast_let_initializer(declaration) == NULL)
        return false;
    *path_out = path;
    return true;
}

bool
semantic_collection_owned_element_member_push_provisional(
    ASTNode *receiver, SemanticContext *ctx)
{
    PgyCollectionMemberPath direct_path;
    size_t direct_formal = SIZE_MAX;
    ParamMode direct_mode = PARAM_MODE_DEFAULT;
    if (collection_current_parameter_member_path(
            receiver, ctx, &direct_formal, &direct_mode, &direct_path))
        return true;
    if (collection_current_local_member_path(receiver, ctx, &direct_path))
        return true;
    Symbol *binding = NULL;
    PgyCollectionOwnershipFact *fact = receiver_collection_fact(
        receiver, ctx, &binding);
    uint32_t fields[PGY_COLLECTION_MEMBER_PATH_LIMIT];
    size_t field_count = 0;
    size_t formal = SIZE_MAX;
    ParamMode mode = PARAM_MODE_DEFAULT;
    if (collection_member_move_current_parameter_path(
            fact, binding, ctx, &formal, &mode, fields, &field_count)
        && formal != SIZE_MAX && field_count != 0)
        return true;
    PgyCollectionMemberPath path;
    return collection_owned_local_member_result_path_current(
        fact, binding, ctx, &path);
}

bool
semantic_collection_owned_element_requirement_record_member_push(
    ASTNode *call, ASTNode *receiver, SemanticContext *ctx)
{
    CollectionOwnedElementRequirementStore *store = ctx != NULL
        ? ctx->collection_owned_element_requirements : NULL;
    ASTNode *function = ctx != NULL ? ctx->current_function_decl : NULL;
    Symbol *binding = NULL;
    PgyCollectionOwnershipFact *fact = receiver_collection_fact(
        receiver, ctx, &binding);
    uint32_t field_ids[PGY_COLLECTION_MEMBER_PATH_LIMIT];
    size_t field_count = 0;
    size_t formal = SIZE_MAX;
    ParamMode formal_mode = PARAM_MODE_DEFAULT;
    PgyCollectionMemberPath direct_path;
    PgyCollectionMemberPath local_path;
    bool direct_parameter_member = collection_current_parameter_member_path(
        receiver, ctx, &formal, &formal_mode, &direct_path);
    bool direct_local_member = !direct_parameter_member
        && collection_current_local_member_path(receiver, ctx, &direct_path);
    bool direct_member_receiver =
        direct_parameter_member || direct_local_member;
    bool formal_path = !direct_member_receiver
        && collection_member_move_current_parameter_path(
            fact, binding, ctx, &formal, &formal_mode,
            field_ids, &field_count);
    bool moved_local_result = !direct_member_receiver && !formal_path
        && collection_owned_local_member_result_path_current(
            fact, binding, ctx, &local_path);
    bool local_result_root = direct_local_member || moved_local_result;
    if (direct_local_member)
        local_path = direct_path;
    if (local_result_root) {
        memcpy(field_ids, local_path.field_ids,
            local_path.field_count * sizeof(*field_ids));
        field_count = local_path.field_count;
    } else if (direct_member_receiver) {
        memcpy(field_ids, direct_path.field_ids,
            direct_path.field_count * sizeof(*field_ids));
        field_count = direct_path.field_count;
    }
    uint32_t receiver_binding_id = direct_member_receiver
        ? direct_path.field_ids[direct_path.field_count - 1]
        : (binding != NULL ? binding->decl_syntax_id : 0);
    if (store == NULL || store->program != ctx->program_root
        || call == NULL || call->type != AST_CALL
        || receiver == NULL
        || (direct_member_receiver
            ? receiver->type != AST_MEMBER_ACCESS
            : receiver->type != AST_IDENTIFIER)
        || ast_call_arg_count(call) != 2
        || ast_call_argument(call, 0) != receiver
        || function == NULL || function->type != AST_FUNC_DECL
        || (!direct_member_receiver
            && (binding == NULL || binding->decl_syntax_id == 0
                || ast_identifier_binding_syntax_id(receiver)
                    != binding->decl_syntax_id
                || fact == NULL || fact->member_move_source == NULL))
        || (!direct_member_receiver && !formal_path && !local_result_root)
        || ((direct_parameter_member || formal_path)
            && formal >= ast_func_param_count(function)))
        return collection_owned_requirement_failure(ctx, call,
            "missing aggregate member-push identity");
    FuncParam *parameter = (direct_parameter_member || formal_path)
        ? ast_func_param(function, formal) : NULL;
    if (((direct_parameter_member || formal_path) && (parameter == NULL
            || parameter->mode != formal_mode
            || ast_func_param_stable_id(parameter) == 0))
        || (direct_parameter_member
            && (direct_path.root == NULL
                || ast_node_stable_id(direct_path.root) == 0
                || direct_path.root_binding_id
                    != ast_func_param_stable_id(parameter)
                || direct_path.field_count == 0))
        || (local_result_root
            && (local_path.root == NULL
                || ast_node_stable_id(local_path.root) == 0))
        || ast_node_stable_id(call) == 0
        || ast_node_stable_id(receiver) == 0
        || (!direct_member_receiver
            && (fact->member_move_source_id == 0
                || ast_node_stable_id(fact->member_move_source)
                    != fact->member_move_source_id))
        || !semantic_collection_owned_string_push_effect_current(
            call, receiver, ctx))
        return collection_owned_requirement_failure(ctx, call,
            "unresolved aggregate member-push identity");
    for (size_t i = 0; i < store->member_push_count; i++) {
        OwnedElementMemberPush *row = &store->member_pushes[i];
        if (row->call != call && row->call_id != ast_node_stable_id(call))
            continue;
        return row->call == call && row->receiver == receiver
            && row->receiver_id == ast_node_stable_id(receiver)
            && row->receiver_binding_id == receiver_binding_id
            && row->function == function
            && row->function_id == ast_node_stable_id(function)
            && row->direct_member_receiver == direct_member_receiver
            && row->local_result_root == local_result_root
            && row->root_value
                == (local_result_root ? local_path.root
                    : (direct_member_receiver ? direct_path.root : NULL))
            && row->root_value_id
                == (local_result_root ? ast_node_stable_id(local_path.root)
                    : (direct_member_receiver
                        ? ast_node_stable_id(direct_path.root) : 0))
            && row->formal_ordinal == formal
            && row->formal_id == ((formal_path || direct_parameter_member)
                ? ast_func_param_stable_id(parameter) : 0)
            && row->formal_mode == formal_mode
            && row->member_source == (direct_member_receiver
                ? receiver : fact->member_move_source)
            && row->member_source_id == (direct_member_receiver
                ? ast_node_stable_id(receiver) : fact->member_move_source_id)
            && row->root_binding_id == (direct_member_receiver
                ? direct_path.root_binding_id : fact->source_binding_syntax_id)
            && row->leaf_field_id == (direct_member_receiver
                ? direct_path.field_ids[direct_path.field_count - 1]
                : fact->origin_syntax_id)
            && row->source_birth_serial == (direct_member_receiver
                ? 0 : fact->source_birth_serial)
            && row->field_count == field_count
            && memcmp(row->field_ids, field_ids,
                field_count * sizeof(*row->field_ids)) == 0;
    }
    OwnedElementMemberPush *grown =
        collection_owned_requirement_rows_reserve(
            store->member_pushes, &store->member_push_capacity,
            store->member_push_count + 1, sizeof(*store->member_pushes));
    if (grown == NULL)
        return collection_owned_requirement_failure(ctx, call,
            "aggregate member-push allocation failed");
    store->member_pushes = grown;
    store->member_pushes[store->member_push_count++] =
        (OwnedElementMemberPush){
            .call = call, .receiver = receiver, .function = function,
            .root_value = local_result_root ? local_path.root
                : (direct_member_receiver ? direct_path.root : NULL),
            .member_source = direct_member_receiver
                ? receiver : fact->member_move_source,
            .call_id = ast_node_stable_id(call),
            .receiver_id = ast_node_stable_id(receiver),
            .receiver_binding_id = receiver_binding_id,
            .function_id = ast_node_stable_id(function),
            .root_value_id = local_result_root ? ast_node_stable_id(local_path.root)
                : (direct_member_receiver
                    ? ast_node_stable_id(direct_path.root) : 0),
            .formal_id = (formal_path || direct_parameter_member)
                ? ast_func_param_stable_id(parameter) : 0,
            .member_source_id = direct_member_receiver
                ? ast_node_stable_id(receiver) : fact->member_move_source_id,
            .root_binding_id = direct_member_receiver
                ? direct_path.root_binding_id : fact->source_binding_syntax_id,
            .leaf_field_id = direct_member_receiver
                ? direct_path.field_ids[direct_path.field_count - 1]
                : fact->origin_syntax_id,
            .source_birth_serial = direct_member_receiver
                ? 0 : fact->source_birth_serial,
            .formal_ordinal = formal,
            .formal_mode = formal_mode,
            .local_result_root = local_result_root,
            .direct_member_receiver = direct_member_receiver,
            .field_count = field_count};
    memcpy(store->member_pushes[store->member_push_count - 1].field_ids,
        field_ids, field_count * sizeof(*field_ids));
    if (formal_path
        && !collection_owned_require_prior_member_reads(store,
            ast_node_stable_id(function),
            ast_func_param_stable_id(parameter),
            fact->member_move_source, fact->member_move_source_id,
            fact->source_binding_syntax_id, fact->origin_syntax_id,
            fact->source_birth_serial, field_ids, field_count))
        return collection_owned_requirement_failure(ctx, call,
            "moved-member read prefix identity changed");
    return true;
}

bool
aggregate_actual_current(SemanticContext *ctx,
                         const OwnedElementAggregateActual *actual)
{
    size_t mapped_formal = SIZE_MAX;
    bool current = actual != NULL && actual->call != NULL
        && actual->call->type == AST_CALL && actual->call_id != 0
        && ast_node_stable_id(actual->call) == actual->call_id
        && actual->callee != NULL && actual->callee->type == AST_FUNC_DECL
        && actual->callee_id != 0
        && ast_node_stable_id(actual->callee) == actual->callee_id
        && actual->caller != NULL
        && actual->caller->type
            == (actual->caller_is_intent ? AST_INTENT_DECL : AST_FUNC_DECL)
        && actual->caller_id != 0
        && ast_node_stable_id(actual->caller) == actual->caller_id
        && actual->argument != NULL && actual->argument_id != 0
        && ast_node_stable_id(actual->argument) == actual->argument_id
        && actual->argument_ordinal < ast_call_arg_count(actual->call)
        && ast_call_argument(actual->call, actual->argument_ordinal)
            == actual->argument
        && actual->formal != NULL
        && actual->formal_ordinal < ast_func_param_count(actual->callee)
        && ast_func_param(actual->callee, actual->formal_ordinal)
            == actual->formal
        && actual->formal_id != 0
        && ast_func_param_stable_id(actual->formal) == actual->formal_id
        && actual->formal->mode == actual->formal_mode
        && semantic_param_publication_checked_argument(
            ctx, actual->call, actual->argument_ordinal)
        && semantic_param_publication_formal_for_actual(
            ctx, actual->call, actual->argument_ordinal, &mapped_formal)
        && mapped_formal == actual->formal_ordinal
        && ast_call_semantic_callee_decl_id(actual->call)
            == actual->callee_id
        && semantic_param_publication_value(ctx, actual->argument).ok;
    return current;
}

bool
aggregate_requirement_same(
    const OwnedElementAggregateRequirementVisit *visit,
    uint32_t function_id, uint32_t formal_id,
    const uint32_t *field_ids, size_t field_count)
{
    return visit != NULL && visit->function_id == function_id
        && visit->formal_id == formal_id
        && visit->field_count == field_count
        && (field_count == 0 || memcmp(visit->field_ids, field_ids,
            field_count * sizeof(*field_ids)) == 0);
}

bool
aggregate_requirement_memo_same(
    const OwnedElementAggregateRequirementMemo *memo,
    uint32_t function_id, uint32_t formal_id,
    const uint32_t *field_ids, size_t field_count)
{
    return memo != NULL && memo->function_id == function_id
        && memo->formal_id == formal_id
        && memo->field_count == field_count
        && (field_count == 0 || memcmp(memo->field_ids, field_ids,
            field_count * sizeof(*field_ids)) == 0);
}

bool
aggregate_value_visit_same(const OwnedElementAggregateValueVisit *visit,
                           uint32_t function_id, uint32_t value_id,
                           bool local_binding,
                           const uint32_t *field_ids, size_t field_count)
{
    return visit != NULL && visit->function_id == function_id
        && visit->value_id == value_id
        && visit->local_binding == local_binding
        && visit->field_count == field_count
        && (field_count == 0 || memcmp(visit->field_ids, field_ids,
            field_count * sizeof(*field_ids)) == 0);
}

void
aggregate_value_cycle_mark(
    CollectionOwnedElementRequirementStore *store,
    const OwnedElementAggregateValueVisit *parent,
    const OwnedElementAggregateValueVisit *matched)
{
    size_t root = matched->memo_index;
    size_t root_depth = 0;
    size_t depth = 0;
    for (const OwnedElementAggregateValueVisit *visit = parent;
         visit != NULL; visit = visit->parent, depth++)
        if (visit == matched) {
            root_depth = depth;
            break;
        }
    for (const OwnedElementAggregateValueVisit *visit = parent;
         visit != NULL; visit = visit->parent) {
        size_t existing = store->aggregate_proof_memos[visit->memo_index]
            .cycle_root_plus_one;
        if (existing != 0) {
            size_t candidate = existing - 1u;
            size_t candidate_depth = 0;
            bool active = false;
            size_t at = 0;
            for (const OwnedElementAggregateValueVisit *scan = parent;
                 scan != NULL; scan = scan->parent, at++)
                if (scan->memo_index == candidate) {
                    candidate_depth = at;
                    active = true;
                    break;
                }
            if (active && candidate_depth > root_depth) {
                root = candidate;
                root_depth = candidate_depth;
            }
        }
        if (visit == matched)
            break;
    }
    for (const OwnedElementAggregateValueVisit *visit = parent;
         visit != NULL; visit = visit->parent) {
        size_t existing = store->aggregate_proof_memos[visit->memo_index]
            .cycle_root_plus_one;
        if (existing != 0 && existing - 1u != root) {
            size_t old_root = existing - 1u;
            for (size_t i = 0; i < store->aggregate_proof_memo_count; i++)
                if (store->aggregate_proof_memos[i].cycle_root_plus_one
                        == old_root + 1u)
                    store->aggregate_proof_memos[i].cycle_root_plus_one =
                        root + 1u;
        }
        store->aggregate_proof_memos[visit->memo_index]
            .cycle_root_plus_one = root + 1u;
        if (visit == matched)
            break;
    }
    store->aggregate_proof_memos[root].cycle_root_plus_one = root + 1u;
}
