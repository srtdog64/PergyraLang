#include "function_param_publication_owner_shared.h"
static bool publication_call_replay(const PublishedNode *row)
{
    uint32_t builtin = 0;
    if (row == NULL || !row->call_present || row->node->type != AST_CALL || row->target == NULL ||
        row->id != ast_node_stable_id(row->node) || row->target != ast_call_callee(row->node) ||
        row->caller_id != ast_node_stable_id(row->caller) ||
        row->target_id != ast_node_stable_id(row->target) ||
        row->target_shape != row->target->type || row->target_binding != ast_identifier_binding_syntax_id(row->target) ||
        row->call_receiver != (row->target_shape == AST_MEMBER_ACCESS ? ast_member_object(row->target) : NULL) ||
        row->call_receiver_id != ast_node_stable_id(row->call_receiver) ||
        (row->target_shape == AST_MEMBER_ACCESS && row->call_receiver_id == 0) ||
        ast_call_semantic_callee_builtin_kind(row->node, &builtin) != row->kind_present ||
        (row->kind_present && builtin != row->builtin) ||
        row->declaration != ast_call_semantic_callee_decl_id(row->node) ||
        row->value_binding != ast_call_semantic_callee_value_binding_id(row->node) ||
        row->stdlib != ast_call_semantic_callee_is_stdlib(row->node) || row->declared_callable != ast_call_semantic_callee_declared_callable(row->node) ||
        row->argument_count != ast_call_arg_count(row->node) ||
        (row->selected_callable != NULL && (row->selected_callable->type != AST_FUNC_DECL ||
         row->selected_callable_id == 0 || row->selected_callable_id != row->declaration ||
         row->selected_callable_id != ast_node_stable_id(row->selected_callable))) ||
        (row->argument_count != 0 && row->arguments == NULL)) return false;
    for (size_t i = 0; i < row->argument_count; i++) {
        const PublishedCallArgument *arg = &row->arguments[i];
        if (arg->node != ast_call_argument(row->node, i) || arg->node == NULL || arg->shape != arg->node->type ||
            arg->id != ast_node_stable_id(arg->node) || arg->binding != ast_identifier_binding_syntax_id(arg->node) ||
            (row->selected_callable != NULL && (arg->formal_ordinal >= ast_func_param_count(row->selected_callable) ||
             arg->formal_id == 0 || arg->formal_id != ast_func_param_stable_id(
                 ast_func_param(row->selected_callable, arg->formal_ordinal))))) return false;
    }
    const char *name = row->target->type == AST_IDENTIFIER ? ast_identifier_name(row->target) :
        row->target->type == AST_MEMBER_ACCESS ? ast_member_name(row->target) : NULL;
    return row->target_name == NULL || (name != NULL && strcmp(row->target_name, name) == 0);
}

bool publication_call_ready(const SemanticContext *ctx,
    const PublishedNode *row)
{
    const FunctionParamPublicationStore *store = ctx != NULL
        ? ctx->function_param_publications : NULL;
    if (store != NULL && store->inputs_ready) {
        if (row == NULL || !row->call_current_at_seal) return false;
        if (!store->verify_currency_memo) return true;
    }
    return publication_call_replay(row);
}
bool semantic_param_publication_record_nominal_result(SemanticContext *ctx,
    ASTNode *call, SemanticNominalResultSnapshot *snapshot)
{
    if (snapshot == NULL || (snapshot->field_count != 0 && snapshot->fields == NULL) || snapshot->result_type_name == NULL ||
        snapshot->field_count != ast_call_arg_count(call) ||
        !semantic_param_publication_record_checked_call(ctx, call)) return false;
    PublishedNode *row = publication_node(ctx->function_param_publications, call, false);
    if (row == NULL || row->nominal_result != NULL) return false;
    for (size_t i = 0; i < row->argument_count; i++) {
        PublishedNode *arg = publication_node(ctx->function_param_publications, row->arguments[i].node, false);
        if (arg == NULL || !arg->value_present ||
            arg->value_shape != arg->node->type || snapshot->fields[i].argument_type_name == NULL ||
            (arg->node->type == AST_IDENTIFIER && arg->binding_id != ast_identifier_binding_syntax_id(arg->node)) ||
            (arg->node->type == AST_CALL && !publication_call_ready(ctx, arg))) return false;
        char *name = pergyra_strdup(snapshot->fields[i].argument_type_name);
        if (name == NULL) return false;
        free(arg->value_type_name); arg->value_type_name = name;
    }
    row->nominal_result = snapshot;
    return true;
}
PublishedNode *publication_result_current(const SemanticContext *ctx, const ASTNode *call)
{
    if (call == NULL || call->type != AST_CALL) return NULL;
    PublishedNode *row = publication_current_value(ctx, call);
    if (row == NULL || row->value_type == NULL || row->value_type == TYPE_UNKNOWN ||
        (row->nominal_result != NULL && (row->value_type_name == NULL ||
         row->value_type->kind != TYPE_KIND_CLASS || row->value_type->nominal_flavor != row->nominal_result->flavor ||
         !constructor_payload_type_ready(row->value_type, true) ||
         (row->nominal_result->flavor == TYPE_NOMINAL_SUBJECT &&
          semantic_host_decl_for_type((SemanticContext *)ctx, row->value_type) != row->nominal_result->decl) ||
         !semantic_nominal_result_snapshot_current(ctx, call, row->nominal_result) ||
         row->value_type->name == NULL || strcmp(row->value_type->name, row->value_type_name) != 0 ||
         strcmp(row->value_type_name, row->nominal_result->result_type_name) != 0))) {
        return NULL;
    }
    for (size_t i = 0; i < row->argument_count; i++) {
        PublishedNode *value = publication_current_value(ctx, row->arguments[i].node);
        if (value == NULL || row->arguments[i].type == NULL || row->arguments[i].type == TYPE_UNKNOWN ||
            row->arguments[i].type != value->value_type ||
            (row->nominal_result != NULL && (value->value_type_name == NULL ||
             strcmp(value->value_type_name, row->nominal_result->fields[i].argument_type_name) != 0 ||
             (value->node->type == AST_CALL && ast_call_semantic_value_type_name(value->node) != NULL &&
               strcmp(value->value_type_name, ast_call_semantic_value_type_name(value->node)) != 0)))) {
            return NULL;
        }
    }
    return row;
}
bool semantic_param_publication_nominal_result_complete(const SemanticContext *ctx, const ASTNode *call)
{
    PublishedNode *row = publication_result_current(ctx, call);
    return row != NULL && row->nominal_result != NULL;
}

bool publication_promote_exact_nominal_string_array_transfer(
    SemanticContext *ctx, ASTNode *call, size_t actual,
    uint32_t function_id, uint32_t binding_id)
{
    if (ctx == NULL || call == NULL || call->type != AST_CALL ||
        function_id == 0 || binding_id == 0 ||
        actual >= ast_call_arg_count(call) ||
        !semantic_param_publication_checked_argument(ctx, call, actual))
        return false;
    PublishedNode *published = publication_result_current(ctx, call);
    SemanticNominalResultSnapshot *snapshot = published != NULL
        ? published->nominal_result : NULL;
    SemanticNominalResultField *field = snapshot != NULL &&
        actual < snapshot->field_count ? &snapshot->fields[actual] : NULL;
    ASTNode *argument = ast_call_argument(call, actual);
    bool depends = false, retains = true;
    if (field == NULL || argument == NULL ||
        argument->type != AST_IDENTIFIER ||
        ast_identifier_binding_syntax_id(argument) != binding_id ||
        !field->string_array_elements_present ||
        field->string_array_elements.owned ||
        field->string_array_elements.function_id != function_id ||
        field->string_array_elements.binding_id != binding_id ||
        field->string_array_elements.dependency_call != NULL ||
        field->string_array_elements.dependency_call_id != 0 ||
        !semantic_param_publication_checked_result_relation(ctx, call,
            actual, &depends, &retains) || !depends || retains)
        return false;
    ArrayStorageReturnElementReceipt promoted =
        field->string_array_elements;
    promoted.owned = true;
    if (!semantic_array_storage_transferred_element_use_current(argument,
            ctx, &promoted))
        return false;
    field->string_array_elements.owned = true;
    return true;
}

SemanticPublishedValue semantic_param_publication_value(const SemanticContext *ctx, const ASTNode *value)
{
    PublishedNode *row = publication_current_value(ctx, value);
    if (row == NULL) return (SemanticPublishedValue){0};
    return (SemanticPublishedValue){true, row->copy_escape, row->meta, row->category, row->origin_ready, row->value_type};
}
bool semantic_param_publication_execution(const SemanticContext *ctx,
    const ASTNode *statement, bool *reachable)
{
    if (reachable == NULL || !semantic_param_publication_inputs_ready(ctx)) return false;
    PublishedNode *row = publication_node(ctx->function_param_publications, statement, false);
    if (row == NULL || !row->execution_present) return false;
    *reachable = row->reachable; return true;
}
bool semantic_param_publication_argument_borrowed_for_call(const SemanticContext *ctx, const ASTNode *call, size_t ordinal)
{
    if (!semantic_param_publication_checked_argument(ctx, call, ordinal)) return false;
    if (!semantic_param_publication_value(ctx, ast_call_argument(call, ordinal)).ok) return false;
    PublishedNode *row = publication_node(ctx->function_param_publications, call, false);
    PgyRegionRetentionKind retention = PGY_REGION_RETENTION_UNKNOWN;
    if (row->declaration != 0 || row->value_binding != 0 || !row->kind_present) return false;
    return (row->builtin != BUILTIN_NOT_BUILTIN ?
        semantic_region_retention_summary_for_builtin(row->builtin, ordinal, &retention) :
        semantic_region_retention_summary_for_stdlib(call, ordinal, &retention)) && retention == PGY_REGION_RETENTION_BORROWED_FOR_CALL;
}
bool semantic_param_publication_local_call(const SemanticContext *ctx, const ASTNode *call, size_t ordinal)
{
    if (!semantic_param_publication_checked_argument(ctx, call, ordinal)) return false;
    return publication_node(ctx->function_param_publications, call, false)->local ||
        semantic_param_publication_argument_borrowed_for_call(ctx, call, ordinal);
}
bool semantic_param_publication_string_argument_read_only(
    const SemanticContext *ctx, const ASTNode *call, size_t ordinal)
{
    if (!semantic_param_publication_argument_borrowed_for_call(ctx, call, ordinal) ||
        ast_call_callee(call) == NULL || ast_call_callee(call)->type != AST_IDENTIFIER) return false;
    PublishedNode *value = publication_current_value(ctx, ast_call_argument(call, ordinal));
    /* Registered String operands are const-input reads or copied inputs.
     * Mutation-capable receivers such as Write's Slot are not String values. */
    return value != NULL && value->string_value;
}
uint32_t semantic_param_publication_binding(const SemanticContext *ctx, const ASTNode *value)
{
    return value != NULL && value->type == AST_IDENTIFIER && semantic_param_publication_value(ctx, value).ok ?
        ast_identifier_binding_syntax_id(value) : 0;
}
bool semantic_param_publication_record_assignment_replacement(SemanticContext *ctx,
    ASTNode *assignment, uint32_t binding, const Type *target_type)
{
    if (!semantic_param_publication_pending(ctx) || assignment == NULL ||
        assignment->type != AST_ASSIGNMENT || binding == 0 || target_type == NULL ||
        target_type == TYPE_UNKNOWN || type_is_slot_handle(target_type) ||
        type_is_resource_handle(target_type)) return false;
    ASTNode *target = ast_assignment_target(assignment), *value = ast_assignment_value(assignment);
    const char *type_name = ast_assignment_semantic_binding_type_name(assignment);
    if (target == NULL || target->type != AST_IDENTIFIER || value == NULL ||
        ast_identifier_binding_syntax_id(target) != binding || ast_node_stable_id(target) == 0 ||
        ast_node_stable_id(value) == 0 || type_name == NULL || target_type->name == NULL ||
        strcmp(type_name, target_type->name) != 0) return false;
    PublishedNode *row = publication_node(ctx->function_param_publications, assignment, true);
    char *name = pergyra_strdup(type_name);
    if (row == NULL || name == NULL) { free(name); return false; }
    free(row->target_name); row->target_name = name;
    row->target = target; row->target_id = ast_node_stable_id(target);
    row->target_shape = target->type; row->target_binding = binding;
    row->assignment_rhs = value; row->assignment_rhs_id = ast_node_stable_id(value);
    row->assignment_rhs_shape = value->type;
    row->assignment_rhs_binding = ast_identifier_binding_syntax_id(value);
    row->assignment_replacement = true;
    return true;
}
bool semantic_param_publication_assignment_replacement(const SemanticContext *ctx, const ASTNode *assignment)
{
    PublishedNode *row = publication_current_value(ctx, assignment);
    if (row == NULL || !row->assignment_replacement || assignment->type != AST_ASSIGNMENT ||
        row->target == NULL || row->target != ast_assignment_target(assignment) ||
        row->target->type != AST_IDENTIFIER || row->target_shape != row->target->type ||
        row->target_id == 0 || row->target_id != ast_node_stable_id(row->target) ||
        row->target_binding == 0 || row->target_binding != semantic_param_publication_binding(ctx, row->target) ||
        row->assignment_rhs == NULL || row->assignment_rhs != ast_assignment_value(assignment) ||
        row->assignment_rhs_id == 0 || row->assignment_rhs_id != ast_node_stable_id(row->assignment_rhs) ||
        row->assignment_rhs_shape != row->assignment_rhs->type ||
        row->assignment_rhs_binding != ast_identifier_binding_syntax_id(row->assignment_rhs) ||
        !semantic_param_publication_value(ctx, row->assignment_rhs).ok || row->target_name == NULL ||
        ast_assignment_semantic_binding_type_name(assignment) == NULL ||
        strcmp(row->target_name, ast_assignment_semantic_binding_type_name(assignment)) != 0) return false;
    return true;
}
bool semantic_param_publication_value_call_target(const SemanticContext *ctx, const ASTNode *call)
{
    if (!semantic_param_publication_checked_call(ctx, call)) return false;
    PublishedNode *row = publication_node(ctx->function_param_publications, call, false);
    if (row == NULL || row->value_binding != 0 || row->target == NULL ||
        row->target->type != AST_IDENTIFIER) return false;
    if (row->nominal_result != NULL) {
        bool depends = false, retains = true;
        return semantic_nominal_result_snapshot_current(ctx, call, row->nominal_result) &&
            (row->argument_count == 0 ||
             (semantic_param_publication_checked_result_relation(ctx, call, 0, &depends, &retains) && !retains));
    }
    return row->kind_present && row->declaration == 0 &&
        (row->builtin != BUILTIN_NOT_BUILTIN || row->stdlib);
}

/* Pending typed projection owns the child-to-formal identity; ready-only
 * projection queries cannot be used while the String argument is issued. */
bool semantic_param_publication_pending_projection_formal_root(SemanticContext *ctx,
    ASTNode *caller, const ASTNode *value, const ASTNode **root_out, size_t *formal_out)
{
    if (ctx == NULL || caller == NULL || value == NULL || root_out == NULL ||
        formal_out == NULL || !semantic_param_publication_pending(ctx)) return false;
    FunctionParamPublicationStore *store = ctx->function_param_publications;
    PublishedNode *row = publication_node(store, value, false);
    const PublishedProjection *p = row == NULL ? NULL : &row->projection;
    if (p == NULL || !p->present || row->caller != caller ||
        row->caller_id != ast_node_stable_id(caller) || p->root == NULL ||
        p->root->type != AST_IDENTIFIER || p->root_id == 0 ||
        p->root_id != ast_node_stable_id(p->root) ||
        p->root_binding_id != ast_identifier_binding_syntax_id(p->root))
        return false;
    PublishedNode *root = publication_node(store, p->root, false);
    const Type *type = root == NULL ? NULL : root->value_type;
    if (root == NULL || !root->value_present || root->meta || type == NULL ||
        !(type_is_constructed_named(type, "Array") ||
          type_is_constructed_named(type, "Slice") ||
          type->kind == TYPE_KIND_CLASS || type->kind == TYPE_KIND_TUPLE))
        return false;
    size_t found = SIZE_MAX;
    for (size_t pidx = 0; pidx < ast_func_param_count(caller); pidx++)
        if (p->root_binding_id == ast_func_param_stable_id(ast_func_param(caller, pidx))) {
            if (found != SIZE_MAX) return false;
            found = pidx;
        }
    if (found == SIZE_MAX) return false;
    *root_out = p->root;
    *formal_out = found;
    return true;
}
