#include "collection_member_path_owner_shared.h"

bool
collection_current_parameter_member_path(
    const ASTNode *member_access, SemanticContext *ctx,
    size_t *formal_out, ParamMode *mode_out,
    PgyCollectionMemberPath *path_out)
{
    ASTNode *function = ctx != NULL ? ctx->current_function_decl : NULL;
    PgyCollectionMemberPath path;
    Symbol *root;
    size_t formal = SIZE_MAX;
    ParamMode mode = PARAM_MODE_DEFAULT;

    if (formal_out != NULL) *formal_out = SIZE_MAX;
    if (mode_out != NULL) *mode_out = PARAM_MODE_DEFAULT;
    if (path_out != NULL) memset(path_out, 0, sizeof(*path_out));
    if (ctx == NULL || function == NULL || function->type != AST_FUNC_DECL
        || path_out == NULL || !semantic_param_publication_pending(ctx)
        || !collection_pending_member_path_current(
            ctx, function, member_access, &path)
        || path.root == NULL || path.root->type != AST_IDENTIFIER
        || path.root_binding_id == 0 || path.field_count == 0
        || !collection_array_string_type(path.result_type))
        return false;
    root = collection_member_binding_by_id(ctx, path.root_binding_id);
    if (root == NULL || !root->is_parameter || root->is_host_field
        || root->is_consumed)
        return false;
    for (size_t i = 0; i < ast_func_param_count(function); i++) {
        FuncParam *candidate = ast_func_param(function, i);
        if (candidate == NULL
            || ast_func_param_stable_id(candidate) != path.root_binding_id)
            continue;
        if (formal != SIZE_MAX
            || (candidate->mode != PARAM_MODE_DEFAULT
                && candidate->mode != PARAM_MODE_MUT_REF))
            return false;
        formal = i;
        mode = candidate->mode;
    }
    if (formal == SIZE_MAX || root->param_mode != mode)
        return false;
    if (formal_out != NULL) *formal_out = formal;
    if (mode_out != NULL) *mode_out = mode;
    *path_out = path;
    return true;
}

bool
collection_current_local_member_path(
    const ASTNode *member_access, SemanticContext *ctx,
    PgyCollectionMemberPath *path_out)
{
    ASTNode *function = ctx != NULL ? ctx->current_function_decl : NULL;
    PgyCollectionMemberPath path;
    Symbol *root;
    FunctionParamPublicationStore *store = ctx != NULL
        ? ctx->function_param_publications : NULL;
    PublishedNode *definition;
    ASTNode *declaration;

    if (path_out != NULL) memset(path_out, 0, sizeof(*path_out));
    if (ctx == NULL || function == NULL || function->type != AST_FUNC_DECL
        || store == NULL || path_out == NULL
        || !semantic_param_publication_pending(ctx)
        || !collection_pending_member_path_current(
            ctx, function, member_access, &path)
        || path.root == NULL || path.root->type != AST_IDENTIFIER
        || path.root_binding_id == 0 || path.field_count == 0
        || !collection_array_string_type(path.result_type))
        return false;
    root = collection_member_binding_by_id(ctx, path.root_binding_id);
    definition = publication_node_by_id(store, path.root_binding_id);
    declaration = definition != NULL ? (ASTNode *)definition->node : NULL;
    if (root == NULL || root->is_parameter || root->is_host_field
        || root->is_consumed
        || !semantic_default_aggregate_value(ctx, root->type)
        || type_is_constructed_named(root->type, "Array")
        || declaration == NULL || declaration->type != AST_LET_DECL
        || ast_node_stable_id(declaration) != path.root_binding_id
        || ast_let_is_alias(declaration)
        || ast_let_initializer(declaration) == NULL
        || !type_equals(root->type, path.root_type))
        return false;
    *path_out = path;
    return true;
}

static bool
collection_member_move_parameter_path(
    const PgyCollectionOwnershipFact *fact, const Symbol *binding,
    SemanticContext *ctx, size_t *formal_out, ParamMode *mode_out,
    uint32_t *field_ids_out, size_t *field_count_out,
    bool allow_pending_call)
{
    if (formal_out != NULL) *formal_out = SIZE_MAX;
    if (mode_out != NULL) *mode_out = PARAM_MODE_DEFAULT;
    if (field_count_out != NULL) *field_count_out = 0;
    ASTNode *function = ctx != NULL ? ctx->current_function_decl : NULL;
    PgyCollectionMemberPath path;
    bool traced_path = ctx != NULL && fact != NULL && function != NULL
        && fact->member_move_source != NULL
        && collection_member_move_path_identity(
            fact->member_move_source, ctx, &path);
    if (ctx == NULL || fact == NULL || binding == NULL
        || field_ids_out == NULL || field_count_out == NULL
        || function == NULL || function->type != AST_FUNC_DECL
        || !semantic_param_publication_pending(ctx)
        || fact->function_syntax_id != ast_node_stable_id(function)
        || fact->origin != PGY_COLLECTION_ORIGIN_MEMBER_MOVE
        || fact->disposition != PGY_COLLECTION_DISPOSITION_LIVE
        || !fact->member_move_elements_current
        || fact->binding_syntax_id == 0
        || binding->decl_syntax_id != fact->binding_syntax_id
        || binding->is_parameter || binding->is_host_field
        || binding->is_consumed
        || (!allow_pending_call
            && semantic_array_storage_has_pending(binding))
        || fact->member_move_source == NULL
        || fact->member_move_source_id == 0
        || fact->member_move_source_id
            != ast_node_stable_id(fact->member_move_source)
        || fact->source_birth_serial == 0
        || !traced_path
        || path.root_binding_id != fact->source_binding_syntax_id
        || path.field_count == 0
        || path.field_ids[path.field_count - 1]
            != fact->origin_syntax_id)
        return false;
    Symbol *immediate = collection_member_binding_by_id(
        ctx, path.root_binding_id);
    if (immediate == NULL || immediate->is_consumed
        || immediate->birth_serial != fact->source_birth_serial)
        return false;
    memcpy(field_ids_out, path.field_ids,
        path.field_count * sizeof(*field_ids_out));
    *field_count_out = path.field_count;
    uint32_t root_binding_id = path.root_binding_id;
    FunctionParamPublicationStore *store = ctx->function_param_publications;
    for (size_t depth = 0; depth <= store->node_count; depth++) {
        size_t found = SIZE_MAX;
        ParamMode found_mode = PARAM_MODE_DEFAULT;
        for (size_t i = 0; i < ast_func_param_count(function); i++) {
            FuncParam *formal = ast_func_param(function, i);
            if (formal == NULL
                || ast_func_param_stable_id(formal) != root_binding_id)
                continue;
            if (found != SIZE_MAX
                || (formal->mode != PARAM_MODE_DEFAULT
                    && formal->mode != PARAM_MODE_MUT_REF))
                return false;
            found = i;
            found_mode = formal->mode;
        }
        if (found != SIZE_MAX) {
            Symbol *root = collection_member_binding_by_id(
                ctx, root_binding_id);
            if (root == NULL || !root->is_parameter || root->is_consumed
                || root->param_mode != found_mode)
                return false;
            if (formal_out != NULL) *formal_out = found;
            if (mode_out != NULL) *mode_out = found_mode;
            return true;
        }
        Symbol *local = collection_member_binding_by_id(
            ctx, root_binding_id);
        PublishedNode *definition = publication_node_by_id(
            store, root_binding_id);
        ASTNode *declaration = definition != NULL
            ? (ASTNode *)definition->node : NULL;
        ASTNode *initializer = declaration != NULL
            && declaration->type == AST_LET_DECL
            ? ast_let_initializer(declaration) : NULL;
        PublishedNode *initializer_row = NULL;
        bool initializer_current = initializer != NULL
            && collection_pending_value_current(
                ctx, function, initializer, &initializer_row);
        if (local == NULL || local->is_parameter || local->is_host_field
            || local->is_mut_binding || declaration == NULL
            || ast_node_stable_id(declaration) != root_binding_id
            || ast_let_is_mutable(declaration) || ast_let_is_alias(declaration)
            || initializer == NULL
            || !initializer_current
            || !type_equals(local->type, initializer_row->value_type)
            || !semantic_default_aggregate_value(ctx, local->type)
            || type_is_constructed_named(local->type, "Array"))
            return false;
        if (initializer->type == AST_IDENTIFIER) {
            root_binding_id = ast_identifier_binding_syntax_id(initializer);
            if (root_binding_id == 0) return false;
            continue;
        }
        PgyCollectionMemberPath prefix;
        bool prefix_current = initializer->type == AST_MEMBER_ACCESS
            && collection_pending_member_path_current(
                ctx, function, initializer, &prefix);
        if (initializer->type != AST_MEMBER_ACCESS
            || !prefix_current
            || prefix.field_count == 0
            || prefix.field_count + *field_count_out
                > PGY_COLLECTION_MEMBER_PATH_LIMIT)
            return false;
        memmove(field_ids_out + prefix.field_count, field_ids_out,
            *field_count_out * sizeof(*field_ids_out));
        memcpy(field_ids_out, prefix.field_ids,
            prefix.field_count * sizeof(*field_ids_out));
        *field_count_out += prefix.field_count;
        root_binding_id = prefix.root_binding_id;
    }
    return false;
}

bool
collection_member_move_current_parameter_path(
    const PgyCollectionOwnershipFact *fact, const Symbol *binding,
    SemanticContext *ctx, size_t *formal_out, ParamMode *mode_out,
    uint32_t *field_ids_out, size_t *field_count_out)
{
    return collection_member_move_parameter_path(
        fact, binding, ctx, formal_out, mode_out,
        field_ids_out, field_count_out, false);
}

bool
collection_member_move_call_entry_parameter_path(
    const PgyCollectionOwnershipFact *fact, const Symbol *binding,
    SemanticContext *ctx, size_t *formal_out, ParamMode *mode_out,
    uint32_t *field_ids_out, size_t *field_count_out)
{
    return collection_member_move_parameter_path(
        fact, binding, ctx, formal_out, mode_out,
        field_ids_out, field_count_out, true);
}

bool
collection_member_move_pending_call_parameter_path(
    const PgyCollectionOwnershipFact *fact, const Symbol *binding,
    SemanticContext *ctx, const ASTNode *call, const ASTNode *callee_decl,
    size_t argument_ordinal, size_t target_formal_ordinal,
    size_t *formal_out, ParamMode *mode_out,
    uint32_t *field_ids_out, size_t *field_count_out,
    size_t *pending_sequence_out)
{
    size_t sequence = SIZE_MAX;
    if (!semantic_array_storage_exact_pending_call_identity(ctx, binding,
            call, callee_decl, argument_ordinal, target_formal_ordinal,
            &sequence)
        || !collection_member_move_parameter_path(
            fact, binding, ctx, formal_out, mode_out,
            field_ids_out, field_count_out, true))
        return false;
    if (pending_sequence_out != NULL)
        *pending_sequence_out = sequence;
    return true;
}

bool
collection_member_move_identity(const ASTNode *member_access,
                                SemanticContext *ctx,
                                uint32_t *root_binding_id_out,
                                uint32_t *field_syntax_id_out)
{
    PgyCollectionMemberPath path;
    if (root_binding_id_out != NULL) *root_binding_id_out = 0;
    if (field_syntax_id_out != NULL) *field_syntax_id_out = 0;
    if (!collection_member_move_path_identity(member_access, ctx, &path))
        return false;
    if (root_binding_id_out != NULL) *root_binding_id_out = path.root_binding_id;
    if (field_syntax_id_out != NULL)
        *field_syntax_id_out = path.field_ids[path.field_count - 1];
    return true;
}

static bool
collection_member_path_prefix(const PgyCollectionMemberPath *prefix,
                              const PgyCollectionMemberPath *path)
{
    if (prefix->root_binding_id != path->root_binding_id
        || prefix->field_count > path->field_count)
        return false;
    for (size_t i = 0; i < prefix->field_count; i++)
        if (prefix->field_ids[i] != path->field_ids[i])
            return false;
    return true;
}

bool
collection_member_move_path_matches_fact(
    const PgyCollectionOwnershipFact *fact, const ASTNode *member_access,
    SemanticContext *ctx, bool overlap)
{
    if (fact == NULL || fact->origin != PGY_COLLECTION_ORIGIN_MEMBER_MOVE
        || fact->member_move_source == NULL || fact->member_move_source_id == 0
        || !collection_member_move_path_matches_source(
            fact->member_move_source, fact->member_move_source_id,
            fact->source_binding_syntax_id, member_access, ctx, overlap))
        return false;
    PgyCollectionMemberPath source;
    return collection_member_move_path_identity(
            fact->member_move_source, ctx, &source)
        && source.field_ids[source.field_count - 1] == fact->origin_syntax_id;
}

bool
collection_member_move_path_matches_source(
    const ASTNode *source_node, uint32_t source_id, uint32_t root_binding_id,
    const ASTNode *member_access, SemanticContext *ctx, bool overlap)
{
    PgyCollectionMemberPath source, candidate;
    if (source_node == NULL || source_id == 0 || root_binding_id == 0
        || ast_node_stable_id(source_node) != source_id
        || !collection_member_move_path_identity(source_node, ctx, &source)
        || !collection_member_move_path_identity(member_access, ctx, &candidate)
        || source.root_binding_id != root_binding_id)
        return false;
    if (overlap)
        return collection_member_path_prefix(&source, &candidate)
            || collection_member_path_prefix(&candidate, &source);
    return source.field_count == candidate.field_count
        && collection_member_path_prefix(&source, &candidate);
}
