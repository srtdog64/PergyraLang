#include "collection_member_path_owner_shared.h"

bool
collection_member_move_path_identity(const ASTNode *member_access,
                                     SemanticContext *ctx,
                                     PgyCollectionMemberPath *out)
{
    const ASTNode *members[PGY_COLLECTION_MEMBER_PATH_LIMIT];
    const ASTNode *root;
    Symbol *binding;
    Type *value_type;
    size_t member_count = 0;

    if (out != NULL)
        memset(out, 0, sizeof(*out));
    if (member_access == NULL || member_access->type != AST_MEMBER_ACCESS
        || ctx == NULL || out == NULL)
        return false;
    root = member_access;
    while (root != NULL && root->type == AST_MEMBER_ACCESS) {
        if (member_count == PGY_COLLECTION_MEMBER_PATH_LIMIT)
            return false;
        members[member_count++] = root;
        root = ast_member_object(root);
    }
    if (root == NULL || root->type != AST_IDENTIFIER)
        return false;
    binding = scope_lookup(ctx->scope, ast_identifier_name(root));
    out->root_binding_id = receiver_binding_syntax_id((ASTNode *)root, binding);
    out->root = root;
    value_type = binding != NULL ? binding->type : NULL;
    out->root_type = value_type;
    if (out->root_binding_id == 0 || value_type == NULL || member_count == 0)
        return false;
    for (size_t depth = member_count; depth > 0; depth--) {
        const ASTNode *member = members[depth - 1];
        const char *field_name = ast_member_name(member);
        ASTNode *decl = semantic_host_decl_for_type(ctx, value_type);
        bool found = false;
        if (field_name == NULL || decl == NULL || decl->type != AST_CLASS_DECL)
            return false;
        size_t field_count = projection_source_field_count(decl);
        out->leaf_receiver_type = value_type;
        for (size_t i = 0; i < field_count; i++) {
            PgyDeclField field = projection_source_field_at(decl, i);
            if (field.name == NULL || strcmp(field.name, field_name) != 0)
                continue;
            if (found || field.declaration_syntax_id == 0
                || field.type_ast == NULL)
                return false;
            out->field_ids[out->field_count++] = field.declaration_syntax_id;
            value_type = projection_resolve_type_ref(field.type_ast, ctx);
            found = value_type != NULL && value_type != TYPE_UNKNOWN;
        }
        if (!found)
            return false;
    }
    out->result_type = value_type;
    return out->field_count == member_count;
}

Symbol *
collection_member_binding_by_id(SemanticContext *ctx, uint32_t binding_id)
{
    for (Scope *scope = ctx != NULL ? ctx->scope : NULL;
         scope != NULL;
         scope = scope->kind == SCOPE_FUNCTION ? NULL : scope->parent) {
        for (size_t i = 0; i < scope->symbol_count; i++) {
            Symbol *symbol = scope->symbols[i];
            if (symbol != NULL && symbol->decl_syntax_id == binding_id)
                return symbol;
        }
    }
    return NULL;
}

bool
collection_pending_value_current(SemanticContext *ctx, ASTNode *function,
                                 const ASTNode *value,
                                 PublishedNode **row_out)
{
    if (row_out != NULL) *row_out = NULL;
    if (ctx == NULL || function == NULL || value == NULL
        || !semantic_param_publication_pending(ctx))
        return false;
    PublishedNode *row = publication_node(
        ctx->function_param_publications, value, false);
    bool current = row != NULL && row->node == value
        && row->id != 0 && row->id == ast_node_stable_id(value)
        && row->value_present && !row->meta
        && row->value_shape == value->type
        && row->value_type != NULL && row->value_type != TYPE_UNKNOWN
        && row->caller == function && row->caller_id != 0
        && row->caller_id == ast_node_stable_id(function)
        && (value->type != AST_IDENTIFIER
            || (row->binding_id != 0
                && row->binding_id
                    == ast_identifier_binding_syntax_id(value)));
    if (current && row_out != NULL) *row_out = row;
    return current;
}

bool
collection_pending_member_path_current(SemanticContext *ctx,
                                       ASTNode *function,
                                       const ASTNode *value,
                                       PgyCollectionMemberPath *out)
{
    PgyCollectionMemberPath path;
    if (!collection_member_move_path_identity(value, ctx, &path))
        return false;
    PublishedNode *row = NULL;
    PublishedNode *root_row = NULL;
    const ASTNode *receiver = ast_member_object(value);
    if (path.field_count == 0 || receiver == NULL
        || !collection_pending_value_current(ctx, function, value, &row)
        || !collection_pending_value_current(
            ctx, function, path.root, &root_row)
        || root_row->binding_id != path.root_binding_id
        || !type_equals(root_row->value_type, path.root_type))
        return false;
    const PublishedProjection *projection = &row->projection;
    if (!projection->present || projection->member != value
        || projection->member_id != ast_node_stable_id(value)
        || projection->receiver != receiver
        || projection->receiver_id != ast_node_stable_id(receiver)
        || projection->root != path.root
        || projection->root_id != ast_node_stable_id(path.root)
        || projection->root_binding_id != path.root_binding_id
        || projection->caller != function
        || projection->caller_id != ast_node_stable_id(function)
        || projection->field_id
            != path.field_ids[path.field_count - 1]
        || !type_equals(
            projection->receiver_type, path.leaf_receiver_type)
        || !type_equals(projection->result_type, path.result_type)
        || !type_equals(projection->field_type, path.result_type)
        || !type_equals(row->value_type, path.result_type))
        return false;
    if (out != NULL) *out = path;
    return true;
}

bool
collection_published_typed_member_path_current(
    const ASTNode *member_access, SemanticContext *ctx,
    ASTNode **function_out, PgyCollectionMemberPath *path_out)
{
    const ASTNode *members[PGY_COLLECTION_MEMBER_PATH_LIMIT];
    const ASTNode *root = member_access;
    PgyCollectionMemberPath path = {0};
    FunctionParamPublicationStore *store = ctx != NULL
        ? ctx->function_param_publications : NULL;
    PublishedNode *root_row;
    ASTNode *function;
    const Type *value_type;
    size_t member_count = 0;

    if (function_out != NULL) *function_out = NULL;
    if (path_out != NULL) memset(path_out, 0, sizeof(*path_out));
    if (ctx == NULL || store == NULL || path_out == NULL
        || member_access == NULL || member_access->type != AST_MEMBER_ACCESS
        || !semantic_param_publication_inputs_ready(ctx))
        return false;
    while (root != NULL && root->type == AST_MEMBER_ACCESS) {
        if (member_count == PGY_COLLECTION_MEMBER_PATH_LIMIT)
            return false;
        members[member_count++] = root;
        root = ast_member_object(root);
    }
    if (root == NULL || root->type != AST_IDENTIFIER || member_count == 0)
        return false;
    root_row = publication_node(store, root, false);
    function = root_row != NULL ? (ASTNode *)root_row->caller : NULL;
    path.root = root;
    path.root_binding_id = ast_identifier_binding_syntax_id(root);
    path.root_type = root_row != NULL ? root_row->value_type : NULL;
    if (root_row == NULL || function == NULL
        || function->type != AST_FUNC_DECL || path.root_binding_id == 0
        || root_row->node != root || root_row->id != ast_node_stable_id(root)
        || !root_row->value_present || root_row->meta
        || root_row->binding_id != path.root_binding_id
        || root_row->caller_id != ast_node_stable_id(function)
        || path.root_type == NULL || path.root_type == TYPE_UNKNOWN)
        return false;
    value_type = path.root_type;
    for (size_t depth = member_count; depth > 0; depth--) {
        const ASTNode *member = members[depth - 1];
        const ASTNode *receiver = ast_member_object(member);
        PublishedNode *row = publication_node(store, member, false);
        const PublishedProjection *projection = row != NULL
            ? &row->projection : NULL;
        if (row == NULL || projection == NULL || !row->value_present
            || row->meta || row->node != member
            || row->id != ast_node_stable_id(member)
            || row->caller != function
            || row->caller_id != ast_node_stable_id(function)
            || !projection->present || projection->member != member
            || projection->member_id != ast_node_stable_id(member)
            || projection->receiver != receiver
            || projection->receiver_id != ast_node_stable_id(receiver)
            || projection->root != root
            || projection->root_id != ast_node_stable_id(root)
            || projection->root_binding_id != path.root_binding_id
            || projection->caller != function
            || projection->caller_id != ast_node_stable_id(function)
            || projection->field_id == 0
            || !type_equals(projection->receiver_type, value_type)
            || !type_equals(projection->field_type, row->value_type)
            || !type_equals(projection->result_type, row->value_type)
            || row->value_type == NULL || row->value_type == TYPE_UNKNOWN)
            return false;
        path.leaf_receiver_type = value_type;
        path.field_ids[path.field_count++] = projection->field_id;
        value_type = row->value_type;
    }
    path.result_type = value_type;
    if (path.field_count != member_count)
        return false;
    if (function_out != NULL) *function_out = function;
    *path_out = path;
    return true;
}

bool
collection_published_parameter_member_path(
    const ASTNode *member_access, SemanticContext *ctx,
    ASTNode **function_out, size_t *formal_out, ParamMode *mode_out,
    PgyCollectionMemberPath *path_out)
{
    ASTNode *function = NULL;
    PgyCollectionMemberPath path;
    size_t found = SIZE_MAX;
    ParamMode found_mode = PARAM_MODE_DEFAULT;

    if (function_out != NULL) *function_out = NULL;
    if (formal_out != NULL) *formal_out = SIZE_MAX;
    if (mode_out != NULL) *mode_out = PARAM_MODE_DEFAULT;
    if (path_out != NULL) memset(path_out, 0, sizeof(*path_out));
    if (path_out == NULL
        || !collection_published_typed_member_path_current(
            member_access, ctx, &function, &path)
        || !collection_array_string_type(path.result_type))
        return false;
    for (size_t i = 0; i < ast_func_param_count(function); i++) {
        FuncParam *formal = ast_func_param(function, i);
        if (formal == NULL
            || ast_func_param_stable_id(formal) != path.root_binding_id)
            continue;
        if (found != SIZE_MAX
            || (formal->mode != PARAM_MODE_DEFAULT
                && formal->mode != PARAM_MODE_MUT_REF))
            return false;
        found = i;
        found_mode = formal->mode;
    }
    if (found == SIZE_MAX)
        return false;
    if (function_out != NULL) *function_out = function;
    if (formal_out != NULL) *formal_out = found;
    if (mode_out != NULL) *mode_out = found_mode;
    *path_out = path;
    return true;
}

bool
collection_published_local_member_path(
    const ASTNode *member_access, SemanticContext *ctx,
    ASTNode **function_out, PgyCollectionMemberPath *path_out)
{
    ASTNode *function = NULL;
    PgyCollectionMemberPath path;
    FunctionParamPublicationStore *store = ctx != NULL
        ? ctx->function_param_publications : NULL;
    PublishedNode *definition;
    ASTNode *declaration;

    if (function_out != NULL) *function_out = NULL;
    if (path_out != NULL) memset(path_out, 0, sizeof(*path_out));
    if (store == NULL || path_out == NULL
        || !collection_published_typed_member_path_current(
            member_access, ctx, &function, &path)
        || !collection_array_string_type(path.result_type))
        return false;
    /* This identifies a typed place. The member-requirement owner separately
     * proves its initializer and every replacement before granting cleanup. */
    definition = publication_node_by_id(store, path.root_binding_id);
    declaration = definition != NULL ? (ASTNode *)definition->node : NULL;
    if (declaration == NULL || declaration->type != AST_LET_DECL
        || ast_node_stable_id(declaration) != path.root_binding_id
        || ast_let_is_alias(declaration)
        || ast_let_initializer(declaration) == NULL
        || path.root_type == NULL || path.root_type == TYPE_UNKNOWN
        || !semantic_default_aggregate_value(ctx, path.root_type)
        || type_is_constructed_named(path.root_type, "Array"))
        return false;
    if (function_out != NULL) *function_out = function;
    *path_out = path;
    return true;
}
