#include "collection_owned_element_requirement_owner_shared.h"

bool
collection_owned_requirement_failure(
    SemanticContext *ctx, ASTNode *site, const char *detail)
{
    if (ctx != NULL)
        semantic_error(ctx, site,
            "Owned String-element entry requirements failed closed: %s",
            detail);
    return false;
}

bool
collection_owned_is_string_array(const Type *type)
{
    Type *inner;
    if (!type_is_constructed_named(type, "Array"))
        return false;
    inner = type_get_constructed_arg(type, 0);
    return inner != NULL && type_equals(inner, TYPE_STRING);
}

void *
collection_owned_requirement_rows_reserve(
    void *rows, size_t *capacity, size_t needed, size_t row_size)
{
    size_t next;
    void *grown;
    if (needed <= *capacity)
        return rows;
    next = *capacity == 0 ? 8 : *capacity;
    while (next < needed) {
        if (next > SIZE_MAX / 2)
            return NULL;
        next *= 2;
    }
    if (next > SIZE_MAX / row_size)
        return NULL;
    grown = realloc(rows, next * row_size);
    if (grown == NULL)
        return NULL;
    *capacity = next;
    return grown;
}

bool
collection_owned_requirement_parameter_row(
    CollectionOwnedElementRequirementStore *store,
    uint32_t function_id, uint32_t parameter_id, size_t *row_out)
{
    OwnedElementParameter *grown;
    if (function_id == 0 || parameter_id == 0)
        return false;
    for (size_t i = 0; i < store->parameter_count; i++) {
        if (store->parameters[i].function_id == function_id
            && store->parameters[i].parameter_id == parameter_id) {
            *row_out = i;
            return true;
        }
    }
    if (store->parameter_count == SIZE_MAX)
        return false;
    grown = collection_owned_requirement_rows_reserve(store->parameters,
        &store->parameter_capacity, store->parameter_count + 1,
        sizeof(*store->parameters));
    if (grown == NULL)
        return false;
    store->parameters = grown;
    *row_out = store->parameter_count++;
    store->parameters[*row_out] = (OwnedElementParameter){
        .function_id = function_id,
        .parameter_id = parameter_id};
    return true;
}

bool
collection_owned_requirement_bind_parameter_identity(
    CollectionOwnedElementRequirementStore *store, size_t row,
    ASTNode *function, FuncParam *parameter, size_t formal_ordinal)
{
    if (store == NULL || row >= store->parameter_count
        || function == NULL || function->type != AST_FUNC_DECL
        || parameter == NULL
        || formal_ordinal >= ast_func_param_count(function)
        || ast_func_param(function, formal_ordinal) != parameter
        || ast_node_stable_id(function) == 0
        || ast_node_stable_id(function) != store->parameters[row].function_id
        || ast_func_param_stable_id(parameter) == 0
        || ast_func_param_stable_id(parameter)
            != store->parameters[row].parameter_id)
        return false;
    OwnedElementParameter *owned = &store->parameters[row];
    if (owned->identity_present)
        return owned->function == function
            && owned->parameter == parameter
            && owned->formal_ordinal == formal_ordinal
            && owned->parameter_mode == parameter->mode;
    owned->function = function;
    owned->parameter = parameter;
    owned->formal_ordinal = formal_ordinal;
    owned->parameter_mode = parameter->mode;
    owned->identity_present = true;
    return true;
}

FuncParam *
formal_for_binding(ASTNode *function, uint32_t binding_id, ParamMode mode)
{
    if (function == NULL || function->type != AST_FUNC_DECL
        || binding_id == 0)
        return NULL;
    for (size_t i = 0; i < ast_func_param_count(function); i++) {
        FuncParam *parameter = ast_func_param(function, i);
        if (parameter != NULL && parameter->mode == mode
            && ast_func_param_stable_id(parameter) == binding_id)
            return parameter;
    }
    return NULL;
}

bool
semantic_collection_owned_element_parameter_carrier_current(
    ASTNode *value, ASTNode *function_decl, SemanticContext *ctx,
    size_t *formal_index_out, ParamMode *formal_mode_out,
    bool *parameter_carrier_out)
{
    if (formal_index_out != NULL) *formal_index_out = SIZE_MAX;
    if (formal_mode_out != NULL) *formal_mode_out = PARAM_MODE_DEFAULT;
    if (parameter_carrier_out != NULL) *parameter_carrier_out = false;
    if (value == NULL || value->type != AST_IDENTIFIER || ctx == NULL
        || function_decl == NULL || function_decl->type != AST_FUNC_DECL)
        return false;

    FunctionParamPublicationStore *publication =
        ctx->function_param_publications;
    ASTNode *cursor = value;
    size_t limit = publication != NULL ? publication->node_count : 0;
    for (size_t depth = 0; depth <= limit; depth++) {
        const char *name = ast_identifier_name(cursor);
        Symbol *binding = name != NULL ? scope_lookup(ctx->scope, name) : NULL;
        uint32_t binding_id = ast_identifier_binding_syntax_id(cursor);
        if (binding == NULL || binding_id == 0
            || binding->decl_syntax_id != binding_id
            || !collection_owned_is_string_array(binding->type))
            return false;

        size_t matched = SIZE_MAX;
        for (size_t i = 0; i < ast_func_param_count(function_decl); i++) {
            FuncParam *formal = ast_func_param(function_decl, i);
            if (formal == NULL
                || ast_func_param_stable_id(formal) != binding_id)
                continue;
            if (matched != SIZE_MAX)
                return false;
            matched = i;
        }
        if (matched != SIZE_MAX) {
            FuncParam *formal = ast_func_param(function_decl, matched);
            if (parameter_carrier_out != NULL)
                *parameter_carrier_out = true;
            if (!binding->is_parameter || binding->is_consumed
                || formal == NULL || binding->param_mode != formal->mode
                || (formal->mode != PARAM_MODE_DEFAULT
                    && formal->mode != PARAM_MODE_OWN
                    && formal->mode != PARAM_MODE_MUT_REF))
                return false;
            if (formal_index_out != NULL) *formal_index_out = matched;
            if (formal_mode_out != NULL) *formal_mode_out = formal->mode;
            return true;
        }

        if (publication == NULL || !semantic_param_publication_pending(ctx)
            || binding->is_parameter || binding->is_host_field
            || binding->is_consumed)
            return false;
        PublishedNode *definition = publication_node_by_id(
            publication, binding_id);
        ASTNode *declaration = definition != NULL
            ? (ASTNode *)definition->node : NULL;
        ASTNode *initializer = declaration != NULL
            && declaration->type == AST_LET_DECL
            ? ast_let_initializer(declaration) : NULL;
        PublishedNode *value_row = publication_node(
            publication, cursor, false);
        PublishedNode *initializer_row = initializer != NULL
            ? publication_node(publication, initializer, false) : NULL;
        uint32_t function_id = ast_node_stable_id(function_decl);
        if (declaration == NULL
            || ast_node_stable_id(declaration) != binding_id
            || ast_let_is_alias(declaration)
            || initializer == NULL || initializer->type != AST_IDENTIFIER
            || value_row == NULL || value_row->node != cursor
            || value_row->id != ast_node_stable_id(cursor)
            || !value_row->value_present || value_row->meta
            || value_row->binding_id != binding_id
            || value_row->caller != function_decl
            || value_row->caller_id != function_id
            || !type_equals(value_row->value_type, binding->type)
            || initializer_row == NULL
            || initializer_row->node != initializer
            || initializer_row->id != ast_node_stable_id(initializer)
            || !initializer_row->value_present || initializer_row->meta
            || initializer_row->binding_id == 0
            || initializer_row->binding_id
                != ast_identifier_binding_syntax_id(initializer)
            || initializer_row->caller != function_decl
            || initializer_row->caller_id != function_id
            || !type_equals(initializer_row->value_type, binding->type)
            /* The indexed-storage owner joins actual replacements. Permission
             * to replace (`var`) does not invalidate an unchanged descriptor;
             * an unknown or different generation cannot follow its birth. */
            || !initializer_row->indexed_array_source_present
            || initializer_row->indexed_array_source_id == 0
            || initializer_row->indexed_array_source_id == UINT32_MAX
            || binding->collection_storage_source_syntax_id
                != initializer_row->indexed_array_source_id)
            return false;
        cursor = initializer;
    }
    return false;
}

FuncParam *
own_formal_for_binding(ASTNode *function, uint32_t binding_id)
{
    return formal_for_binding(function, binding_id, PARAM_MODE_OWN);
}

void
semantic_collection_owned_element_requirements_destroy(
    CollectionOwnedElementRequirementStore *store)
{
    if (store == NULL)
        return;
    free(store->parameters);
    free(store->edges);
    free(store->actuals);
    free(store->member_reads);
    free(store->member_pushes);
    free(store->aggregate_actuals);
    free(store->aggregate_returns);
    free(store->aggregate_requirement_memos);
    free(store->aggregate_assignment_rows);
    free(store->aggregate_assignment_buckets);
    free(store->aggregate_return_next_plus_one);
    free(store->aggregate_return_buckets);
    free(store->aggregate_actual_next_plus_one);
    free(store->aggregate_actual_buckets);
    free(store->aggregate_proof_memos);
    free(store->aggregate_proof_memo_buckets);
    free(store);
}

bool
collection_owned_require_prior_member_reads(
    CollectionOwnedElementRequirementStore *store,
    uint32_t source_function_id, uint32_t source_formal_id,
    const ASTNode *member_source, uint32_t member_source_id,
    uint32_t root_binding_id, uint32_t leaf_field_id,
    uint64_t source_birth_serial, const uint32_t *field_ids,
    size_t field_count)
{
    if (store == NULL || source_function_id == 0 || source_formal_id == 0
        || member_source == NULL || member_source_id == 0
        || ast_node_stable_id(member_source) != member_source_id
        || root_binding_id == 0 || leaf_field_id == 0
        || source_birth_serial == 0 || field_ids == NULL
        || field_count == 0
        || field_count > PGY_COLLECTION_MEMBER_PATH_LIMIT)
        return false;
    for (size_t i = 0; i < store->member_read_count; i++) {
        OwnedElementMemberRead *read = &store->member_reads[i];
        if (read->source_function_id != source_function_id
            || read->source_formal_id != source_formal_id
            || read->member_source != member_source
            || read->member_source_id != member_source_id
            || read->root_binding_id != root_binding_id
            || read->leaf_field_id != leaf_field_id
            || read->source_birth_serial != source_birth_serial
            || read->field_count != field_count
            || memcmp(read->field_ids, field_ids,
                field_count * sizeof(*field_ids)) != 0)
            continue;
        read->required = true;
    }
    return true;
}
