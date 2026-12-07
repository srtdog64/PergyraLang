#include "function_param_publication_routines_shared.h"
bool semantic_param_publication_ref_call_current(const SemanticContext *ctx, const PendingRefCall *row)
{
    size_t formal = 0;
    if (row == NULL || !semantic_param_publication_inputs_ready(ctx) ||
        !semantic_param_publication_ref_call_diagnostic_current(ctx, row, &formal) ||
        !publication_ref_call_tuple(ctx, row->call, row->site, row->callee, row->ordinal, &formal) ||
        formal != row->formal_ordinal || row->formal_id != ast_func_param_stable_id(ast_func_param(row->callee, formal)) ||
        row->call_id != ast_node_stable_id(row->call) || row->site_id != ast_node_stable_id(row->site) ||
        row->callee_id != ast_node_stable_id(row->callee) || row->caller == NULL ||
        row->caller_id != ast_node_stable_id(row->caller) || row->call_target != ast_call_callee(row->call) ||
        row->call_target_id != ast_node_stable_id(row->call_target) || row->argument_count != ast_call_arg_count(row->call) ||
        !semantic_param_publication_routine_inputs_current(ctx, row->caller, true) ||
        semantic_param_publication_callee(ctx, row->call, row->ordinal) != row->callee) return false;
    PublishedNode *actual = publication_current_value(ctx, row->site);
    PublishedNode *result = publication_current_value(ctx, row->call);
    const PendingRoutine *callee = publication_routine(ctx->function_param_publications, row->callee_id);
    if (actual == NULL || result == NULL || callee == NULL || formal >= callee->count ||
        !type_equals(result->value_type, callee->return_type)) return false;
    if (type_equals(row->type, TYPE_STRING))
        return actual->string_value && type_equals(callee->types[formal], TYPE_STRING);
    /* A borrowed aggregate is lent by its formal's type; the loan walk then
     * proves the result as a `ref String`'s. */
    return actual->category == (uint32_t)OWNERSHIP_TYPE_BORROW_TRACKED &&
        type_equals(actual->value_type, row->type) && type_equals(callee->types[formal], row->type);
}

bool semantic_param_publication_default_borrow_call_current(
    const SemanticContext *ctx, const PendingBorrowedDefaultCall *row,
    size_t *formal_out)
{
    size_t formal = 0;
    if (formal_out == NULL || row == NULL ||
        !semantic_param_publication_default_borrow_call_diagnostic_current(
            ctx, row, &formal)) {
        return false;
    }
    PublishedNode *actual = publication_current_value(ctx, row->site);
    const PendingRoutine *callee = publication_routine(
        ctx->function_param_publications, row->callee_id);
    if (actual == NULL || callee == NULL || formal >= callee->count ||
        actual->category != (uint32_t)OWNERSHIP_TYPE_BORROW_TRACKED ||
        !type_equals(actual->value_type, row->type) ||
        !type_equals(callee->types[formal], row->type)) {
        return false;
    }
    *formal_out = formal;
    return true;
}
bool semantic_param_publication_record_body_call(SemanticContext *ctx, ASTNode *call)
{
    if (ctx == NULL || !ctx->tracking_function_effects)
        return true; /* Top-level calls have no routine body dependency. */
    const ASTNode *current = callable_capability_current_declaration(ctx);
    if (call == NULL || call->type != AST_CALL) return false;
    const ASTNode *callee = ast_call_callee(call);
    ASTNode *decl = callee != NULL && callee->type == AST_IDENTIFIER
        ? semantic_find_callable_decl_by_name(ctx, ast_identifier_name(callee)) : NULL;
    if ((current != NULL && current->type != AST_FUNC_DECL) ||
        ast_call_semantic_callee_value_binding_id(call) != 0 ||
        (decl != NULL && decl->type != AST_FUNC_DECL)) {
        semantic_record_body_summary(ctx, BODY_SUMMARY_MAY_ESCAPE_REF);
        return true;
    }
    if (ctx->current_function_decl == NULL) return true;
    if (current != ctx->current_function_decl || ast_node_stable_id(current) == 0) return false;
    if (!semantic_param_publication_pending(ctx) || ast_node_stable_id(call) == 0 ||
        ast_call_semantic_callee_decl_id(call) == 0) return false;
    FunctionParamPublicationStore *store = ctx->function_param_publications;
    for (size_t i = 0; i < store->body_call_count; i++) {
        const PendingBodyCall *prior = &store->body_calls[i];
        if (prior->call != call || prior->caller != ctx->current_function_decl)
            continue;
        /* A repeated semantic visit does not mint a second edge.  The exact
         * syntax identity may be published only once per caller generation. */
        return prior->call_id == ast_node_stable_id(call) &&
            prior->caller_id == ast_node_stable_id(ctx->current_function_decl) &&
            prior->callee_id == ast_call_semantic_callee_decl_id(call) &&
            prior->caller_index == 0 && prior->callee_index == 0;
    }
    if (!semantic_param_publication_reserve_storage((void **)&store->body_calls, &store->body_call_capacity,
            store->body_call_count, sizeof(*store->body_calls))) return false;
    store->body_calls[store->body_call_count++] = (PendingBodyCall){call, ctx->current_function_decl,
        ast_node_stable_id(call), ast_node_stable_id(ctx->current_function_decl),
        ast_call_semantic_callee_decl_id(call), 0, 0};
    return true;
}

static bool publication_body_call_row_current(
    const SemanticContext *ctx, const PendingBodyCall *row)
{
    if (row == NULL || !semantic_param_publication_inputs_ready(ctx))
        return false;
    const FunctionParamPublicationStore *store =
        ctx->function_param_publications;
    if (row->call == NULL || row->call->type != AST_CALL ||
        row->caller == NULL || row->caller->type != AST_FUNC_DECL ||
        row->call_id == 0 || row->call_id != ast_node_stable_id(row->call) ||
        row->caller_id == 0 ||
        row->caller_id != ast_node_stable_id(row->caller) ||
        row->callee_id == 0 ||
        ast_call_semantic_callee_decl_id(row->call) != row->callee_id ||
        ast_call_semantic_callee_value_binding_id(row->call) != 0 ||
        row->caller_index >= store->routine_count ||
        row->callee_index >= store->routine_count)
        return false;
    const PendingRoutine *caller = &store->routines[row->caller_index];
    const PendingRoutine *callee = &store->routines[row->callee_index];
    return caller->decl == row->caller && caller->id == row->caller_id &&
        callee->decl != NULL && callee->id == row->callee_id &&
        ast_node_stable_id(callee->decl) == row->callee_id &&
        semantic_param_publication_routine_inputs_current(
            ctx, caller->decl, true) &&
        semantic_param_publication_routine_inputs_current(
            ctx, callee->decl, false);
}

bool semantic_param_publication_body_call_at_current(
    const SemanticContext *ctx, size_t index, const PendingBodyCall **row)
{
    if (row == NULL || !semantic_param_publication_inputs_ready(ctx))
        return false;
    const FunctionParamPublicationStore *store =
        ctx->function_param_publications;
    if (index >= store->body_call_count ||
        !publication_body_call_row_current(ctx, &store->body_calls[index]))
        return false;
    *row = &store->body_calls[index];
    return true;
}

bool semantic_param_publication_body_call_current(
    const SemanticContext *ctx, const PendingBodyCall *row)
{
    if (row == NULL || !semantic_param_publication_inputs_ready(ctx))
        return false;
    const FunctionParamPublicationStore *store =
        ctx->function_param_publications;
    for (size_t i = 0; i < store->body_call_count; i++) {
        const PendingBodyCall *owned = NULL;
        if (&store->body_calls[i] == row)
            return semantic_param_publication_body_call_at_current(
                ctx, i, &owned) && owned == row;
    }
    return false;
}

PendingRoutine *publication_routine(FunctionParamPublicationStore *store, uint32_t id)
{
    PublishedNode *node = publication_node_by_id(store, id);
    if (node == NULL || node->routine_index == 0 ||
        node->routine_index > store->routine_count) return NULL;
    PendingRoutine *row = &store->routines[node->routine_index - 1];
    return row->id == id && row->decl == node->node && ast_node_stable_id(row->decl) == id ? row : NULL;
}

bool semantic_param_publication_body_actual_current(const SemanticContext *ctx,
    const ASTNode *caller, const ASTNode *call, size_t actual,
    bool *body_call, ASTNode **callee, size_t *formal)
{
    if (body_call == NULL || callee == NULL || formal == NULL) return false;
    *body_call = false;
    *callee = NULL;
    *formal = 0;
    if (!semantic_param_publication_inputs_ready(ctx) || caller == NULL ||
        caller->type != AST_FUNC_DECL || call == NULL || call->type != AST_CALL ||
        actual >= ast_call_arg_count(call)) return false;

    FunctionParamPublicationStore *store = ctx->function_param_publications;
    PublishedNode *published = publication_node(store, call, false);
    if (published == NULL || !publication_call_ready(ctx, published))
        return false;
    if (published->caller != caller
        || published->caller_id != ast_node_stable_id(caller)) {
        bool caller_contains_lambda = false;
        bool lambda_contains_call = false;
        uint32_t nested_id = ast_node_stable_id(published->caller);
        uint32_t call_id = ast_node_stable_id(call);

        /* Lambdas are detached execution scopes inside the named routine,
         * but they are not PendingRoutine rows.  Calls without a selected
         * program body (builtins and other dedicated boundaries) therefore
         * remain outside this body-edge owner.  Prove both containment
         * relations by stable identity; a user routine with a body still
         * fails closed below because no lambda body edge was published. */
        if (published->caller == NULL
            || published->caller->type != AST_LAMBDA_EXPR
            || nested_id == 0 || call_id == 0
            || !ast_subtree_intersects_stable_ids(
                ast_func_body(caller), &nested_id, 1,
                &caller_contains_lambda)
            || !caller_contains_lambda
            || !ast_subtree_intersects_stable_ids(
                published->caller, &call_id, 1,
                &lambda_contains_call)
            || !lambda_contains_call)
            return false;
    }

    const PendingBodyCall *edge = NULL;
    size_t body_call_index = published->body_call_index_plus_one == 0
        ? SIZE_MAX : published->body_call_index_plus_one - 1;
    if (body_call_index != SIZE_MAX &&
        (!semantic_param_publication_body_call_at_current(
             ctx, body_call_index, &edge) ||
         edge->call != call || edge->caller != caller))
        return false;
    if (store->verify_currency_memo) {
        const PendingBodyCall *replayed = NULL;
        size_t replayed_index = SIZE_MAX;
        for (size_t i = 0; i < store->body_call_count; i++) {
            const PendingBodyCall *candidate = &store->body_calls[i];
            if (candidate->call != call || candidate->caller != caller)
                continue;
            if (replayed != NULL)
                return false;
            replayed = candidate;
            replayed_index = i;
        }
        if (replayed != edge || replayed_index != body_call_index)
            return false;
    }
    if (edge == NULL) {
        /* A body-bearing selected routine must have been published as one
         * exact body edge. Builtins, value calls and bodyless declarations
         * stay outside this owner and keep their dedicated consumers. */
        if (published->declared_callable && published->declaration != 0 &&
            published->value_binding == 0 && published->selected_callable != NULL &&
            ast_func_body(published->selected_callable) != NULL)
            return false;
        return true;
    }

    PendingRoutine *callee_row = &store->routines[edge->callee_index];
    if (callee_row->body == NULL) return true;

    if (!published->declared_callable ||
        published->declaration != edge->callee_id ||
        published->selected_callable != callee_row->decl ||
        published->selected_callable_id != edge->callee_id ||
        published->argument_count != ast_call_arg_count(call)) return false;
    const PublishedCallArgument *argument = &published->arguments[actual];
    if (argument->node != ast_call_argument(call, actual) ||
        argument->id == 0 || argument->id != ast_node_stable_id(argument->node) ||
        argument->formal_ordinal >= callee_row->count ||
        argument->formal_id == 0 ||
        argument->formal_id != callee_row->formals[argument->formal_ordinal].id ||
        argument->formal_id != ast_func_param_stable_id(
            ast_func_param(callee_row->decl, argument->formal_ordinal)))
        return false;

    *body_call = true;
    *callee = callee_row->decl;
    *formal = argument->formal_ordinal;
    return true;
}

bool semantic_param_publication_routine_result_current(const SemanticContext *ctx,
    const ASTNode *decl, const Type *result_type)
{
    if (result_type == NULL || result_type == TYPE_UNKNOWN ||
        !semantic_param_publication_routine_relation_header_ready(ctx, decl)) return false;
    const PendingRoutine *row = publication_routine(ctx->function_param_publications, ast_node_stable_id(decl));
    return row != NULL && row->normal_exit_closed && row->return_type == result_type && !row->async &&
        (row->return_node == NULL || row->return_node_id != 0);
}
ASTNode *semantic_param_publication_declared_result(const SemanticContext *ctx,
    const ASTNode *call, const Type **result_type)
{
    if (result_type == NULL) return NULL;
    *result_type = NULL;
    ASTNode *decl = semantic_param_publication_direct_callee(ctx, call);
    PublishedNode *value = publication_result_current(ctx, call);
    if (decl == NULL || value == NULL || value->nominal_result != NULL ||
        value->stdlib || !value->kind_present || value->builtin != BUILTIN_NOT_BUILTIN ||
        !semantic_param_publication_routine_result_current(ctx, decl, value->value_type)) return NULL;
    const char *name = ast_call_semantic_value_type_name(call);
    if (name != NULL && (value->value_type->name == NULL || strcmp(name, value->value_type->name) != 0))
        return NULL;
    for (size_t p = 0; p < value->argument_count; p++)
        if (!semantic_param_publication_checked_argument(ctx, call, p)) return NULL;
    *result_type = value->value_type;
    return decl;
}

/* Whether `instance` is `declared` with each type parameter standing for one
 * type throughout. A parameter inside any other type shape fails closed. */
static bool publication_generic_instance(const Type *declared,
    const Type *instance, PublicationGenericBinding *bound, size_t *count,
    size_t depth)
{
    if (declared == NULL || instance == NULL || instance == TYPE_UNKNOWN ||
        depth > 16) return false;
    if (declared->kind == TYPE_KIND_GENERIC) {
        const char *name = type_generic_param_name(declared);
        if (name == NULL) return false;
        for (size_t i = 0; i < *count; i++)
            if (strcmp(bound[i].name, name) == 0)
                return type_equals(bound[i].type, instance);
        if (*count >= PUBLICATION_GENERIC_BINDING_LIMIT) return false;
        bound[(*count)++] = (PublicationGenericBinding){name, instance};
        return true;
    }
    if (declared->kind != TYPE_KIND_CONSTRUCTED)
        return type_equals(declared, instance);
    size_t args = type_constructed_arg_count(declared);
    if (instance->kind != TYPE_KIND_CONSTRUCTED ||
        args != type_constructed_arg_count(instance) ||
        !type_equals(declared->data.constructed.constructor,
            instance->data.constructed.constructor)) return false;
    for (size_t i = 0; i < args; i++)
        if (!publication_generic_instance(type_get_constructed_arg(declared, i),
                type_get_constructed_arg(instance, i), bound, count, depth + 1))
            return false;
    return true;
}

/* A call of a generic routine publishes its instantiated result type, which
 * the routine's own result row never equals. The declared result is current
 * for this call when the checked call type instantiates it. A non-generic
 * call is semantic_param_publication_declared_result's alone. */
ASTNode *semantic_param_publication_generic_declared_result(
    const SemanticContext *ctx, const ASTNode *call,
    const Type **declared_type, const Type **instance_type)
{
    if (declared_type == NULL || instance_type == NULL) return NULL;
    *declared_type = NULL;
    *instance_type = NULL;
    ASTNode *decl = semantic_param_publication_direct_callee(ctx, call);
    PublishedNode *value = publication_result_current(ctx, call);
    if (decl == NULL || value == NULL || value->nominal_result != NULL ||
        value->stdlib || !value->kind_present ||
        value->builtin != BUILTIN_NOT_BUILTIN) return NULL;
    const PendingRoutine *row = publication_routine(
        ctx->function_param_publications, ast_node_stable_id(decl));
    PublicationGenericBinding bound[PUBLICATION_GENERIC_BINDING_LIMIT];
    size_t bound_count = 0;
    if (row == NULL || row->return_type == value->value_type ||
        !semantic_param_publication_routine_result_current(ctx, decl,
            row->return_type) ||
        !publication_generic_instance(row->return_type, value->value_type,
            bound, &bound_count, 0) || bound_count == 0) return NULL;
    const char *name = ast_call_semantic_value_type_name(call);
    if (name != NULL && (value->value_type->name == NULL ||
            strcmp(name, value->value_type->name) != 0))
        return NULL;
    for (size_t p = 0; p < value->argument_count; p++)
        if (!semantic_param_publication_checked_argument(ctx, call, p))
            return NULL;
    *declared_type = row->return_type;
    *instance_type = value->value_type;
    return decl;
}
PublishedNode *publication_checked_intrinsic(const SemanticContext *ctx,
    const ASTNode *call, uint32_t kind, const Type *type, size_t count)
{
    if (!publication_generation_ready(ctx) || (!ctx->function_param_publications->pending &&
        !ctx->function_param_publications->inputs_ready)) return NULL;
    PublishedNode *row = publication_node(ctx->function_param_publications, call, false);
    if (!publication_call_ready(ctx, row) || !row->value_present || row->meta || row->value_type != type ||
        row->value_shape != AST_CALL || row->declaration != 0 || row->value_binding != 0 || row->stdlib ||
        !row->kind_present || row->builtin != kind || row->target_shape != AST_IDENTIFIER ||
        row->target_binding != 0 || row->target_id == 0 || row->target_name == NULL ||
        row->nominal_result != NULL || row->argument_count != count) return NULL;
    for (size_t p = 0; p < count; p++) {
        const PublishedCallArgument *arg = &row->arguments[p];
        PublishedNode *value = publication_node(ctx->function_param_publications, arg->node, false);
        if (arg->id == 0 || value == NULL || !value->value_present || value->meta ||
            value->value_type == NULL || value->value_type == TYPE_UNKNOWN || value->value_type != arg->type ||
            value->value_shape != arg->shape || (arg->shape == AST_IDENTIFIER && value->binding_id != arg->binding) ||
            (arg->shape == AST_CALL && !publication_call_ready(ctx, value))) return NULL;
    }
    return row;
}
bool semantic_param_publication_checked_readfile_independent(
    const SemanticContext *ctx, const ASTNode *call)
{
    PublishedNode *row = publication_checked_intrinsic(ctx, call,
        BUILTIN_READ_FILE, TYPE_STRING, 1);
    if (row == NULL || row->declared_callable || row->selected_callable != NULL ||
        row->selected_callable_id != 0 || row->result_relation ||
        strcmp(row->target_name, "ReadFile") != 0 ||
        row->arguments[0].type != TYPE_STRING) return false;
    const char *result_name = ast_call_semantic_value_type_name(call);
    const ASTNode *argument = row->arguments[0].node;
    const char *argument_name = argument->type == AST_CALL
        ? ast_call_semantic_value_type_name(argument) : NULL;
    return (result_name == NULL || strcmp(result_name, TYPE_STRING->name) == 0) &&
        (argument_name == NULL || strcmp(argument_name, TYPE_STRING->name) == 0);
}
PublishedNode *publication_allocator_binding(const SemanticContext *ctx, uint32_t id)
{
    FunctionParamPublicationStore *store = ctx->function_param_publications;
    return publication_node_by_id(store, id);
}
