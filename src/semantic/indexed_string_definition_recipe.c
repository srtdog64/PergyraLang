#include "indexed_string_definition_recipe_shared.h"

bool definition_id(const ASTNode *node, uint32_t id)
{
    return node != NULL && id != 0 && ast_node_stable_id(node) == id;
}

IndexedStringDefinitionRecipe *definition_for_binding(
    SemanticContext *ctx, uint32_t binding)
{
    FunctionParamPublicationStore *store = ctx == NULL ? NULL : ctx->function_param_publications;
    PublishedNode *row = store == NULL ? NULL : publication_node_by_id(store, binding);
    return row == NULL || row->id != binding ? NULL : row->indexed_string_definition;
}

bool definition_birth_syntax(const IndexedStringDefinitionRecipe *recipe)
{
    return recipe != NULL && definition_id(recipe->declaration, recipe->declaration_id) &&
        recipe->declaration->type == AST_LET_DECL && !ast_let_is_alias(recipe->declaration) &&
        recipe->binding_id == recipe->declaration_id && recipe->binding_name != NULL &&
        ast_let_name(recipe->declaration) != NULL &&
        strcmp(recipe->binding_name, ast_let_name(recipe->declaration)) == 0 &&
        definition_id(recipe->caller, recipe->caller_id) && recipe->caller->type == AST_FUNC_DECL &&
        definition_id(recipe->body, recipe->body_id) && ast_func_body(recipe->caller) == recipe->body &&
        recipe->birth.value == ast_let_initializer(recipe->declaration) &&
        definition_id(recipe->birth.value, recipe->birth.value_id) &&
        recipe->birth.shape == recipe->birth.value->type;
}

bool definition_birth_current(SemanticContext *ctx,
    const IndexedStringDefinitionRecipe *recipe)
{
    if (ctx == NULL || ctx->has_error || !definition_birth_syntax(recipe)) return false;
    PublishedNode *birth = publication_node_by_id(ctx->function_param_publications,
        recipe->binding_id);
    PublishedNode *value = publication_node(ctx->function_param_publications,
        recipe->birth.value, false);
    return birth != NULL && birth->node == recipe->declaration &&
        birth->id == recipe->declaration_id && birth->indexed_string_definition == recipe &&
        value != NULL && value->node == recipe->birth.value &&
        value->id == recipe->birth.value_id && value->caller == recipe->caller &&
        value->caller_id == recipe->caller_id && value->value_present &&
        value->value_shape == recipe->birth.shape && value->string_value &&
        type_equals(value->value_type, TYPE_STRING);
}

bool definition_select(SemanticContext *ctx,
    IndexedStringDefinitionRecipe *recipe)
{
    if (recipe->selected || (recipe->assignment_count == 0 &&
        !recipe->option_unwrap_candidate) || recipe->use_count == 0) return false;
    bool protected_use = false;
    for (size_t i = 0; i < recipe->use_count; i++)
        if (recipe->uses[i].protected_use) protected_use = true;
    if (!protected_use) return false;
    FunctionParamPublicationStore *store = ctx->function_param_publications;
    if (store->indexed_string_definition_count == SIZE_MAX) return false;
    for (size_t i = 0; i < recipe->use_count; i++) {
        const IndexedStringDefinitionUse *use = &recipe->uses[i];
        PublishedNode *row = publication_node(store, use->value, false);
        if (row == NULL || row->node != use->value || row->id != use->value_id ||
            (row->indexed_string_definition_use != NULL &&
             row->indexed_string_definition_use != recipe)) return false;
    }
    for (size_t i = 0; i < recipe->use_count; i++)
        publication_node(store, recipe->uses[i].value, false)->indexed_string_definition_use = recipe;
    recipe->selected = true;
    store->indexed_string_definition_count++;
    return true;
}

IndexedStringDefinitionRecord semantic_indexed_string_definition_record_birth(
    SemanticContext *ctx, const Symbol *binding, const ASTNode *declaration,
    const ASTNode *initializer)
{
    if (ctx == NULL || binding == NULL || declaration == NULL || initializer == NULL ||
        binding->is_parameter || binding->is_host_field ||
        !type_equals(binding->type, TYPE_STRING) || !semantic_param_publication_pending(ctx) ||
        !semantic_param_publication_local_fact_after_borrow_refusals(
            ctx, ctx->diagnostic_count)) return INDEXED_STRING_DEFINITION_NOT_APPLICABLE;
    if (declaration->type != AST_LET_DECL || ast_let_is_alias(declaration))
        return INDEXED_STRING_DEFINITION_NOT_APPLICABLE;
    if (ast_let_initializer(declaration) != initializer || ast_let_name(declaration) == NULL ||
        ctx->current_function_decl == NULL || ast_func_body(ctx->current_function_decl) == NULL ||
        binding->decl_syntax_id == 0 || binding->decl_syntax_id != ast_node_stable_id(declaration) ||
        ast_node_stable_id(initializer) == 0 ||
        ast_node_stable_id(ctx->current_function_decl) == 0 ||
        ast_node_stable_id(ast_func_body(ctx->current_function_decl)) == 0)
        return INDEXED_STRING_DEFINITION_FAILED;
    PublishedNode *row = publication_node(ctx->function_param_publications,
        declaration, true);
    if (row == NULL) return INDEXED_STRING_DEFINITION_FAILED;
    IndexedStringDefinitionRecipe *prior = row->indexed_string_definition;
    if (prior != NULL) return definition_birth_syntax(prior) &&
        prior->declaration == declaration && prior->birth.value == initializer &&
        prior->caller == ctx->current_function_decl ?
        INDEXED_STRING_DEFINITION_RECORDED : INDEXED_STRING_DEFINITION_FAILED;
    IndexedStringDefinitionRecipe *recipe = calloc(1, sizeof(*recipe));
    if (recipe == NULL) return INDEXED_STRING_DEFINITION_FAILED;
    recipe->declaration = declaration;
    recipe->declaration_id = binding->decl_syntax_id;
    recipe->binding_id = binding->decl_syntax_id;
    recipe->caller = ctx->current_function_decl;
    recipe->caller_id = ast_node_stable_id(ctx->current_function_decl);
    recipe->body = ast_func_body(ctx->current_function_decl);
    recipe->body_id = ast_node_stable_id(recipe->body);
    recipe->binding_name = pergyra_strdup(ast_let_name(declaration));
    recipe->birth.value = initializer;
    recipe->birth.value_id = ast_node_stable_id(initializer);
    recipe->birth.binding_id = ast_identifier_binding_syntax_id(initializer);
    recipe->birth.shape = initializer->type;
    if (recipe->binding_name == NULL || !definition_birth_syntax(recipe)) {
        semantic_indexed_string_definition_destroy(recipe);
        return INDEXED_STRING_DEFINITION_FAILED;
    }
    row->indexed_string_definition = recipe;
    return INDEXED_STRING_DEFINITION_RECORDED;
}

IndexedStringDefinitionRecord semantic_indexed_string_definition_record_assignment(
    SemanticContext *ctx, const Symbol *binding, const ASTNode *assignment,
    const ASTNode *rhs)
{
    if (ctx == NULL || binding == NULL || !semantic_param_publication_pending(ctx) ||
        !semantic_param_publication_local_fact_after_borrow_refusals(
            ctx, ctx->diagnostic_count) || !type_equals(binding->type, TYPE_STRING))
        return INDEXED_STRING_DEFINITION_NOT_APPLICABLE;
    IndexedStringDefinitionRecipe *recipe = definition_for_binding(ctx, binding->decl_syntax_id);
    if (recipe == NULL) return INDEXED_STRING_DEFINITION_NOT_APPLICABLE;
    const ASTNode *target = assignment == NULL ? NULL : ast_assignment_target(assignment);
    if (assignment == NULL || assignment->type != AST_ASSIGNMENT ||
        ast_assignment_value(assignment) != rhs || target == NULL ||
        target->type != AST_IDENTIFIER || ast_identifier_binding_syntax_id(target) != recipe->binding_id ||
        ast_node_stable_id(assignment) == 0 ||
        ast_node_stable_id(target) == 0 || ast_node_stable_id(rhs) == 0)
        return INDEXED_STRING_DEFINITION_FAILED;
    for (size_t i = 0; i < recipe->assignment_count; i++) {
        IndexedStringDefinitionAssignment *prior = &recipe->assignments[i];
        if (prior->assignment == assignment || prior->assignment_id == ast_node_stable_id(assignment))
            return prior->assignment == assignment && prior->target == target &&
                prior->rhs.value == rhs && prior->rhs.value_id == ast_node_stable_id(rhs) ?
                INDEXED_STRING_DEFINITION_RECORDED : INDEXED_STRING_DEFINITION_FAILED;
    }
    if (recipe->assignment_count == SIZE_MAX ||
        recipe->assignment_count + 1 > SIZE_MAX / sizeof(*recipe->assignments) ||
        recipe->prepared)
        return INDEXED_STRING_DEFINITION_FAILED;
    size_t count = recipe->assignment_count + 1;
    IndexedStringDefinitionAssignment *rows = realloc(recipe->assignments,
        count * sizeof(*rows));
    if (rows == NULL) return INDEXED_STRING_DEFINITION_FAILED;
    recipe->assignments = rows;
    rows[recipe->assignment_count++] = (IndexedStringDefinitionAssignment){
        .assignment = assignment, .target = target,
        .assignment_id = ast_node_stable_id(assignment), .target_id = ast_node_stable_id(target),
        .binding_id = recipe->binding_id,
        .rhs = {.value = rhs, .value_id = ast_node_stable_id(rhs),
            .binding_id = ast_identifier_binding_syntax_id(rhs), .shape = rhs->type}};
    recipe->assignment_capacity = count;
    return INDEXED_STRING_DEFINITION_RECORDED;
}

IndexedStringDefinitionRecord semantic_indexed_string_definition_record_use(
    SemanticContext *ctx, const ASTNode *value, const ASTNode *sink,
    size_t actual_ordinal)
{
    bool call_sink = sink != NULL && sink->type == AST_CALL;
    bool return_sink = sink != NULL && sink->type == AST_RETURN;
    if (ctx == NULL ||
        !semantic_param_publication_local_fact_after_borrow_refusals(
            ctx, ctx->diagnostic_count) ||
        !semantic_param_publication_pending(ctx) ||
        value == NULL || value->type != AST_IDENTIFIER ||
        (!call_sink && !return_sink))
        return INDEXED_STRING_DEFINITION_NOT_APPLICABLE;
    uint32_t binding = ast_identifier_binding_syntax_id(value);
    IndexedStringDefinitionRecipe *recipe = definition_for_binding(ctx, binding);
    if (recipe == NULL) return INDEXED_STRING_DEFINITION_NOT_APPLICABLE;
    PublishedNode *value_row = publication_node(ctx->function_param_publications,
        value, false);
    if (!definition_birth_syntax(recipe) ||
        (call_sink && (actual_ordinal >= ast_call_arg_count(sink) ||
            ast_call_argument(sink, actual_ordinal) != value)) ||
        (return_sink && (actual_ordinal != SIZE_MAX ||
            ast_return_value(sink) != value)) ||
        ast_node_stable_id(value) == 0 || ast_node_stable_id(sink) == 0 ||
        value_row == NULL || value_row->node != value ||
        value_row->id != ast_node_stable_id(value) ||
        !value_row->indexed_string_source_present)
        return INDEXED_STRING_DEFINITION_FAILED;
    for (size_t i = 0; i < recipe->use_count; i++) {
        IndexedStringDefinitionUse *prior = &recipe->uses[i];
        if (prior->sink != sink || prior->actual_ordinal != actual_ordinal) continue;
        if (prior->value != value
            || prior->value_id != ast_node_stable_id(value)
            || prior->sink_id != ast_node_stable_id(sink)
            || prior->binding_id != binding)
            return INDEXED_STRING_DEFINITION_FAILED;
        /* Reaching definitions join monotonically during the CFG fixed point.
         * Before sealing, the same use may widen from one exact source to
         * UNKNOWN. A different exact source or any post-seal mutation remains
         * stale and fails closed. */
        if (!recipe->prepared
            && prior->issued_source != UINT32_MAX
            && value_row->indexed_string_source_id == UINT32_MAX)
            prior->issued_source = UINT32_MAX;
        return prior->issued_source == value_row->indexed_string_source_id ?
            INDEXED_STRING_DEFINITION_RECORDED : INDEXED_STRING_DEFINITION_FAILED;
    }
    if (recipe->use_count == SIZE_MAX || recipe->use_count + 1 > SIZE_MAX / sizeof(*recipe->uses) ||
        recipe->prepared)
        return INDEXED_STRING_DEFINITION_FAILED;
    size_t count = recipe->use_count + 1;
    IndexedStringDefinitionUse *rows = realloc(recipe->uses, count * sizeof(*rows));
    if (rows == NULL) return INDEXED_STRING_DEFINITION_FAILED;
    recipe->uses = rows;
    rows[recipe->use_count++] = (IndexedStringDefinitionUse){value, sink,
        ast_node_stable_id(value), ast_node_stable_id(sink), binding,
        value_row->indexed_string_source_id, value->type, actual_ordinal, false, false};
    recipe->use_capacity = count;
    return INDEXED_STRING_DEFINITION_RECORDED;
}

IndexedStringDefinitionRecord semantic_indexed_string_definition_record_return(
    SemanticContext *ctx, const ASTNode *value, const ASTNode *return_stmt)
{
    IndexedStringDefinitionRecipe *recipe = definition_for_binding(
        ctx, ast_identifier_binding_syntax_id(value));
    /* Immutable aliases and exact Array loans already have dedicated result
     * lineage/owner-transfer contracts.  This recipe closes only a local
     * replacement join; without a replacement it would add a redundant copy
     * at ordinary last-use returns. */
    if (recipe == NULL || recipe->assignment_count == 0)
        return INDEXED_STRING_DEFINITION_NOT_APPLICABLE;
    IndexedStringDefinitionRecord recorded =
        semantic_indexed_string_definition_record_use(
            ctx, value, return_stmt, SIZE_MAX);
    if (recorded != INDEXED_STRING_DEFINITION_RECORDED)
        return recorded;
    if (recipe == NULL || recipe->prepared)
        return INDEXED_STRING_DEFINITION_FAILED;
    for (size_t i = 0; i < recipe->use_count; i++) {
        IndexedStringDefinitionUse *use = &recipe->uses[i];
        if (use->value != value || use->sink != return_stmt ||
            use->actual_ordinal != SIZE_MAX)
            continue;
        if (use->value_id != ast_node_stable_id(value) ||
            use->sink_id != ast_node_stable_id(return_stmt) ||
            use->binding_id != recipe->binding_id)
            return INDEXED_STRING_DEFINITION_FAILED;
        use->protected_candidate = true;
        return INDEXED_STRING_DEFINITION_RECORDED;
    }
    return INDEXED_STRING_DEFINITION_FAILED;
}

static IndexedStringDefinitionUse *definition_use_candidate(
    SemanticContext *ctx,
    const ASTNode *value, const ASTNode *sink, size_t actual_ordinal,
    bool require_assignment)
{
    if (ctx == NULL || !semantic_param_publication_pending(ctx) ||
        value == NULL || sink == NULL || sink->type != AST_CALL ||
        actual_ordinal >= ast_call_arg_count(sink) ||
        ast_call_argument(sink, actual_ordinal) != value) return NULL;
    IndexedStringDefinitionRecipe *recipe = definition_for_binding(ctx,
        ast_identifier_binding_syntax_id(value));
    if (recipe == NULL || recipe->prepared ||
        (require_assignment && recipe->assignment_count == 0)) return NULL;
    for (size_t i = 0; i < recipe->use_count; i++) {
        IndexedStringDefinitionUse *use = &recipe->uses[i];
        if (use->value != value || use->sink != sink ||
            use->actual_ordinal != actual_ordinal) continue;
        if (use->value_id != ast_node_stable_id(value) ||
            use->sink_id != ast_node_stable_id(sink) ||
            use->binding_id != recipe->binding_id) return NULL;
        return use;
    }
    return NULL;
}

bool semantic_indexed_string_definition_protect_use(SemanticContext *ctx,
    const ASTNode *value, const ASTNode *sink, size_t actual_ordinal,
    bool require_assignment)
{
    IndexedStringDefinitionUse *use = definition_use_candidate(
        ctx, value, sink, actual_ordinal, require_assignment);
    if (use == NULL) return false;
    use->protected_candidate = true;
    return true;
}

bool semantic_indexed_string_definition_assignment_use_candidate(
    SemanticContext *ctx, const ASTNode *value, const ASTNode *sink,
    size_t actual_ordinal)
{
    return definition_use_candidate(ctx, value, sink, actual_ordinal,
        true) != NULL;
}

bool semantic_indexed_string_definition_protect_option_use(SemanticContext *ctx,
    const ASTNode *value, const ASTNode *sink, size_t actual_ordinal)
{
    if (ctx == NULL || ctx->has_error || value == NULL ||
        value->type != AST_IDENTIFIER || !semantic_param_publication_pending(ctx))
        return false;
    IndexedStringDefinitionRecipe *recipe = definition_for_binding(ctx,
        ast_identifier_binding_syntax_id(value));
    if (recipe == NULL || recipe->prepared || recipe->assignment_count != 0 ||
        !definition_birth_syntax(recipe) || recipe->birth.shape != AST_CALL ||
        !semantic_indexed_string_option_unwrap_candidate(ctx, recipe->birth.value) ||
        !semantic_indexed_string_definition_protect_use(ctx, value, sink,
            actual_ordinal, false)) return false;
    recipe->option_unwrap_candidate = true;
    return true;
}

bool semantic_indexed_string_definition_selected(SemanticContext *ctx,
    const ASTNode *value)
{
    if (value == NULL || value->type != AST_IDENTIFIER) return false;
    PublishedNode *row = ctx == NULL || ctx->function_param_publications == NULL ? NULL :
        publication_node(ctx->function_param_publications, value, false);
    IndexedStringDefinitionRecipe *recipe = definition_for_binding(ctx,
        ast_identifier_binding_syntax_id(value));
    return (row != NULL && row->indexed_string_definition_use != NULL) ||
        (recipe != NULL && recipe->selected);
}

bool definition_source_syntax(const IndexedStringDefinitionSource *source)
{
    if (!definition_id(source->value, source->value_id) ||
        source->shape != source->value->type ||
        ast_identifier_binding_syntax_id(source->value) != source->binding_id) return false;
    if (source->alias_declaration != NULL) {
        if (!definition_id(source->alias_declaration, source->alias_declaration_id) ||
            source->alias_declaration->type != AST_LET_DECL ||
            ast_let_is_alias(source->alias_declaration) ||
            !definition_id(source->alias_initializer, source->alias_initializer_id) ||
            ast_let_initializer(source->alias_declaration) != source->alias_initializer ||
            source->alias_declaration_id != source->binding_id) return false;
    } else if (source->alias_initializer != NULL || source->alias_declaration_id != 0 ||
        source->alias_initializer_id != 0) return false;
    if (source->named_call != NULL) {
        if (!definition_id(source->named_call, source->named_call_id) ||
            source->named_call->type != AST_CALL ||
            (source->shape == AST_IDENTIFIER &&
             source->alias_initializer != source->named_call) ||
            (source->shape == AST_CALL && source->value != source->named_call) ||
            !semantic_indexed_string_result_inputs_syntax_current(&source->named_inputs)) return false;
    } else if (source->named_call_id != 0 || source->named_inputs.prepared) return false;
    if (source->independent_call_present &&
        (!indexed_string_field_call_syntax(&source->independent_call) ||
         source->independent_call.call != (source->shape == AST_IDENTIFIER ?
             source->alias_initializer : source->value))) return false;
    return true;
}

static bool definition_source_prepare(SemanticContext *ctx,
    IndexedStringDefinitionRecipe *recipe, IndexedStringDefinitionSource *source)
{
    if (source->value == NULL || source->value_id == 0 ||
        source->value->type != source->shape ||
        ast_node_stable_id(source->value) != source->value_id ||
        source->binding_id != ast_identifier_binding_syntax_id(source->value) ||
        source->binding_id == recipe->binding_id) return false;
    SemanticPublishedValue value = semantic_param_publication_value(ctx, source->value);
    if (!value.ok || value.meta || !type_equals(value.type, TYPE_STRING)) return false;
    const ASTNode *named = NULL;
    if (source->shape == AST_IDENTIFIER) {
        if (!semantic_indexed_string_borrow_result_dependency_current(ctx,
                (ASTNode *)source->value, &named)) return false;
        PublishedNode *alias = publication_node_by_id(ctx->function_param_publications,
            source->binding_id);
        if (alias == NULL || alias->node == NULL || alias->node->type != AST_LET_DECL ||
            alias->id != source->binding_id || ast_let_is_alias(alias->node) ||
            ast_let_initializer(alias->node) == NULL) return false;
        source->alias_declaration = alias->node;
        source->alias_declaration_id = alias->id;
        source->alias_initializer = ast_let_initializer(alias->node);
        source->alias_initializer_id = ast_node_stable_id(source->alias_initializer);
        /* A raw zero alias without an exact named or independent initializer
         * is not a transport proof for this new recipe. */
        if (named == NULL && !semantic_indexed_string_independent_result(
                source->alias_initializer, ctx)) return false;
    } else if (source->shape == AST_CALL) {
        if (!semantic_indexed_string_independent_result(source->value, ctx))
            named = source->value;
    } else if (source->shape != AST_STRING && source->shape != AST_BINARY) return false;
    if (named != NULL) {
        uint32_t result = UINT32_MAX;
        source->named_call = named;
        source->named_call_id = ast_node_stable_id(named);
        if (!semantic_indexed_string_result_source_prepare(ctx, named,
                &result, &source->named_inputs) || result != 0) return false;
    } else {
        const ASTNode *independent = source->shape == AST_IDENTIFIER ?
            source->alias_initializer : source->value;
        if (independent != NULL && independent->type == AST_CALL) {
            if (!indexed_string_field_call_capture(ctx, (ASTNode *)independent,
                    &source->independent_call)) return false;
            source->independent_call_present = true;
        }
    }
    return definition_source_syntax(source) &&
        indexed_string_definition_source_raw_current(ctx, recipe, source);
}

bool definition_source_current(SemanticContext *ctx,
    const IndexedStringDefinitionRecipe *recipe,
    const IndexedStringDefinitionSource *source)
{
    if (!definition_source_syntax(source)) return false;
    if (source->shape == AST_IDENTIFIER) {
        PublishedNode *alias = publication_node_by_id(ctx->function_param_publications,
            source->binding_id);
        if (alias == NULL || alias->node != source->alias_declaration ||
            alias->id != source->alias_declaration_id ||
            ast_let_initializer(alias->node) != source->alias_initializer) return false;
    }
    if (source->named_call != NULL) {
        uint32_t result = UINT32_MAX;
        if (!semantic_indexed_string_result_source_current(ctx, source->named_call,
                &result, (IndexedStringResultInputs *)&source->named_inputs) || result != 0)
            return false;
    }
    if (source->independent_call_present &&
        (!indexed_string_field_call_current(ctx, &source->independent_call) ||
         !semantic_indexed_string_independent_result(source->shape == AST_IDENTIFIER ?
            source->alias_initializer : source->value, ctx))) return false;
    return indexed_string_definition_source_raw_current(ctx, recipe, source);
}

bool definition_prepare(SemanticContext *ctx,
    IndexedStringDefinitionRecipe *recipe)
{
    if (recipe == NULL || !recipe->selected || recipe->prepared || recipe->claims != NULL ||
        (recipe->assignment_count == 0 && !recipe->option_unwrap_candidate) ||
        recipe->use_count == 0 ||
        !semantic_param_publication_inputs_ready(ctx) ||
        !definition_birth_current(ctx, recipe) ||
        !semantic_param_publication_routine_inputs_current(ctx, recipe->caller, true))
        return false;
    SlotFunctionLookup lookup = {ctx, ctx->program_root};
    FunctionParamFlowSummaryStore *store = function_param_flow_store_get(&lookup);
    FunctionParamFlowProgramPointIndex *index = NULL;
    if (store == NULL || store->failed || store->solving || store->validating_current ||
        !function_param_flow_program_point_index_build(store,
            (ASTNode *)recipe->caller, &index) || index == NULL ||
        index->function_decl != recipe->caller || index->function_id != recipe->caller_id)
        return false;
    recipe->claims = index->claims;
    if (!indexed_string_definition_claims_roles(ctx, recipe, true) ||
        !definition_source_prepare(ctx, recipe, &recipe->birth)) return false;
    for (size_t i = 0; i < recipe->assignment_count; i++)
        if (!definition_source_prepare(ctx, recipe,
            &recipe->assignments[i].rhs)) return false;
    for (size_t i = 0; i < recipe->use_count; i++) {
        PublishedNode *value = publication_node(ctx->function_param_publications,
            recipe->uses[i].value, false);
        if (value == NULL || value->node != recipe->uses[i].value ||
            value->id != recipe->uses[i].value_id ||
            (value->indexed_string_definition_use != NULL &&
             value->indexed_string_definition_use != recipe)) return false;
        value->indexed_string_definition_use = recipe;
    }
    recipe->sealed_assignments = recipe->assignment_count;
    recipe->sealed_uses = recipe->use_count;
    recipe->sealed_use_calls = recipe->use_call_count;
    recipe->prepared = true;
    return semantic_indexed_string_definition_syntax_current(recipe);
}
