#include "indexed_string_definition_recipe_shared.h"

static bool definition_current(SemanticContext *ctx,
    IndexedStringDefinitionRecipe *recipe)
{
    if (recipe == NULL || !recipe->selected || !recipe->prepared ||
        recipe->validating_current || !definition_birth_current(ctx, recipe) ||
        recipe->assignment_count != recipe->sealed_assignments ||
        recipe->use_count != recipe->sealed_uses ||
        recipe->use_call_count != recipe->sealed_use_calls ||
        !semantic_indexed_string_definition_syntax_current(recipe)) return false;
    bool previous;
    if (!function_param_flow_current_begin(ctx, &previous)) return false;
    recipe->validating_current = true;
    bool current = false;
    FunctionParamFlowSummaryStore *store = ctx->function_param_flow_summaries;
    if (semantic_param_publication_routine_inputs_current(ctx, recipe->caller, true))
        for (size_t i = 0; i < store->program_point_index_count; i++) {
            FunctionParamFlowProgramPointIndex *index = &store->program_point_indexes[i];
            if (index->function_id != recipe->caller_id) continue;
            if (index->function_decl != recipe->caller || index->claims != recipe->claims ||
                !function_param_flow_index_roots_current(index) ||
                !function_param_flow_index_claims_current(ctx, index) ||
                !indexed_string_definition_claims_roles(ctx, recipe, false) ||
                !definition_source_current(ctx, recipe, &recipe->birth)) break;
            current = true;
            for (size_t a = 0; a < recipe->assignment_count; a++)
                if (!definition_source_current(ctx, recipe,
                        &recipe->assignments[a].rhs)) {
                    current = false; break;
                }
            if (current) for (size_t u = 0; u < recipe->use_count; u++) {
                const IndexedStringDefinitionUse *use = &recipe->uses[u];
                PublishedNode *row = publication_node(ctx->function_param_publications,
                    use->value, false);
                bool return_use = use->sink != NULL
                    && use->sink->type == AST_RETURN
                    && use->actual_ordinal == SIZE_MAX
                    && ast_return_value(use->sink) == use->value;
                if (row == NULL || row->node != use->value || row->id != use->value_id ||
                    row->indexed_string_definition_use != recipe ||
                    !row->indexed_string_source_present ||
                    row->indexed_string_source_id != use->issued_source ||
                    (!return_use && !semantic_param_publication_checked_argument(
                        ctx, use->sink, use->actual_ordinal))) {
                    current = false; break;
                }
            }
            break;
        }
    recipe->validating_current = false;
    function_param_flow_current_end(ctx, previous);
    return current;
}

bool semantic_indexed_string_definition_source_current(SemanticContext *ctx,
    const ASTNode *value, uint32_t *source)
{
    if (ctx == NULL || ctx->has_error || value == NULL || source == NULL ||
        value->type != AST_IDENTIFIER || !semantic_param_publication_inputs_ready(ctx))
        return false;
    PublishedNode *row = publication_node(ctx->function_param_publications, value, false);
    IndexedStringDefinitionRecipe *recipe = definition_for_binding(ctx,
        ast_identifier_binding_syntax_id(value));
    if (row == NULL || recipe == NULL || row->indexed_string_definition_use != recipe ||
        !recipe->selected || !definition_current(ctx, recipe)) return false;
    *source = 0;
    return true;
}

static bool definition_select_source_copy(SemanticContext *ctx,
    const IndexedStringDefinitionSource *source, bool *selected)
{
    PublishedNode *row;
    if (ctx == NULL || source == NULL || source->value == NULL ||
        source->value_id == 0 || source->value_id != ast_node_stable_id(source->value) ||
        selected == NULL) return false;
    row = publication_node(ctx->function_param_publications,
        (ASTNode *)source->value, false);
    if (row == NULL || row->node != source->value || row->id != source->value_id ||
        !row->value_present || row->meta || !row->string_value ||
        !type_equals(row->value_type, TYPE_STRING) ||
        !row->indexed_string_source_present) return false;
    if (row->indexed_string_source_id == 0) return true;
    /* A landed Clone must already publish source zero.  Treating a stale
     * nonzero publication as another landing would permit Clone(Clone(...))
     * without making progress in the finite original-source namespace. */
    if (semantic_loan_copy_landing_satisfied(ctx, source->value) ||
        !semantic_loan_copy_landing_select_string(ctx, source->value)) return false;
    *selected = true;
    return true;
}

bool semantic_indexed_string_definition_select_independent_storage(
    SemanticContext *ctx, uint32_t binding_id)
{
    IndexedStringDefinitionRecipe *recipe;
    bool selected = false;
    if (ctx == NULL ||
        !semantic_param_publication_local_fact_after_borrow_refusals(
            ctx, ctx->diagnostic_count) || binding_id == 0 ||
        (!semantic_param_publication_pending(ctx) &&
         !semantic_param_publication_inputs_ready(ctx)))
        return false;
    recipe = definition_for_binding(ctx, binding_id);
    if (recipe == NULL || recipe->prepared || !definition_birth_syntax(recipe) ||
        !definition_select_source_copy(ctx, &recipe->birth, &selected))
        return false;
    for (size_t i = 0; i < recipe->assignment_count; i++)
        if (!definition_select_source_copy(ctx, &recipe->assignments[i].rhs,
                &selected))
            return false;
    return selected;
}

bool semantic_indexed_string_definition_syntax_current(
    const IndexedStringDefinitionRecipe *recipe)
{
    if (recipe == NULL || !recipe->selected || !recipe->prepared ||
        !definition_birth_syntax(recipe) || recipe->claims == NULL ||
        (recipe->assignment_count == 0 && !recipe->option_unwrap_candidate) ||
        recipe->use_count == 0 ||
        recipe->assignment_count != recipe->sealed_assignments ||
        recipe->use_count != recipe->sealed_uses ||
        recipe->use_call_count != recipe->sealed_use_calls ||
        recipe->assignment_count > recipe->assignment_capacity ||
        recipe->use_count > recipe->use_capacity ||
        recipe->use_call_count > recipe->use_call_capacity ||
        (recipe->assignment_count != 0 && recipe->assignments == NULL) ||
        (recipe->use_count != 0 && recipe->uses == NULL) ||
        (recipe->use_call_count != 0 && recipe->use_calls == NULL) ||
        !function_param_flow_syntax_claims_current(NULL, recipe->claims) ||
        !definition_source_syntax(&recipe->birth) ||
        (recipe->option_unwrap_candidate &&
         (recipe->assignment_count != 0 || recipe->birth.shape != AST_CALL ||
          recipe->birth.named_call != recipe->birth.value ||
          !semantic_indexed_string_result_inputs_has_option(
              &recipe->birth.named_inputs)))) return false;
    for (size_t a = 0; a < recipe->assignment_count; a++) {
        const IndexedStringDefinitionAssignment *row = &recipe->assignments[a];
        if (!definition_id(row->assignment, row->assignment_id) ||
            row->assignment->type != AST_ASSIGNMENT ||
            !definition_id(row->target, row->target_id) ||
            row->target->type != AST_IDENTIFIER ||
            row->binding_id != recipe->binding_id ||
            ast_identifier_binding_syntax_id(row->target) != row->binding_id ||
            ast_assignment_target(row->assignment) != row->target ||
            ast_assignment_value(row->assignment) != row->rhs.value ||
            !definition_source_syntax(&row->rhs)) return false;
        for (size_t p = 0; p < a; p++)
            if (recipe->assignments[p].assignment == row->assignment) return false;
    }
    for (size_t u = 0; u < recipe->use_count; u++) {
        const IndexedStringDefinitionUse *row = &recipe->uses[u];
        if (!definition_id(row->value, row->value_id) ||
            !definition_id(row->sink, row->sink_id) ||
            row->value->type != AST_IDENTIFIER || row->value_shape != AST_IDENTIFIER ||
            row->binding_id != recipe->binding_id ||
            ast_identifier_binding_syntax_id(row->value) != row->binding_id ||
            (row->sink->type == AST_CALL
                ? row->actual_ordinal >= ast_call_arg_count(row->sink) ||
                    ast_call_argument(row->sink, row->actual_ordinal) != row->value
                : row->sink->type != AST_RETURN ||
                    row->actual_ordinal != SIZE_MAX ||
                    ast_return_value(row->sink) != row->value)) return false;
        for (size_t p = 0; p < u; p++)
            if (recipe->uses[p].sink == row->sink &&
                recipe->uses[p].actual_ordinal == row->actual_ordinal) return false;
    }
    for (size_t c = 0; c < recipe->use_call_count; c++) {
        if (!indexed_string_field_call_syntax(&recipe->use_calls[c])) return false;
        for (size_t p = 0; p < c; p++)
            if (recipe->use_calls[p].call == recipe->use_calls[c].call) return false;
    }
    return indexed_string_definition_claims_roles(NULL,
        (IndexedStringDefinitionRecipe *)recipe, false);
}

void semantic_indexed_string_definition_destroy(IndexedStringDefinitionRecipe *recipe)
{
    if (recipe == NULL) return;
    semantic_indexed_string_result_inputs_destroy(&recipe->birth.named_inputs);
    if (recipe->birth.independent_call_present)
        indexed_string_field_call_destroy(&recipe->birth.independent_call);
    for (size_t a = 0; a < recipe->assignment_count; a++) {
        semantic_indexed_string_result_inputs_destroy(&recipe->assignments[a].rhs.named_inputs);
        if (recipe->assignments[a].rhs.independent_call_present)
            indexed_string_field_call_destroy(&recipe->assignments[a].rhs.independent_call);
    }
    for (size_t c = 0; c < recipe->use_call_count; c++)
        indexed_string_field_call_destroy(&recipe->use_calls[c]);
    free(recipe->use_calls);
    free(recipe->assignments);
    free(recipe->uses);
    free(recipe->binding_name);
    free(recipe);
}

static ASTNode *definition_protected_use_site(const IndexedStringDefinitionRecipe *recipe)
{
    const ASTNode *candidate = NULL;
    for (size_t i = 0; i < recipe->use_count; i++) {
        const IndexedStringDefinitionUse *use = &recipe->uses[i];
        if (use->protected_use) return (ASTNode *)use->value;
        if (candidate == NULL && use->protected_candidate) candidate = use->value;
    }
    return (ASTNode *)(candidate != NULL ? candidate : recipe->declaration);
}

static bool definition_value_mentions_binding(const ASTNode *value,
    uint32_t binding_id, bool *supported)
{
    if (value == NULL || binding_id == 0 || supported == NULL) {
        if (supported != NULL) *supported = false;
        return false;
    }
    if (value->type == AST_IDENTIFIER
        && ast_identifier_binding_syntax_id(value) == binding_id)
        return true;
    bool children_supported = false;
    size_t count = function_param_flow_claim_child_count(
        value, &children_supported);
    if (!children_supported) {
        *supported = false;
        return false;
    }
    for (size_t i = 0; i < count; i++)
        if (definition_value_mentions_binding(
                function_param_flow_claim_child(value, i),
                binding_id, supported))
            return true;
    return false;
}

static bool definition_source_independent_after_selected_edges(
    SemanticContext *ctx, const IndexedStringDefinitionSource *source,
    bool *projected, const char *debug_name, uint32_t recipe_binding)
{
    uint32_t current = UINT32_MAX;
    bool supported = true;
    if (ctx == NULL || source == NULL || projected == NULL
        || !definition_id(source->value, source->value_id))
        return false;
    bool self_dependent = definition_value_mentions_binding(
        source->value, recipe_binding, &supported);
    if (!supported || self_dependent)
        return false;
    bool current_known = semantic_indexed_string_borrow_source_current(
        (ASTNode *)source->value, ctx, &current);
    if (current_known && current == 0)
        return true;
    if (semantic_loan_copy_landing_selected(ctx, source->value)
        && semantic_loan_copy_landing_carrier_copies(ctx, source->value)) {
        *projected = true;
        return true;
    }
    const ASTNode *dependency = source->shape == AST_CALL
        ? source->value : NULL;
    bool dependency_known = true;
    if (source->shape == AST_IDENTIFIER)
        dependency_known =
            semantic_indexed_string_borrow_result_dependency_current(
                ctx, (ASTNode *)source->value, &dependency);
    if (!dependency_known)
        return false;
    uint32_t result = UINT32_MAX;
    bool result_known = dependency != NULL
        && function_param_flow_string_result_source_prepare(
            ctx, dependency, &result);
    if (result_known && result == 0) {
        /* The call result owner is already current, while this exact local
         * identifier still carries the previous data-flow publication.  A
         * fresh analysis can only publish that same source zero. */
        *projected = true;
        return true;
    }
    result = UINT32_MAX;
    result_known = dependency != NULL
        && function_param_flow_string_result_source_after_selected_edges(
            ctx, dependency, &result);
    if (getenv("PGY_DEBUG_SEMANTIC_TIMING") != NULL
        && debug_name != NULL
        && strcmp(debug_name, "matched_target") == 0)
        fprintf(stderr,
            "[semantic timing] definition_source_projection name=%s value=%u shape=%u binding=%u current_known=%d current=%u dependency_known=%d dependency=%u result_known=%d result=%u selected=%d\n",
            debug_name, source->value_id, (unsigned)source->shape,
            source->binding_id, current_known ? 1 : 0, current,
            dependency_known ? 1 : 0,
            dependency != NULL ? ast_node_stable_id(dependency) : 0,
            result_known ? 1 : 0, result,
            semantic_loan_copy_landing_selected(ctx, source->value) ? 1 : 0);
    if (!result_known || result != 0)
        return false;
    *projected = true;
    return true;
}

static bool definition_independent_after_selected_edges(
    SemanticContext *ctx, const IndexedStringDefinitionRecipe *recipe)
{
    bool projected = false;
    if (recipe == NULL
        || !definition_source_independent_after_selected_edges(
            ctx, &recipe->birth, &projected, recipe->binding_name,
            recipe->binding_id))
        return false;
    for (size_t i = 0; i < recipe->assignment_count; i++)
        if (!definition_source_independent_after_selected_edges(
                ctx, &recipe->assignments[i].rhs, &projected,
                recipe->binding_name, recipe->binding_id))
            return false;
    return projected;
}

static bool definition_select_protected_copies(SemanticContext *ctx,
    const IndexedStringDefinitionRecipe *recipe)
{
    size_t selected = 0, projected = 0;
    bool projected_definition =
        definition_independent_after_selected_edges(ctx, recipe);
    if (getenv("PGY_DEBUG_SEMANTIC_TIMING") != NULL) {
        uint32_t result = UINT32_MAX;
        bool birth_result = recipe->birth.shape == AST_CALL
            && function_param_flow_string_result_source_after_selected_edges(
                ctx, recipe->birth.value, &result);
        fprintf(stderr,
            "[semantic timing] definition_projection binding=%u name=%s birth=%u shape=%u assignments=%zu projected=%d birth_result=%d source=%u\n",
            recipe->binding_id,
            recipe->binding_name != NULL ? recipe->binding_name : "<none>",
            recipe->birth.value_id, (unsigned)recipe->birth.shape,
            recipe->assignment_count, projected_definition ? 1 : 0,
            birth_result ? 1 : 0, result);
    }
    for (size_t i = 0; i < recipe->use_count; i++) {
        const IndexedStringDefinitionUse *use = &recipe->uses[i];
        if (!use->protected_use) continue;
        /* Only a landing that owns this exact use can replace its copy.
         * Projecting the definition's call sources to source zero does not
         * make a shallow local alias independent from its still-live owner. */
        if (semantic_formal_store_landing_value_selected(
                ctx, use->value)) {
            projected++;
            continue;
        }
        PublishedNode *row = publication_node(ctx->function_param_publications,
            use->value, false);
        if (row == NULL || row->node != use->value || row->id != use->value_id ||
            row->id == 0 || row->id != ast_node_stable_id(use->value) ||
            !row->value_present || row->meta || !row->string_value ||
            !type_equals(row->value_type, TYPE_STRING) ||
            !semantic_loan_copy_landing_select_string(ctx, use->value)) return false;
        if (getenv("PGY_DEBUG_SEMANTIC_TIMING") != NULL)
            fprintf(stderr,
                "[semantic timing] definition_copy binding=%u name=%s use=%u sink=%u\n",
                recipe->binding_id,
                recipe->binding_name != NULL ? recipe->binding_name : "<none>",
                use->value_id, use->sink_id);
        selected++;
    }
    return selected != 0 || projected != 0;
}

bool semantic_indexed_string_definition_receipts(SemanticContext *ctx, bool prepare)
{
    if (ctx == NULL || ctx->has_error || !semantic_param_publication_ready(ctx)) return false;
    FunctionParamPublicationStore *store = ctx->function_param_publications;
    size_t issued = 0;
    ASTNode *first_copy = NULL;
    for (size_t i = 0; i < store->node_capacity; i++) {
        IndexedStringDefinitionRecipe *recipe = store->nodes[i].indexed_string_definition;
        if (recipe == NULL) continue;
        if (prepare && !recipe->selected &&
            (recipe->assignment_count != 0 || recipe->option_unwrap_candidate) &&
            recipe->use_count != 0) {
            bool protected_use = false;
            bool projected_source = false;
            if (!indexed_string_definition_classify_uses(
                    ctx, recipe, &protected_use)) {
                semantic_error_with_hints(ctx, PGY_CODE_SEM_BORROW_ESCAPE,
                    PGY_CAUSE_BORROW_ESCAPE, PGY_FIX_USE_MOVE_OR_RETAIN_BINDING,
                    definition_protected_use_site(recipe),
                    "A String use has no current retention classification");
                return false;
            }
            bool projected_copy_candidate = false;
            for (size_t u = 0; !protected_use &&
                 u < recipe->use_count; u++) {
                bool requires_copy = false;
                IndexedStringDefinitionUse *use = &recipe->uses[u];
                if (use->issued_source == UINT32_MAX
                    && semantic_param_publication_nominal_result_complete(
                        ctx, use->sink)
                    && indexed_string_definition_zero_source_use_requires_copy(
                        ctx, use, &requires_copy)
                    && requires_copy)
                    projected_copy_candidate = true;
            }
            if (!protected_use && projected_copy_candidate)
                projected_source =
                    definition_independent_after_selected_edges(ctx, recipe);
            if (!protected_use && projected_source) {
                for (size_t u = 0; u < recipe->use_count; u++) {
                    IndexedStringDefinitionUse *use = &recipe->uses[u];
                    bool requires_copy = false;
                    if (use->issued_source != UINT32_MAX
                        || !semantic_param_publication_nominal_result_complete(
                            ctx, use->sink)
                        || !indexed_string_definition_zero_source_use_requires_copy(
                            ctx, use, &requires_copy))
                        continue;
                    if (!requires_copy)
                        continue;
                    use->protected_use = true;
                    protected_use = true;
                    if (getenv("PGY_DEBUG_SEMANTIC_TIMING") != NULL)
                        fprintf(stderr,
                            "[semantic timing] definition_projected_copy binding=%u name=%s use=%u sink=%u\n",
                            recipe->binding_id,
                            recipe->binding_name != NULL
                                ? recipe->binding_name : "<none>",
                            use->value_id, use->sink_id);
                    if (!semantic_loan_copy_landing_select_string(
                            ctx, use->value)) {
                        semantic_error_with_hints(ctx,
                            PGY_CODE_SEM_BORROW_ESCAPE,
                            PGY_CAUSE_BORROW_ESCAPE,
                            PGY_FIX_USE_MOVE_OR_RETAIN_BINDING,
                            (ASTNode *)use->value,
                            "A projected independent String use could not select its exact copy");
                        return false;
                    }
                }
            }
            if (protected_use && !definition_select(ctx, recipe)) {
                semantic_error_with_hints(ctx, PGY_CODE_SEM_BORROW_ESCAPE,
                    PGY_CAUSE_BORROW_ESCAPE, PGY_FIX_USE_MOVE_OR_RETAIN_BINDING,
                    definition_protected_use_site(recipe),
                    "A String use has no current retention classification");
                return false;
            }
            if (getenv("PGY_DEBUG_SEMANTIC_TIMING") != NULL
                && recipe->binding_name != NULL
                && strcmp(recipe->binding_name, "matched_target") == 0) {
                bool projected = definition_independent_after_selected_edges(
                    ctx, recipe);
                fprintf(stderr,
                    "[semantic timing] definition_preselect_projection binding=%u name=%s projected=%d\n",
                    recipe->binding_id, recipe->binding_name,
                    projected ? 1 : 0);
            }
        }
        if (!recipe->selected) continue;
        bool prepared = !prepare || definition_prepare(ctx, recipe);
        if (!prepared && prepare && definition_select_protected_copies(ctx, recipe)) {
            if (first_copy == NULL)
                first_copy = definition_protected_use_site(recipe);
            continue;
        }
        if (issued == SIZE_MAX || !prepared || !definition_current(ctx, recipe)) {
            semantic_error_with_hints(ctx, PGY_CODE_SEM_BORROW_ESCAPE,
                PGY_CAUSE_BORROW_ESCAPE, PGY_FIX_USE_MOVE_OR_RETAIN_BINDING,
                definition_protected_use_site(recipe),
                "A String definition has no current independent source proof");
            return false;
        }
        issued++;
    }
    if (first_copy != NULL) {
        /* A selected recipe remains unissued until a fresh analysis observes
         * the inserted copies.  Batch all independently validated recipes so
         * the driver does not reload the same source once per definition. */
        semantic_loan_copy_landing_error_with_hints(ctx,
            PGY_CODE_SEM_BORROW_ESCAPE, PGY_CAUSE_BORROW_ESCAPE,
            PGY_FIX_USE_MOVE_OR_RETAIN_BINDING, first_copy,
            "A retained String without an independent-source proof is copied where it crosses the boundary");
        return false;
    }
    if (issued == store->indexed_string_definition_count) return true;
    semantic_error_with_hints(ctx, PGY_CODE_SEM_BORROW_ESCAPE,
        PGY_CAUSE_BORROW_ESCAPE, PGY_FIX_USE_MOVE_OR_RETAIN_BINDING,
        ctx->program_root, "A String definition receipt was withdrawn");
    return false;
}
