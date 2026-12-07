#include "type_checker_expr_member_shared.h"

static bool
generic_bound_field_consider(SemanticContext *ctx, ASTNode *bound,
    const char *field_name, GenericBoundFieldSelection *selection)
{
    Type *bound_type;
    ASTNode *declaration;
    size_t field_count;

    if (bound == NULL)
        return true;
    bound_type = semantic_type_resolution_lookup_metadata_type_ref(ctx, bound);
    if (bound_type == NULL || bound_type == TYPE_UNKNOWN)
        return false;
    declaration = semantic_host_decl_for_type(ctx, bound_type);
    if (declaration == NULL || declaration->type != AST_CLASS_DECL)
        return true;
    field_count = projection_source_field_count(declaration);
    for (size_t i = 0; i < field_count; i++) {
        PgyDeclField field = projection_source_field_at(declaration, i);
        Type *field_type;
        if (field.name == NULL || strcmp(field.name, field_name) != 0)
            continue;
        field_type = semantic_type_resolution_lookup_metadata_type_ref(
            ctx, field.type_ast);
        if (field_type == NULL || field_type == TYPE_UNKNOWN)
            return false;
        if (selection->found) {
            return selection->declaration == declaration
                && selection->field_ordinal == i
                && type_equals(selection->field_type, field_type);
        }
        selection->declaration = declaration;
        selection->bound_type = bound_type;
        selection->field_type = field_type;
        selection->field = field;
        selection->field_ordinal = i;
        selection->field_count = field_count;
        selection->found = true;
    }
    return true;
}

/* A generic value has no concrete layout of its own.  A field read is sound
 * only when the enclosing callable's declared nominal bound owns that exact
 * field.  The bound remains the field authority; this function merely selects
 * its one unambiguous declaration for the generic receiver. */
bool
generic_bound_field_select(SemanticContext *ctx, const ASTNode *caller,
    const Type *receiver_type, const char *field_name,
    GenericBoundFieldSelection *selection)
{
    const char *formal;
    GenericParams *params;
    WhereClause *where;
    int param_index;

    if (selection == NULL)
        return false;
    memset(selection, 0, sizeof(*selection));
    if (ctx == NULL || caller == NULL || caller->type != AST_FUNC_DECL
        || receiver_type == NULL || receiver_type->kind != TYPE_KIND_GENERIC
        || field_name == NULL)
        return false;
    formal = type_generic_param_name(receiver_type);
    params = ast_func_generic_params((ASTNode *)caller);
    param_index = find_generic_param_index(params, formal);
    if (formal == NULL || param_index < 0)
        return false;

    where = ast_func_where_clause((ASTNode *)caller);
    if (where == NULL)
        return true;
    for (size_t ci = 0; ci < where->count; ci++) {
        TypeConstraint *constraint = where->constraints[ci];
        if (constraint == NULL || constraint->type_param == NULL
            || strcmp(constraint->type_param, formal) != 0)
            continue;
        for (size_t bi = 0; bi < constraint->bound_count; bi++) {
            if (!generic_bound_field_consider(ctx, constraint->bounds[bi],
                    field_name, selection))
                return false;
        }
    }
    return true;
}

/* This receipt identifies a typed projection path. It says nothing about
 * whether the root's storage is local, independent, or safe to retain. */
void
semantic_param_publication_projection_destroy(PublishedNode *row)
{
    if (row == NULL) return;
    /* A projection is only ever written whole with `present` set, into a
     * row that starts zeroed, so an absent one owns nothing and is already
     * cleared. Most retired values carry none. */
    if (!row->projection.present && row->projection.name == NULL &&
        row->projection.index_name == NULL &&
        row->projection.field_type_name == NULL &&
        row->projection.declaration_name == NULL &&
        row->projection.root_name == NULL)
        return;
    free(row->projection.name);
    free(row->projection.index_name);
    free(row->projection.field_type_name);
    free(row->projection.declaration_name);
    free(row->projection.root_name);
    memset(&row->projection, 0, sizeof(row->projection));
}

static ASTNode *
projection_identifier_root(SemanticContext *ctx, ASTNode *value)
{
    FunctionParamPublicationStore *store = ctx != NULL ? ctx->function_param_publications : NULL;
    if (store == NULL) return NULL;
    for (size_t depth = 0; value != NULL && depth <= store->node_count; depth++) {
        if (value->type == AST_IDENTIFIER)
            return ast_identifier_binding_syntax_id(value) != 0 ? value : NULL;
        value = value->type == AST_MEMBER_ACCESS ? ast_member_object(value) :
            value->type == AST_ARRAY_ACCESS ? ast_array_access_array(value) : NULL;
    }
    return NULL;
}

void
semantic_param_publication_projection_record_identifier(SemanticContext *ctx,
    ASTNode *value)
{
    if (ctx == NULL || ctx->has_error || value == NULL || value->type != AST_IDENTIFIER ||
        !semantic_param_publication_pending(ctx)) return;
    const char *name = ast_identifier_name(value);
    uint32_t binding = ast_identifier_binding_syntax_id(value);
    PublishedNode *row = publication_node(ctx->function_param_publications, value, false);
    if (row == NULL || name == NULL || binding == 0 || !row->value_present) return;
    char *copy = pergyra_strdup(name);
    if (copy == NULL) return;
    semantic_param_publication_projection_destroy(row);
    row->projection = (PublishedProjection){.present = true, .root = value,
        .root_id = row->id, .root_binding_id = binding,
        .result_type = row->value_type, .name = copy};
}

void
semantic_param_publication_projection_record_array(SemanticContext *ctx,
    ASTNode *value, ASTNode *receiver, ASTNode *index, const Type *receiver_type,
    const Type *index_type, const Type *result_type)
{
    if (!semantic_param_publication_pending(ctx) || ctx->has_error ||
        value == NULL || receiver == NULL || index == NULL ||
        (index->type != AST_IDENTIFIER && index->type != AST_NUMBER &&
         index->type != AST_BINARY && index->type != AST_UNARY &&
         index->type != AST_ARRAY_ACCESS)) return;
    ASTNode *root = projection_identifier_root(ctx, receiver);
    if (root == NULL || ast_node_stable_id(index) == 0 ||
        !type_equals(index_type, TYPE_INT) || result_type == TYPE_UNKNOWN) return;
    PublishedProjection receipt = {.present = true, .receiver = receiver,
        .receiver_id = ast_node_stable_id(receiver), .index = index,
        .index_id = ast_node_stable_id(index), .root = root,
        .root_id = ast_node_stable_id(root),
        .root_binding_id = ast_identifier_binding_syntax_id(root),
        .receiver_type = receiver_type, .index_type = index_type,
        .index_shape = index->type,
        .result_type = result_type};
    if (receipt.receiver_id == 0 || receipt.root_id == 0) return;
    if (index->type == AST_IDENTIFIER) {
        const char *name = ast_identifier_name(index);
        if (name == NULL || ast_identifier_binding_syntax_id(index) == 0) return;
        receipt.index_name = pergyra_strdup(name);
        if (receipt.index_name == NULL) return;
    } else {
        receipt.index_number = ast_number_value(index);
        receipt.index_long = ast_number_exact_long_value(index);
        receipt.index_flags = (unsigned)(ast_number_is_long(index) |
            (ast_number_is_float(index) << 1) | (ast_number_is_duration(index) << 2));
    }
    PublishedNode *row = publication_node(ctx->function_param_publications, value, false);
    if (row == NULL) { free(receipt.index_name); return; }
    semantic_param_publication_projection_destroy(row);
    row->projection = receipt;
}

void
projection_record_member(SemanticContext *ctx, ASTNode *value,
    ASTNode *receiver, const Type *receiver_type, ASTNode *declaration,
    size_t ordinal, size_t count, PgyDeclField field,
    const Type *field_type, const Type *result_type)
{
    if (!semantic_param_publication_pending(ctx) || ctx->has_error ||
        declaration == NULL || declaration->type != AST_CLASS_DECL ||
        field.name == NULL || field.type_ast == NULL || field.type_ast->type != AST_TYPE ||
        field.declaration_syntax_id == 0 || result_type == TYPE_UNKNOWN ||
        field_type == TYPE_UNKNOWN || !type_equals(field_type, result_type)) return;
    const char *type_name = ast_type_name(field.type_ast);
    if (type_name == NULL) return;
    ASTNode *root = projection_identifier_root(ctx, receiver);
    if (root == NULL) return;
    PublishedProjection receipt = {.present = true, .member = value,
        .member_id = ast_node_stable_id(value), .receiver = receiver,
        .receiver_id = ast_node_stable_id(receiver), .declaration = declaration,
        .declaration_id = ast_node_stable_id(declaration),
        .field_id = field.declaration_syntax_id, .field_type_node = field.type_ast,
        .field_type_id = ast_node_stable_id(field.type_ast),
        .root = root, .root_id = ast_node_stable_id(root),
        .root_binding_id = ast_identifier_binding_syntax_id(root),
        .field_ordinal = ordinal, .field_count = count,
        .declaration_flavor = nominal_flavor_from_decl(declaration),
        .declaration_struct = ast_class_is_struct(declaration),
        .field_is_string = field_type == TYPE_STRING,
        .receiver_type = receiver_type, .field_type = field_type,
        .result_type = result_type, .access = field.access,
        .explicit_access = field.has_explicit_access,
        .mutable_field = field.is_mutable, .vessel_field = field.is_vessel_field,
        .default_field = field.has_default};
    if (receipt.member_id == 0 || receipt.receiver_id == 0 || receipt.declaration_id == 0 ||
        receipt.field_type_id == 0 || receipt.root_id == 0) return;
    receipt.name = pergyra_strdup(field.name);
    receipt.field_type_name = pergyra_strdup(type_name);
    if (receipt.field_is_string && ast_class_name(declaration) != NULL)
        receipt.declaration_name = pergyra_strdup(ast_class_name(declaration));
    if (receipt.field_is_string && ast_identifier_name(root) != NULL)
        receipt.root_name = pergyra_strdup(ast_identifier_name(root));
    if (receipt.name == NULL || receipt.field_type_name == NULL ||
        (receipt.field_is_string && (receipt.declaration_name == NULL ||
         receipt.root_name == NULL))) {
        free(receipt.name); free(receipt.field_type_name);
        free(receipt.declaration_name); free(receipt.root_name);
        return;
    }
    PublishedNode *row = publication_node(ctx->function_param_publications, value, false);
    if (row == NULL) {
        free(receipt.name); free(receipt.field_type_name);
        free(receipt.declaration_name); free(receipt.root_name);
        return;
    }
    receipt.caller = callable_capability_current_declaration(ctx);
    receipt.caller_id = ast_node_stable_id(receipt.caller);
    semantic_param_publication_projection_destroy(row);
    row->projection = receipt;
}

bool
semantic_param_publication_projection_root_current(const SemanticContext *ctx,
    const ASTNode *value, ASTNode **caller_out, ASTNode **root_out)
{
    if (caller_out != NULL) *caller_out = NULL;
    if (root_out != NULL) *root_out = NULL;
    /* A prior diagnostic does not retire sealed projection identities. */
    if (ctx == NULL || value == NULL ||
        !semantic_param_publication_inputs_ready(ctx)) return false;
    const FunctionParamPublicationStore *store = ctx->function_param_publications;
    const ASTNode *cursor = value, *caller = NULL, *root = NULL;
    for (size_t depth = 0; depth <= store->node_count; depth++) {
        PublishedNode *row = publication_current_value(ctx, cursor);
        if (row == NULL || row->meta || !row->projection.present ||
            row->projection.result_type != row->value_type ||
            row->caller == NULL || row->caller->type != AST_FUNC_DECL ||
            row->caller_id == 0 || row->caller_id != ast_node_stable_id(row->caller)) return false;
        if (caller == NULL) caller = row->caller;
        if (caller != row->caller) return false;
        const PublishedProjection *p = &row->projection;
        if (p->root == NULL || p->root_id == 0 ||
            p->root_id != ast_node_stable_id(p->root) ||
            p->root_binding_id == 0 ||
            p->root_binding_id != ast_identifier_binding_syntax_id(p->root)) return false;
        if (root == NULL) root = p->root;
        if (root != p->root) return false;
        if (cursor->type == AST_IDENTIFIER) {
            const char *name = ast_identifier_name(cursor);
            if (cursor != root || p->root_id != row->id ||
                p->root_binding_id != row->binding_id ||
                name == NULL || p->name == NULL || strcmp(name, p->name) != 0 ||
                !publication_routine_header_current(ctx, caller)) return false;
            if (caller_out != NULL) *caller_out = (ASTNode *)caller;
            if (root_out != NULL) *root_out = (ASTNode *)root;
            return true;
        }
        if (cursor->type != AST_MEMBER_ACCESS && cursor->type != AST_ARRAY_ACCESS)
            return false;
        const ASTNode *receiver = cursor->type == AST_MEMBER_ACCESS ?
            ast_member_object(cursor) : ast_array_access_array(cursor);
        PublishedNode *receiver_row = publication_current_value(ctx, receiver);
        if (receiver == NULL || receiver != p->receiver ||
            p->receiver_id == 0 || p->receiver_id != ast_node_stable_id(receiver) ||
            receiver_row == NULL || receiver_row->value_type != p->receiver_type)
            return false;
        if (cursor->type == AST_ARRAY_ACCESS) {
            const ASTNode *index = ast_array_access_index(cursor);
            PublishedNode *index_row = publication_current_value(ctx, index);
            if (index == NULL || index != p->index || index->type != p->index_shape ||
                p->index_id == 0 ||
                p->index_id != ast_node_stable_id(index) || index_row == NULL ||
                index_row->caller != caller ||
                index_row->caller_id != ast_node_stable_id(caller) ||
                index_row->value_type != p->index_type ||
                !type_equals(p->index_type, TYPE_INT) ||
                !(type_is_constructed_named(p->receiver_type, "Array") ||
                  type_is_constructed_named(p->receiver_type, "Slice")) ||
                !type_equals(type_get_constructed_arg(p->receiver_type, 0),
                    p->result_type)) return false;
            if (index->type == AST_IDENTIFIER) {
                const char *name = ast_identifier_name(index);
                if (p->index_name == NULL || name == NULL ||
                    strcmp(name, p->index_name) != 0 ||
                    ast_identifier_binding_syntax_id(index) == 0) return false;
            } else if (index->type == AST_NUMBER) {
                unsigned flags = (unsigned)(ast_number_is_long(index) |
                    (ast_number_is_float(index) << 1) |
                    (ast_number_is_duration(index) << 2));
                if (p->index_name != NULL || p->index_number != ast_number_value(index) ||
                    p->index_long != ast_number_exact_long_value(index) ||
                    p->index_flags != flags) return false;
            } else if ((index->type != AST_BINARY && index->type != AST_UNARY &&
                        index->type != AST_ARRAY_ACCESS) || p->index_name != NULL ||
                       !function_param_flow_typed_expression_children_current(
                           (SemanticContext *)ctx, (ASTNode *)caller, index)) return false;
        } else {
            const char *name = ast_member_name(cursor);
            bool receiver_declaration_current =
                semantic_host_decl_for_type((SemanticContext *)ctx,
                    p->receiver_type) == p->declaration;
            if (!receiver_declaration_current) {
                GenericBoundFieldSelection selection;
                receiver_declaration_current =
                    generic_bound_field_select((SemanticContext *)ctx,
                        caller, p->receiver_type, name, &selection)
                    && selection.found
                    && selection.declaration == p->declaration
                    && selection.field_ordinal == p->field_ordinal
                    && type_equals(selection.field_type, p->field_type);
            }
            if (p->index != NULL || !type_equals(p->field_type, p->result_type) ||
                p->declaration == NULL ||
                p->declaration->type != AST_CLASS_DECL ||
                p->declaration_id == 0 ||
                p->declaration_id != ast_node_stable_id(p->declaration) ||
                !receiver_declaration_current ||
                p->field_count != projection_source_field_count((ASTNode *)p->declaration) ||
                p->field_ordinal >= p->field_count || name == NULL ||
                p->name == NULL || strcmp(name, p->name) != 0 ||
                p->field_type_name == NULL || p->field_type_node == NULL ||
                p->field_type_node->type != AST_TYPE ||
                ast_type_name(p->field_type_node) == NULL ||
                strcmp(ast_type_name(p->field_type_node), p->field_type_name) != 0)
                return false;
            PgyDeclField field = projection_source_field_at(
                (ASTNode *)p->declaration, p->field_ordinal);
            if (field.name == NULL || strcmp(field.name, p->name) != 0 ||
                field.declaration_syntax_id == 0 ||
                field.declaration_syntax_id != p->field_id ||
                field.type_ast != p->field_type_node ||
                p->field_type_id == 0 ||
                p->field_type_id != ast_node_stable_id(field.type_ast) ||
                field.access != p->access ||
                field.has_explicit_access != p->explicit_access ||
                field.is_mutable != p->mutable_field ||
                field.is_vessel_field != p->vessel_field ||
                field.has_default != p->default_field ||
                semantic_type_resolution_lookup_metadata_type_ref(
                    (SemanticContext *)ctx, field.type_ast) != p->field_type)
                return false;
        }
        cursor = receiver;
    }
    return false;
}

bool semantic_param_publication_member_projection_syntax_current(const ASTNode *value,
    const ASTNode *caller, const PublishedProjection *p)
{
    if (value == NULL || value->type != AST_MEMBER_ACCESS ||
        caller == NULL || caller->type != AST_FUNC_DECL || p == NULL ||
        !p->present || p->member != value || p->member_id == 0 ||
        p->member_id != ast_node_stable_id(value) || p->caller != caller ||
        p->caller_id == 0 || p->caller_id != ast_node_stable_id(caller) ||
        p->index != NULL || p->root == NULL || p->root->type != AST_IDENTIFIER ||
        p->receiver != p->root || p->receiver != ast_member_object(value) ||
        p->receiver_id == 0 || p->receiver_id != ast_node_stable_id(p->receiver) ||
        p->root_id == 0 || p->root_id != ast_node_stable_id(p->root) ||
        p->root_binding_id == 0 ||
        p->root_binding_id != ast_identifier_binding_syntax_id(p->root) ||
        p->root_name == NULL || ast_identifier_name(p->root) == NULL ||
        strcmp(p->root_name, ast_identifier_name(p->root)) != 0 ||
        p->declaration == NULL || p->declaration->type != AST_CLASS_DECL ||
        p->declaration_id == 0 ||
        p->declaration_id != ast_node_stable_id(p->declaration) ||
        p->declaration_flavor != nominal_flavor_from_decl(p->declaration) ||
        p->declaration_struct != ast_class_is_struct(p->declaration) ||
        p->declaration_name == NULL || ast_class_name(p->declaration) == NULL ||
        strcmp(p->declaration_name, ast_class_name(p->declaration)) != 0 ||
        ast_generic_param_count(ast_class_generic_params(p->declaration)) != 0 ||
        ast_class_field_destructure_count(p->declaration) != 0 ||
        p->field_count != projection_source_field_count((ASTNode *)p->declaration) ||
        p->field_ordinal >= p->field_count || !p->field_is_string ||
        p->field_type != TYPE_STRING || p->result_type != TYPE_STRING ||
        p->name == NULL || ast_member_name(value) == NULL ||
        strcmp(p->name, ast_member_name(value)) != 0 ||
        p->field_type_node == NULL || p->field_type_node->type != AST_TYPE ||
        p->field_type_id == 0 ||
        p->field_type_id != ast_node_stable_id(p->field_type_node) ||
        p->field_type_name == NULL || ast_type_name(p->field_type_node) == NULL ||
        strcmp(p->field_type_name, ast_type_name(p->field_type_node)) != 0)
        return false;
    GenericParams *generics = ast_type_generic_args(p->field_type_node);
    if (generics != NULL && generics->count != 0) return false;
    PgyDeclField field = projection_source_field_at(
        (ASTNode *)p->declaration, p->field_ordinal);
    return field.name != NULL && strcmp(field.name, p->name) == 0 &&
        field.declaration_syntax_id != 0 &&
        field.declaration_syntax_id == p->field_id &&
        field.type_ast == p->field_type_node &&
        field.access == p->access &&
        field.has_explicit_access == p->explicit_access &&
        field.is_mutable == p->mutable_field &&
        field.is_vessel_field == p->vessel_field &&
        field.has_default == p->default_field;
}
