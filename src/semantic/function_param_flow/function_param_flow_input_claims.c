#include "function_param_flow_input_claims_shared.h"

uint32_t function_param_flow_backing_place(ReturnedBacking *state, ASTNode *node)
{
    while (node != NULL && (node->type == AST_MEMBER_ACCESS || node->type == AST_ARRAY_ACCESS))
        node = node->type == AST_MEMBER_ACCESS ? ast_member_object(node) : ast_array_access_array(node);
    uint32_t id = semantic_param_publication_binding(state->store->ctx, node);
    if (id == 0) state->fact->complete = false;
    return id;
}

/* These queries consume an already captured body; they never prepare a new
 * subtree, summary demand or backing iteration after its charging boundary. */
static FunctionParamFlowProgramPointIndex *function_param_flow_current_claim_index(
    SemanticContext *ctx, ASTNode *routine)
{
    FunctionParamFlowSummaryStore *store = ctx->function_param_flow_summaries;
    if (!semantic_param_publication_routine_inputs_current(ctx, routine, true)) return NULL;
    for (size_t i = 0; i < store->program_point_index_count; i++) {
        FunctionParamFlowProgramPointIndex *index = &store->program_point_indexes[i];
        if (index->function_decl == routine && index->function_id == ast_node_stable_id(routine))
            return function_param_flow_index_roots_current(index) &&
                function_param_flow_index_claims_current(ctx, index) ? index : NULL;
    }
    return NULL;
}

bool function_param_flow_navigation_result_shape(SemanticContext *ctx, ASTNode *call,
    bool *independent_physical_array)
{
    if (independent_physical_array != NULL) *independent_physical_array = false;
    SemanticPublishedValue result = semantic_param_publication_value(ctx, call);
    if (!result.ok || result.meta) return false;
    if (type_equals(result.type, TYPE_VOID) || type_equals(result.type, TYPE_STRING) ||
        publication_physical_scalar(result.type)) return true;
    bool independent = type_is_constructed_named(result.type, "Array") &&
        publication_physical_scalar(type_get_constructed_arg(result.type, 0)) &&
        semantic_array_storage_owned_result_current(ctx, call);
    if (independent_physical_array != NULL) *independent_physical_array = independent;
    return independent;
}

bool function_param_flow_physical_result_header_current(SemanticContext *ctx, ASTNode *routine)
{
    if (ctx == NULL || routine == NULL || routine->type != AST_FUNC_DECL) return false;
    const Type *type = semantic_type_resolution_lookup_resolved_type(ctx, ast_func_return_type(routine));
    return publication_physical_scalar(type) &&
        semantic_param_publication_routine_result_current(ctx, routine, type);
}

/* Standalone consumption requires both physical input currency and the exact
 * owned physical-Array result; a navigation shape predicate is not that proof. */
bool function_param_flow_nonlocal_physical_input_current(SemanticContext *ctx,
    ASTNode *call, size_t actual)
{
    if (ctx == NULL || ctx->has_error || !semantic_param_publication_inputs_ready(ctx) ||
        ctx->function_param_flow_summaries == NULL || ctx->function_param_flow_summaries->failed ||
        ctx->function_param_flow_summaries->solving) return false;
    SemanticPublishedValue result = semantic_param_publication_value(ctx, call);
    if (!semantic_param_publication_checked_call(ctx, call) || !result.ok || result.meta ||
        !type_is_constructed_named(result.type, "Array") ||
        !publication_physical_scalar(type_get_constructed_arg(result.type, 0)) ||
        !semantic_array_storage_owned_result_current(ctx, call)) return false;
    ASTNode *decl = semantic_param_publication_callee(ctx, call, actual);
    size_t ordinal = SIZE_MAX;
    if (decl == NULL || !semantic_param_publication_checked_argument(ctx, call, actual) ||
        !semantic_param_publication_value_is_physical_scalar(ctx, ast_call_argument(call, actual)) ||
        !semantic_param_publication_formal_for_actual(ctx, call, actual, &ordinal)) return false;
    FuncParam *formal = ast_func_param(decl, ordinal);
    if (formal == NULL || (formal->mode != PARAM_MODE_DEFAULT && formal->mode != PARAM_MODE_REF) ||
        !semantic_param_publication_routine_no_output_header_ready(ctx, decl)) return false;
    FunctionParamFlowSummaryStore *store = ctx->function_param_flow_summaries;
    for (size_t e = 0; e < store->count; e++) {
        const FunctionParamFlowSummaryEntry *entry = &store->entries[e];
        if (entry->function_decl != decl || entry->param_index != ordinal) continue;
        if (!entry->output_dependencies_ready || entry->output_dependencies == NULL ||
            entry->output_count != ast_func_param_count(decl)) return false;
        for (size_t p = 0; p < entry->output_count; p++)
            if (entry->output_dependencies[p]) return false;
        unsigned outward_effects = SLOT_PARAM_SUMMARY_NONE;
        if (!function_param_flow_entry_outward_effects_current(store, e,
                &outward_effects))
            return false;
        return entry->function_id == ast_node_stable_id(decl) &&
            entry->state == FUNCTION_PARAM_FLOW_COMPLETE && !entry->analysis_unsupported &&
            !entry->returned_backing_unproved && !entry->returned_backing_pending &&
            (entry->mask & ~(SLOT_PARAM_SUMMARY_READ |
                SLOT_PARAM_SUMMARY_RETURN_ESCAPE |
                SLOT_PARAM_SUMMARY_CALL_ESCAPE |
                SLOT_PARAM_SUMMARY_CHANNEL_ESCAPE)) == 0 &&
            (outward_effects & (SLOT_PARAM_SUMMARY_RETURN_ESCAPE |
                SLOT_PARAM_SUMMARY_CALL_ESCAPE |
                SLOT_PARAM_SUMMARY_CHANNEL_ESCAPE)) == 0 &&
            function_param_flow_output_current(store, e, false) &&
            function_param_flow_no_store_graph(store, decl) &&
            function_param_flow_current_claim_index(ctx, decl) != NULL;
    }
    return false;
}

bool function_param_flow_typed_expression_children_current(SemanticContext *ctx,
    ASTNode *caller, const ASTNode *expression)
{
    if (ctx == NULL || ctx->has_error || expression == NULL || caller == NULL ||
        !semantic_param_publication_inputs_ready(ctx) || ctx->function_param_flow_summaries == NULL ||
        ctx->function_param_flow_summaries->failed || ctx->function_param_flow_summaries->solving) return false;
    FunctionParamFlowProgramPointIndex *index = function_param_flow_current_claim_index(ctx, caller);
    if (index == NULL) return false;
    for (size_t i = 0; i < index->claims->count; i++) {
        const FunctionParamFlowIndexClaim *row = &index->claims->rows[i];
        if (row->node == expression) return row->id != 0 && row->id == ast_node_stable_id(expression) &&
            row->snapshot_complete && row->semantic_promoted && row->snapshot_semantic_complete &&
            !row->snapshot_active && row->value_ready && !row->value_meta;
    }
    return false;
}

static bool function_param_flow_claim_returned_only(const FunctionParamFlowIndexClaims *claims, ASTNode *node)
{
    bool returned = false;
    for (size_t r = 0; r < claims->count; r++)
        for (size_t c = 0; c < claims->rows[r].child_count; c++) if (claims->rows[r].children[c] == node) {
            if (claims->rows[r].shape != AST_RETURN || ast_return_value(claims->rows[r].node) != node) return false;
            returned = true;
        }
    return returned;
}

bool function_param_flow_private_string_receiver_replay(SemanticContext *ctx,
    ASTNode *routine, uint32_t binding)
{
    if (ctx == NULL || ctx->has_error || binding == 0 ||
        !semantic_param_publication_inputs_ready(ctx) || ctx->function_param_flow_summaries == NULL ||
        !ctx->function_param_flow_summaries->validating_current ||
        ctx->function_param_flow_summaries->failed || ctx->function_param_flow_summaries->solving) return false;
    FunctionParamFlowProgramPointIndex *index = function_param_flow_current_claim_index(ctx, routine);
    if (index == NULL || !function_param_flow_no_store_graph(ctx->function_param_flow_summaries, routine)) return false;
    index = function_param_flow_current_claim_index(ctx, routine);
    if (index == NULL) return false;
    const FunctionParamFlowIndexClaims *claims = index->claims;
    ASTNode *initializer = NULL;
    for (size_t r = 0; r < claims->count; r++) if (claims->rows[r].id == binding) {
        ASTNode *decl = claims->rows[r].node;
        if (initializer != NULL || decl->type != AST_LET_DECL || ast_let_is_alias(decl)) return false;
        initializer = ast_let_initializer(decl);
    }
    SemanticPublishedValue birth = semantic_param_publication_value(ctx, initializer);
    const PgyCollectionOwnershipFact *fact = semantic_collection_ownership_fact_find(
        ctx, ast_node_stable_id(routine), binding);
    if (initializer == NULL || initializer->type != AST_ARRAY_LITERAL || ast_array_literal_count(initializer) != 0 ||
        !birth.ok || birth.meta || !type_is_constructed_named(birth.type, "Array") ||
        !type_equals(type_get_constructed_arg(birth.type, 0), TYPE_STRING) || fact == NULL ||
        fact->origin != PGY_COLLECTION_ORIGIN_EMPTY_LITERAL || fact->source_binding_syntax_id != 0 ||
        fact->origin_syntax_id != ast_node_stable_id(initializer) ||
        fact->element_ownership != PGY_STRING_ARRAY_OWNERSHIP_UNKNOWN ||
        fact->disposition != PGY_COLLECTION_DISPOSITION_LIVE || fact->return_elements_source != NULL ||
        fact->return_elements_source_id != 0) return false;
    for (size_t r = 0; r < claims->count; r++) {
        const FunctionParamFlowIndexClaim *row = &claims->rows[r];
        ASTNode *node = row->node;
        if (row->shape == AST_ASSIGNMENT) {
            ASTNode *target = ast_assignment_target(node);
            if (target != NULL && target->type == AST_ARRAY_ACCESS &&
                ast_identifier_binding_syntax_id(ast_array_access_array(target)) == binding) return false;
        }
        for (size_t c = 0; c < row->child_count; c++) {
            ASTNode *child = row->children[c];
            if (child == NULL || child->type != AST_IDENTIFIER ||
                ast_identifier_binding_syntax_id(child) != binding) continue;
            if (semantic_param_publication_binding(ctx, child) != binding) return false;
            if (node->type == AST_ARRAY_ACCESS && ast_array_access_array(node) == child) continue;
            if (node->type == AST_RETURN && ast_return_value(node) == child) continue;
            if (node->type == AST_CALL && !row->collection_effect_present &&
                semantic_param_publication_nominal_result_complete(ctx, node) &&
                function_param_flow_claim_returned_only(claims, node)) {
                bool matched = false;
                for (size_t a = 0; a < ast_call_arg_count(node); a++) if (ast_call_argument(node, a) == child) {
                    matched = true;
                    bool depends = false, retains = true;
                    if (!semantic_param_publication_checked_argument(ctx, node, a) ||
                        !semantic_param_publication_checked_result_relation(ctx, node, a, &depends, &retains) ||
                        !depends || retains) return false;
                }
                if (!matched) return false;
                continue;
            }
            if (node->type != AST_CALL || ast_call_argument(node, 0) != child) return false;
            if (ast_call_arg_count(node) == 1 && !row->collection_effect_present &&
                semantic_stdlib_array_argument_preserves_elements(node, 0, ctx)) continue;
            if (!semantic_param_publication_private_array_push(ctx, node, routine) ||
                !row->collection_effect_present || row->collection_effect_kind != PGY_COLLECTION_EFFECT_SHALLOW_MUTATION ||
                row->collection_effect_receiver != binding || row->collection_effect_source != 0) return false;
        }
    }
    return true;
}

static bool
function_param_flow_string_result_formals_current(SemanticContext *ctx,
    const ASTNode *call, bool allow_result_lane, bool require_result_lane,
    StringResultFlowView *view)
{
    if (view != NULL) memset(view, 0, sizeof(*view));
    if (ctx == NULL || ctx->has_error || call == NULL || call->type != AST_CALL
        || !semantic_param_publication_inputs_ready(ctx)
        || ctx->function_param_flow_summaries == NULL
        || !ctx->function_param_flow_summaries->validating_current
        || ctx->function_param_flow_summaries->failed
        || ctx->function_param_flow_summaries->solving)
        return false;
    FunctionParamFlowSummaryStore *store = ctx->function_param_flow_summaries;
    const Type *type = NULL;
    ASTNode *decl = semantic_param_publication_declared_result(ctx, call, &type);
    FunctionParamFlowProgramPointIndex *index = decl == NULL
        ? NULL : function_param_flow_current_claim_index(ctx, decl);
    if (type != TYPE_STRING || index == NULL)
        return false;
    ASTNode *receiver = NULL;
    if (!semantic_param_publication_instance_receiver(ctx, call, &receiver)
        || (receiver != NULL && function_param_flow_receiver_readonly_current(
                store, (ASTNode *)call, false) == NULL))
        return false;
    bool saw_result_lane = false;
    for (size_t a = 0; a < ast_call_arg_count(call); a++) {
        size_t formal = SIZE_MAX, at = SIZE_MAX;
        ASTNode *argument = ast_call_argument(call, a);
        if (!semantic_param_publication_checked_argument(ctx, call, a)
            || !semantic_param_publication_formal_for_actual(
                ctx, call, a, &formal))
            return false;
        for (size_t e = 0; e < store->count; e++)
            if (store->entries[e].function_decl == decl
                && store->entries[e].param_index == formal)
                at = e;
        if (at == SIZE_MAX
            || store->entries[at].state != FUNCTION_PARAM_FLOW_COMPLETE
            || store->entries[at].analysis_unsupported
            || store->entries[at].returned_backing_unproved
            || store->entries[at].returned_backing_pending)
            return false;
        unsigned outward_effects = SLOT_PARAM_SUMMARY_NONE;
        if (!function_param_flow_entry_outward_effects_current(
                store, at, &outward_effects)
            || !function_param_flow_output_current(store, at, false))
            return false;
        bool returned_non_scalar =
            !semantic_param_publication_value_is_physical_scalar(ctx, argument)
            && (outward_effects & SLOT_PARAM_SUMMARY_RETURN_ESCAPE) != 0;
        if (!returned_non_scalar)
            continue;
        bool result_lane = semantic_param_publication_result_lane_argument(
            ctx, call, a);
        if (!allow_result_lane || !result_lane)
            return false;
        saw_result_lane = true;
    }
    if (require_result_lane && !saw_result_lane)
        return false;
    if (view != NULL)
        *view = (StringResultFlowView){store, decl, index};
    return true;
}

bool function_param_flow_string_result_independent_replay(
    SemanticContext *ctx, const ASTNode *call)
{
    StringResultFlowView view;
    if (!function_param_flow_string_result_formals_current(
            ctx, call, false, false, &view))
        return false;
    FunctionParamFlowBackingFact *result = view.index->declared_result;
    if (result == NULL || result->epoch == 0 || !result->complete
        || result->pending || result->building || result->analysis_unsupported
        || !result->private_stores_closed || result->claims != view.index->claims
        || result->declared_result_type != TYPE_STRING)
        return false;
    uint32_t source = UINT32_MAX;
    return function_param_flow_string_result_source_current(
            ctx, call, &source)
        && source == 0;
}

bool function_param_flow_result_lane_string_owned_replay(
    SemanticContext *ctx, const ASTNode *call)
{
    return function_param_flow_string_result_formals_current(
        ctx, call, true, true, NULL);
}

/* A field-return link is not an independent String or an element cleanup
 * certificate. All admitted leaves must link to the same caller formal. */
bool function_param_flow_string_result_nonlocal_current(SemanticContext *ctx,
    const ASTNode *call, ASTNode *caller, size_t formal_ordinal)
{
    if (ctx == NULL || ctx->has_error || call == NULL || call->type != AST_CALL ||
        caller == NULL || !semantic_param_publication_inputs_ready(ctx) ||
        ctx->function_param_flow_summaries == NULL || ctx->function_param_flow_summaries->failed ||
        ctx->function_param_flow_summaries->solving ||
        !semantic_param_publication_checked_call(ctx, call) ||
        !function_param_flow_typed_expression_children_current(ctx, caller, call)) return false;
    FunctionParamFlowSummaryStore *store = ctx->function_param_flow_summaries;
    const Type *result_type = NULL;
    ASTNode *decl = semantic_param_publication_declared_result(ctx, call, &result_type), *receiver = NULL;
    FuncParam *caller_formal = ast_func_param(caller, formal_ordinal);
    uint32_t caller_binding = caller_formal == NULL ? 0 : ast_func_param_stable_id(caller_formal);
    if (decl == NULL || decl == caller || result_type != TYPE_STRING || caller_binding == 0 ||
        semantic_param_publication_direct_callee(ctx, call) != decl ||
        !semantic_param_publication_instance_receiver(ctx, call, &receiver) || receiver != NULL ||
        !function_param_flow_nonlocal_input_current(ctx, caller, formal_ordinal)) return false;
    FunctionParamFlowProgramPointIndex *index = function_param_flow_current_claim_index(ctx, decl);
    if (index == NULL || index->declared_result == NULL || index->declared_result->epoch == 0 ||
        !index->declared_result->complete || index->declared_result->pending ||
        index->declared_result->building || index->declared_result->analysis_unsupported ||
        index->declared_result->claims != index->claims ||
        index->declared_result->declared_result_type != TYPE_STRING) return false;
    const FunctionParamFlowIndexClaims *claims = index->claims;
    size_t reached = 0;
    for (size_t r = 0; r < claims->count; r++) {
        const FunctionParamFlowIndexClaim *row = &claims->rows[r];
        if (row->shape != AST_RETURN) continue;
        if (!row->execution_present) return false;
        if (!row->reachable) continue;
        ASTNode *value = ast_return_value(row->node), *returned_caller = NULL, *root = NULL;
        if (!row->semantic_promoted || !row->snapshot_semantic_complete ||
            semantic_param_publication_value(ctx, value).type != TYPE_STRING ||
            !semantic_param_publication_projection_root_current(ctx, value, &returned_caller, &root) ||
            returned_caller != decl || root == NULL) return false;
        uint32_t binding = ast_identifier_binding_syntax_id(root);
        size_t formal = SIZE_MAX;
        for (size_t p = 0; p < ast_func_param_count(decl); p++)
            if (binding != 0 && ast_func_param_stable_id(ast_func_param(decl, p)) == binding) formal = p;
        size_t entry_at = SIZE_MAX;
        for (size_t e = 0; e < store->count; e++)
            if (store->entries[e].function_decl == decl && store->entries[e].param_index == formal)
                entry_at = e;
        if (formal == SIZE_MAX || entry_at == SIZE_MAX) return false;
        const FunctionParamFlowSummaryEntry *entry = &store->entries[entry_at];
        if (!entry->output_dependencies_ready || entry->output_dependencies == NULL ||
            entry->output_count != ast_func_param_count(decl)) return false;
        for (size_t p = 0; p < entry->output_count; p++)
            if (entry->output_dependencies[p]) return false;
        unsigned outward_effects = SLOT_PARAM_SUMMARY_NONE;
        if (!function_param_flow_entry_outward_effects_current(store, entry_at,
                &outward_effects) ||
            entry->state != FUNCTION_PARAM_FLOW_COMPLETE || entry->analysis_unsupported ||
            entry->returned_backing_unproved || entry->returned_backing_pending ||
            (outward_effects & SLOT_PARAM_SUMMARY_RETURN_ESCAPE) == 0 ||
            (outward_effects & (SLOT_PARAM_SUMMARY_CALL_ESCAPE |
                SLOT_PARAM_SUMMARY_CHANNEL_ESCAPE)) != 0 ||
            (entry->mask & ~(SLOT_PARAM_SUMMARY_READ |
                SLOT_PARAM_SUMMARY_RETURN_ESCAPE |
                SLOT_PARAM_SUMMARY_CALL_ESCAPE |
                SLOT_PARAM_SUMMARY_CHANNEL_ESCAPE)) != 0 ||
            !function_param_flow_output_current(store, entry_at, false) ||
            !function_param_flow_nonlocal_input_current(ctx, decl, formal)) return false;
        ASTNode *argument = NULL;
        for (size_t a = 0; a < ast_call_arg_count(call); a++) {
            size_t selected = SIZE_MAX;
            if (!semantic_param_publication_checked_argument(ctx, call, a) ||
                !semantic_param_publication_formal_for_actual(ctx, call, a, &selected)) return false;
            if (selected == formal) {
                if (argument != NULL) return false;
                argument = ast_call_argument(call, a);
            }
        }
        ASTNode *actual_caller = NULL, *actual_root = NULL;
        if (argument == NULL || !semantic_param_publication_projection_root_current(ctx,
                argument, &actual_caller, &actual_root) || actual_caller != caller || actual_root == NULL ||
            ast_identifier_binding_syntax_id(actual_root) != caller_binding) return false;
        reached++;
    }
    return reached != 0 && function_param_flow_declared_result_frame_current(store, (ASTNode *)call, NULL) != NULL &&
        function_param_flow_backing_rows_current(store, decl) &&
        function_param_flow_nonlocal_input_current(ctx, caller, formal_ordinal);
}

bool function_param_flow_index_claim_record(SemanticContext *ctx,
    FunctionParamFlowProgramPointIndex *index, ASTNode *node)
{
    if (index->claims == NULL) index->claims = calloc(1, sizeof(*index->claims));
    if (index->claims == NULL) { function_param_flow_fail(ctx->function_param_flow_summaries, node, "index claim carrier allocation failed"); return false; }
    return function_param_flow_claim_record(ctx, index->claims, node);
}
bool function_param_flow_claim_record(SemanticContext *ctx,
    FunctionParamFlowIndexClaims *claims, ASTNode *node)
{
    return function_param_flow_claim_capture(ctx, claims, node, true);
}
bool function_param_flow_claim_record_ordinal(SemanticContext *ctx,
    FunctionParamFlowIndexClaims *claims, ASTNode *node, size_t *ordinal)
{
    if (ordinal == NULL ||
        !function_param_flow_claim_capture(ctx, claims, node, true)) return false;
    return function_param_flow_claim_find_ordinal(claims, node, ordinal) &&
        *ordinal != SIZE_MAX;
}

bool function_param_flow_call_argument_claim_current(
    const FunctionParamFlowIndexClaims *claims, size_t claim_ordinal,
    ASTNode *call, size_t argument_ordinal, ASTNode **callee,
    size_t *formal, bool *physical)
{
    if (callee == NULL || formal == NULL) return false;
    *callee = NULL;
    *formal = SIZE_MAX;
    if (physical != NULL) *physical = false;
    if (claims == NULL || claims->failed || claims->rows == NULL ||
        claim_ordinal >= claims->count || call == NULL ||
        call->type != AST_CALL) return false;
    const FunctionParamFlowIndexClaim *claim = &claims->rows[claim_ordinal];
    if (claim->node != call || claim->id == 0 ||
        claim->id != ast_node_stable_id(call) || claim->shape != AST_CALL ||
        !claim->semantic_promoted ||
        claim->call_argument_count != ast_call_arg_count(call) ||
        argument_ordinal >= claim->call_argument_count ||
        (claim->call_argument_count != 0 && claim->call_arguments == NULL))
        return false;
    const FunctionParamFlowCallArgumentClaim *argument =
        &claim->call_arguments[argument_ordinal];
    if (!argument->admitted ||
        ((argument->callee == NULL) != (argument->formal == SIZE_MAX)))
        return false;
    *callee = argument->callee;
    *formal = argument->formal;
    if (physical != NULL) *physical = argument->physical;
    return true;
}
