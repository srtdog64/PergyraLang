#include "function_param_publication_routines_shared.h"
bool semantic_param_publication_record_routine(SemanticContext *ctx, ASTNode *decl,
    size_t count, Type **types, Type *function_type, bool normal_exit_closed)
{
    if (!semantic_param_publication_pending(ctx) || decl == NULL || ast_node_stable_id(decl) == 0 ||
        decl->type != AST_FUNC_DECL || function_type == NULL || count != ast_func_param_count(decl) ||
        count != type_function_param_count(function_type) || (count != 0 && types == NULL)) return false;
    FunctionParamPublicationStore *store = ctx->function_param_publications;
    PublishedNode *node = publication_node(store, decl, true);
    if (node == NULL) return false;
    for (size_t p = 0; p < count; p++)
        if (types[p] == NULL || !type_equals(types[p], type_function_param_type(function_type, p)) ||
            ast_func_param(decl, p) == NULL || ast_func_param_stable_id(ast_func_param(decl, p)) == 0 ||
            ast_func_param(decl, p)->mode != type_function_param_mode(function_type, p)) return false;
    if (node->routine_index != 0) {
        if (node->routine_index > store->routine_count) return false;
        PendingRoutine *prior = &store->routines[node->routine_index - 1];
        if (prior->decl != decl || prior->function_type != function_type ||
            prior->count != count || prior->normal_exit_closed != normal_exit_closed) return false;
        if (prior->body != ast_func_body(decl) || prior->body_id != ast_node_stable_id(prior->body)) return false;
        for (size_t p = 0; p < count; p++) if (prior->types[p] != types[p] ||
            prior->formals[p].id != ast_func_param_stable_id(ast_func_param(decl, p)) ||
            prior->formals[p].mode != ast_func_param(decl, p)->mode) return false;
        return true;
    }
    if (count > SIZE_MAX / sizeof(*types) || count > SIZE_MAX / sizeof(PublishedFormal) ||
        !semantic_param_publication_reserve_storage((void **)&store->routines,
            &store->routine_capacity, store->routine_count, sizeof(*store->routines))) return false;
    Type **copy = count == 0 ? NULL : malloc(count * sizeof(*copy));
    PublishedFormal *formals = count == 0 ? NULL : malloc(count * sizeof(*formals));
    if (count != 0 && (copy == NULL || formals == NULL)) { free(copy); free(formals); return false; }
    if (count != 0) memcpy(copy, types, count * sizeof(*copy));
    for (size_t p = 0; p < count; p++) formals[p] = (PublishedFormal){
        ast_func_param_stable_id(ast_func_param(decl, p)), ast_func_param(decl, p)->mode,
        ast_func_param(decl, p)->type, ast_node_stable_id(ast_func_param(decl, p)->type),
        types[p]->kind, type_is_anchored_resource_handle(types[p])};
    char *module = pergyra_strdup(ctx->current_module_path);
    if (ctx->current_module_path != NULL && module == NULL) { free(copy); free(formals); return false; }
    store->routines[store->routine_count++] = (PendingRoutine){decl, function_type, copy, count,
        ast_node_stable_id(decl), module, formals, ast_func_body(decl), ast_node_stable_id(ast_func_body(decl)),
        normal_exit_closed,
        type_function_return_type(function_type), ast_func_return_type(decl),
        ast_node_stable_id(ast_func_return_type(decl)), decl->is_async_decl,
        false};
    node->routine_index = store->routine_count;
    return true;
}
static bool publication_routine_inputs_replay(const PendingRoutine *row,
    const ASTNode *decl, bool require_body)
{
    if (row == NULL || decl == NULL || decl->type != AST_FUNC_DECL || row->decl != decl ||
        row->id != ast_node_stable_id(decl) || row->count != ast_func_param_count(decl) ||
        row->count != type_function_param_count(row->function_type) || row->body != ast_func_body(decl) ||
        row->body_id != ast_node_stable_id(row->body) ||
        (require_body && (row->body == NULL || row->body_id == 0)) ||
        !type_function_has_body_summary(row->function_type)) return false;
    for (size_t p = 0; p < row->count; p++) {
        FuncParam *param = ast_func_param(decl, p);
        if (param == NULL || row->formals[p].id != ast_func_param_stable_id(param) ||
            row->formals[p].type_node != param->type ||
            row->formals[p].type_node_id != ast_node_stable_id(param->type) ||
            row->formals[p].mode != param->mode || param->mode != type_function_param_mode(row->function_type, p) ||
            !type_equals(row->types[p], type_function_param_type(row->function_type, p))) return false;
    }
    return true;
}

bool semantic_param_publication_routine_inputs_current(const SemanticContext *ctx,
    const ASTNode *decl, bool require_body)
{
    if (!publication_generation_ready(ctx)) return false;
    FunctionParamPublicationStore *store = ctx->function_param_publications;
    const PendingRoutine *row = publication_routine(store,
        ast_node_stable_id(decl));
    if (row == NULL) return false;
    if (store->inputs_ready) {
        if (!row->inputs_current_at_seal) return false;
        if (!store->verify_currency_memo)
            return !require_body || (row->body != NULL && row->body_id != 0);
    }
    return publication_routine_inputs_replay(row, decl, require_body);
}
bool semantic_param_publication_parameter_is_anchored_handle(
    const SemanticContext *ctx, const ASTNode *decl, size_t ordinal, bool *anchored)
{
    if (!semantic_param_publication_inputs_ready(ctx) || anchored == NULL) return false;
    const PendingRoutine *row = publication_routine(ctx->function_param_publications, ast_node_stable_id(decl));
    if (!semantic_param_publication_routine_inputs_current(ctx, decl, true) || ordinal >= row->count) return false;
    const PublishedFormal *formal = &row->formals[ordinal];
    if (formal->id == 0 || (formal->type_node != NULL && formal->type_node_id == 0) ||
        row->types[ordinal] == NULL || row->types[ordinal] == TYPE_UNKNOWN ||
        row->types[ordinal] != type_function_param_type(row->function_type, ordinal) ||
        formal->kind != row->types[ordinal]->kind || formal->anchored != type_is_anchored_resource_handle(row->types[ordinal])) return false;
    *anchored = formal->anchored;
    return true;
}
bool semantic_param_publication_return_backing_required(
    const SemanticContext *ctx, const ASTNode *decl, size_t ordinal, bool *required)
{
    if (required == NULL || !semantic_param_publication_inputs_ready(ctx) ||
        !semantic_param_publication_routine_inputs_current(ctx, decl, true)) return false;
    const PendingRoutine *row = publication_routine(ctx->function_param_publications, ast_node_stable_id(decl));
    if (row == NULL || ordinal >= row->count || row->types == NULL || row->formals == NULL ||
        row->types[ordinal] == NULL || row->types[ordinal] == TYPE_UNKNOWN ||
        row->async != decl->is_async_decl || row->return_type == NULL || row->return_type == TYPE_UNKNOWN ||
        row->return_type != type_function_return_type(row->function_type) ||
        (row->return_node != NULL && row->return_node_id == 0) ||
        row->return_node != ast_func_return_type(decl) ||
        row->return_node_id != ast_node_stable_id(row->return_node)) return false;
    bool anchored;
    if (!semantic_param_publication_parameter_is_anchored_handle(ctx, decl, ordinal, &anchored)) return false;
    *required = !publication_physical_scalar(row->types[ordinal]) &&
        !(row->return_type == TYPE_VOID || publication_physical_scalar(row->return_type));
    return true;
}
bool publication_routine_header_current(
    const SemanticContext *ctx, const ASTNode *decl)
{
    if (!semantic_param_publication_inputs_ready(ctx)) return false;
    const PendingRoutine *row = publication_routine(ctx->function_param_publications, ast_node_stable_id(decl));
    if (!semantic_param_publication_routine_inputs_current(ctx, decl, true) || row->async != decl->is_async_decl ||
        row->return_type == NULL || row->return_type == TYPE_UNKNOWN ||
        row->return_type != type_function_return_type(row->function_type) ||
        row->return_node != ast_func_return_type(decl) ||
        row->return_node_id != ast_node_stable_id(row->return_node)) return false;
    for (size_t p = 0; p < row->count; p++) {
        bool anchored;
        if (!semantic_param_publication_parameter_is_anchored_handle(ctx, decl, p, &anchored)) return false;
    }
    return true;
}
bool semantic_param_publication_routine_relation_header_ready(const SemanticContext *ctx, const ASTNode *decl)
{
    return publication_routine_header_current(ctx, decl) && !decl->is_async_decl;
}
bool semantic_param_publication_routine_no_output_header_ready(const SemanticContext *ctx, const ASTNode *decl)
{
    if (!semantic_param_publication_routine_relation_header_ready(ctx, decl)) return false;
    for (size_t p = 0; p < ast_func_param_count(decl); p++)
        if (ast_func_param(decl, p)->mode != PARAM_MODE_REF && ast_func_param(decl, p)->mode != PARAM_MODE_DEFAULT) return false;
    return true;
}
bool semantic_param_publication_routine_return_storage_free(const SemanticContext *ctx, const ASTNode *decl)
{
    if (!semantic_param_publication_routine_relation_header_ready(ctx, decl)) return false;
    const PendingRoutine *row = publication_routine(ctx->function_param_publications, ast_node_stable_id(decl));
    return row->return_type == TYPE_VOID || publication_physical_scalar(row->return_type);
}
bool semantic_param_publication_owned_sink_formal_current(
    const SemanticContext *ctx, const ASTNode *decl, size_t ordinal)
{
    if (!semantic_param_publication_routine_return_storage_free(ctx, decl))
        return false;
    const PendingRoutine *row = publication_routine(
        ctx->function_param_publications, ast_node_stable_id(decl));
    if (row == NULL || ordinal >= row->count || row->formals == NULL ||
        row->types == NULL || row->formals[ordinal].mode != PARAM_MODE_OWN)
        return false;
    for (size_t p = 0; p < row->count; p++) {
        if (p == ordinal || row->formals[p].mode == PARAM_MODE_OWN ||
            row->formals[p].mode == PARAM_MODE_REF)
            continue;
        if (row->formals[p].mode != PARAM_MODE_DEFAULT ||
            row->types[p] == NULL || row->types[p] == TYPE_UNKNOWN ||
            !publication_physical_scalar(row->types[p]))
            return false;
    }
    return true;
}
bool semantic_param_publication_routine_return_dependency_is_scalar(
    const SemanticContext *ctx, const ASTNode *decl)
{
    return semantic_param_publication_routine_no_output_header_ready(ctx, decl) &&
        semantic_param_publication_routine_return_storage_free(ctx, decl);
}
bool semantic_param_publication_value_is_physical_scalar(const SemanticContext *ctx, const ASTNode *value)
{
    PublishedNode *row = publication_current_value(ctx, value);
    return row != NULL && row->physical_scalar && publication_physical_scalar(row->value_type);
}

bool semantic_param_publication_iteration_binding_shares_backing(
    const SemanticContext *ctx, const ASTNode *loop, bool *shares, bool *names_text)
{
    if (ctx == NULL || loop == NULL || loop->type != AST_FOR_LOOP ||
        shares == NULL || names_text == NULL || ast_node_stable_id(loop) == 0 ||
        ast_for_variable(loop) == NULL)
        return false;
    ASTNode *iterable = ast_for_iterable(loop);
    *names_text = false;
    if (iterable == NULL) {
        *shares = false;
        return ast_for_range_start(loop) != NULL &&
            ast_for_range_end(loop) != NULL;
    }
    SemanticPublishedValue value = semantic_param_publication_value(ctx,
        iterable);
    const Type *element = value.ok && !value.meta
        ? type_get_constructed_arg(value.type, 0) : NULL;
    if (element == NULL)
        return false;
    *names_text = type_equals(element, TYPE_STRING);
    *shares = !*names_text &&
        semantic_classify_ownership_type(element, ctx) !=
            OWNERSHIP_TYPE_COPY_ONLY;
    return true;
}
bool semantic_param_publication_physical_array_element_value(
    const SemanticContext *ctx, const ASTNode *value)
{
    if (value == NULL || value->type != AST_ARRAY_ACCESS ||
        !semantic_param_publication_value_is_physical_scalar(ctx, value)) return false;
    ASTNode *array = ast_array_access_array(value);
    ASTNode *index = ast_array_access_index(value);
    if (array == NULL || index == NULL || ast_node_stable_id(array) == 0 ||
        ast_node_stable_id(index) == 0) return false;
    SemanticPublishedValue element_value = semantic_param_publication_value(ctx, value);
    SemanticPublishedValue receiver = semantic_param_publication_value(ctx, array);
    SemanticPublishedValue offset = semantic_param_publication_value(ctx, index);
    const Type *element = receiver.ok && !receiver.meta &&
        type_is_constructed_named(receiver.type, "Array")
        ? type_get_constructed_arg(receiver.type, 0) : NULL;
    return element_value.ok && !element_value.meta && element != NULL &&
        publication_physical_scalar(element) &&
        type_equals(element, element_value.type) && offset.ok && !offset.meta &&
        type_equals(offset.type, TYPE_INT) &&
        semantic_param_publication_value_is_physical_scalar(ctx, index);
}
bool semantic_param_publication_record_checked_numeric_cast(SemanticContext *ctx, ASTNode *cast)
{
    if (!semantic_param_publication_pending(ctx) || cast == NULL || cast->type != AST_CAST ||
        ast_cast_target_type(cast) == NULL) return false;
    PublishedNode *operand = publication_node(ctx->function_param_publications, ast_cast_operand(cast), false);
    if (operand == NULL || !operand->value_present || !operand->physical_scalar ||
        operand->value_shape != ast_cast_operand(cast)->type) return false;
    PublishedNode *row = publication_node(ctx->function_param_publications, cast, true);
    if (row == NULL) return false;
    char *name = pergyra_strdup(ast_cast_target_type(cast));
    if (name == NULL) return false;
    free(row->target_name); row->target_name = name;
    row->target = ast_cast_operand(cast); row->target_id = ast_node_stable_id(row->target);
    row->cast_present = row->target_id != 0;
    return row->cast_present;
}
bool semantic_param_publication_checked_numeric_cast(const SemanticContext *ctx, const ASTNode *cast)
{
    if (cast == NULL || cast->type != AST_CAST ||
        !semantic_param_publication_value_is_physical_scalar(ctx, cast)) return false;
    PublishedNode *row = publication_node(ctx->function_param_publications, cast, false);
    const char *target = ast_cast_target_type(cast);
    return row != NULL && row->cast_present && row->target == ast_cast_operand(cast) &&
        row->target_id != 0 && row->target_id == ast_node_stable_id(row->target) &&
        row->target_name != NULL && target != NULL && strcmp(row->target_name, target) == 0 &&
        semantic_param_publication_value_is_physical_scalar(ctx, row->target);
}
bool semantic_param_publication_value_has_static_string_backing(const SemanticContext *ctx, const ASTNode *value)
{
    PublishedNode *row = publication_current_value(ctx, value);
    /* A fresh allocation can be copy-safe too; that does not make a ref
     * transfer its cleanup responsibility. Only literals have static storage. */
    return row != NULL && row->string_value && row->value_shape == AST_STRING && row->copy_escape;
}
static void
publication_pending_borrowed_call_retire(PendingRefCall *row)
{
    if (row == NULL) return;
    free(row->borrowed);
    free(row->destination);
    free(row->fix);
    free(row->module);
    free(row->target_name);
    *row = (PendingRefCall){0};
}

static bool
publication_pending_borrowed_call_build(SemanticContext *ctx,
    ASTNode *call, ASTNode *site, ASTNode *callee, size_t ordinal,
    ParamMode mode, const Type *type, const char *borrowed,
    const char *destination, const char *fix, PendingRefCall *row)
{
    size_t formal = 0;
    bool tuple_current = mode == PARAM_MODE_REF
        ? publication_ref_call_tuple(
            ctx, call, site, callee, ordinal, &formal)
        : mode == PARAM_MODE_DEFAULT
            && publication_default_borrow_call_tuple(
                ctx, call, site, callee, ordinal, &formal);
    if (row == NULL || !semantic_param_publication_pending(ctx) ||
        !tuple_current ||
        (ctx->current_function_decl != NULL && ast_node_stable_id(ctx->current_function_decl) == 0) ||
        type == NULL || borrowed == NULL) return false;
    *row = (PendingRefCall){.call = call, .site = site, .callee = callee,
        .caller = ctx->current_function_decl, .ordinal = ordinal, .type = type,
        .borrowed = pergyra_strdup(borrowed), .destination = pergyra_strdup(destination),
        .fix = pergyra_strdup(fix), .call_id = ast_node_stable_id(call),
        .site_id = ast_node_stable_id(site), .callee_id = ast_node_stable_id(callee),
        .caller_id = ast_node_stable_id(ctx->current_function_decl),
        .module = pergyra_strdup(ctx->current_module_path), .call_target = ast_call_callee(call),
        .call_target_id = ast_node_stable_id(ast_call_callee(call)),
        .argument_count = ast_call_arg_count(call)};
    row->formal_ordinal = formal;
    row->formal_id = ast_func_param_stable_id(ast_func_param(callee, formal));
    row->site_shape = site->type;
    row->site_binding_id = ast_identifier_binding_syntax_id(site);
    row->target_shape = row->call_target == NULL ? 0 : row->call_target->type;
    row->target_binding_id = ast_identifier_binding_syntax_id(row->call_target);
    row->call_receiver = row->target_shape == AST_MEMBER_ACCESS
        ? ast_member_object(row->call_target) : NULL;
    row->call_receiver_id = ast_node_stable_id(row->call_receiver);
    PublishedNode *receiver = publication_node(
        ctx->function_param_publications, row->call_receiver, false);
    row->call_receiver_type = receiver != NULL && receiver->value_present &&
        receiver->id == row->call_receiver_id && !receiver->meta
        ? receiver->value_type
        : publication_node(ctx->function_param_publications, call, false) != NULL
            ? publication_node(ctx->function_param_publications, call, false)->selected_receiver_type
            : NULL;
    const char *target_name = row->target_shape == AST_IDENTIFIER
        ? ast_identifier_name(row->call_target)
        : row->target_shape == AST_MEMBER_ACCESS
            ? ast_member_name(row->call_target) : NULL;
    row->target_name = pergyra_strdup(target_name);
    if (row->call_target == NULL || row->call_target_id == 0 ||
        (row->call_target->type != AST_IDENTIFIER && row->call_target->type != AST_MEMBER_ACCESS) ||
        row->formal_id == 0 || target_name == NULL || row->target_name == NULL ||
        (row->call_receiver != NULL && row->call_receiver_id == 0) ||
        row->borrowed == NULL ||
        (destination != NULL && row->destination == NULL) ||
        (fix != NULL && row->fix == NULL) ||
        (ctx->current_module_path != NULL && row->module == NULL)) {
        publication_pending_borrowed_call_retire(row);
        return false;
    }
    return true;
}

bool semantic_param_publication_record_call(SemanticContext *ctx,
    ASTNode *call, ASTNode *site, ASTNode *callee, size_t ordinal,
    const Type *type, const char *borrowed, const char *destination,
    const char *fix)
{
    PendingRefCall row = {0};
    if (!publication_pending_borrowed_call_build(ctx, call, site, callee,
            ordinal, PARAM_MODE_REF, type, borrowed, destination, fix, &row))
        return false;
    FunctionParamPublicationStore *store = ctx->function_param_publications;
    if (!semantic_param_publication_reserve_storage((void **)&store->calls,
            &store->call_capacity, store->call_count,
            sizeof(*store->calls))) {
        publication_pending_borrowed_call_retire(&row);
        return false;
    }
    store->calls[store->call_count++] = row;
    return true;
}

bool semantic_param_publication_record_default_borrow_call(
    SemanticContext *ctx, ASTNode *call, ASTNode *site, ASTNode *callee,
    size_t ordinal, const Type *type, const char *borrowed,
    const char *destination, const char *fix)
{
    PendingBorrowedDefaultCall row = {0};
    if (!publication_pending_borrowed_call_build(ctx, call, site, callee,
            ordinal, PARAM_MODE_DEFAULT, type, borrowed, destination, fix,
            &row))
        return false;
    FunctionParamPublicationStore *store = ctx->function_param_publications;
    if (!semantic_param_publication_reserve_storage(
            (void **)&store->default_borrow_calls,
            &store->default_borrow_call_capacity,
            store->default_borrow_call_count,
            sizeof(*store->default_borrow_calls))) {
        publication_pending_borrowed_call_retire(&row);
        return false;
    }
    store->default_borrow_calls[store->default_borrow_call_count++] = row;
    return true;
}
