#include "function_param_flow_consumer_navigation_shared.h"
#include "function_param_flow_closure_worklist.h"

/* Both projections contain the same origin. Preserve the exact common prefix
 * and the immediate sibling subtrees below it. This is the bounded union
 * needed by nominal results whose disjoint fields carry one input. */
bool function_param_flow_result_path_join(FunctionParamFlowResultPath *into,
    const FunctionParamFlowResultPath *from)
{
    if (into == NULL || !function_param_flow_result_path_valid(from) ||
        !function_param_flow_result_path_valid(into))
        return false;
    if (!from->present) return true;
    if (!into->present) {
        *into = *from;
        return true;
    }
    FunctionParamFlowResultPath left = *into;
    size_t common = left.count < from->count ? left.count : from->count;
    size_t at = 0;
    while (at < common && left.fields[at] == from->fields[at]) at++;
    common = at;

    function_param_flow_result_path_clear(into);
    into->present = true;
    into->count = common;
    if (common != 0)
        memcpy(into->fields, left.fields,
            common * sizeof(*into->fields));
    if (result_path_contributes_whole_prefix(&left, common) ||
        result_path_contributes_whole_prefix(from, common))
        return true;
    return result_path_add_below_prefix(into, &left, common) &&
        (into->branch_count == 0 ||
         result_path_add_below_prefix(into, from, common));
}

bool function_param_flow_result_path_prepend(uint32_t field,
    const FunctionParamFlowResultPath *inside,
    FunctionParamFlowResultPath *result)
{
    if (field == 0 || result == NULL ||
        !function_param_flow_result_path_valid(inside) || !inside->present ||
        inside->count >= FUNCTION_PARAM_FLOW_RESULT_PATH_LIMIT) return false;
    *result = *inside;
    if (inside->count != 0)
        memmove(&result->fields[1], result->fields,
            inside->count * sizeof(*result->fields));
    result->fields[0] = field;
    result->count = inside->count + 1;
    return true;
}

bool function_param_flow_result_path_select(
    const FunctionParamFlowResultPath *carrier,
    const FunctionParamFlowResultPath *selected,
    FunctionParamFlowResultPath *result, bool *carries)
{
    function_param_flow_result_path_clear(result);
    if (carries != NULL) *carries = false;
    if (result == NULL || carries == NULL ||
        !function_param_flow_result_path_valid(carrier) ||
        !function_param_flow_result_path_valid(selected) ||
        !carrier->present || !selected->present ||
        selected->branch_count != 0)
        return false;
    size_t common = carrier->count < selected->count
        ? carrier->count : selected->count;
    size_t at = 0;
    while (at < common && carrier->fields[at] == selected->fields[at]) at++;
    if (at != common) return true;
    if (selected->count > carrier->count && carrier->branch_count != 0) {
        uint32_t child = selected->fields[carrier->count];
        size_t branch = 0;
        while (branch < carrier->branch_count &&
            carrier->branch_fields[branch] < child) branch++;
        if (branch == carrier->branch_count ||
            carrier->branch_fields[branch] != child)
            return true;
        *carries = true;
        result->present = true;
        return true;
    }
    *carries = true;
    result->present = true;
    result->branch_count = carrier->branch_count;
    if (carrier->branch_count != 0)
        memcpy(result->branch_fields, carrier->branch_fields,
            carrier->branch_count * sizeof(*result->branch_fields));
    if (selected->count < carrier->count) {
        result->count = carrier->count - selected->count;
        memcpy(result->fields, &carrier->fields[selected->count],
            result->count * sizeof(*result->fields));
    }
    return true;
}

bool backing_fact_value_has_origin(FunctionParamFlowSummaryStore *store,
    const FunctionParamFlowBackingFact *fact, const ASTNode *value, bool *has)
{
    if (has != NULL) *has = false;
    if (store == NULL || fact == NULL || value == NULL || has == NULL ||
        fact->origin_count != 1 || fact->origin_words != 1) return false;
    SemanticPublishedValue published = semantic_param_publication_value(
        store->ctx, value);
    if (value->type == AST_STRING || value->type == AST_NUMBER ||
        value->type == AST_BOOLEAN || (published.ok &&
        (published.meta || published.origin_ready ||
         semantic_param_publication_value_is_physical_scalar(store->ctx,
            value)))) return true;
    if (value->type == AST_IDENTIFIER) {
        uint32_t binding = semantic_param_publication_binding(store->ctx, value);
        const FunctionParamFlowBackingBinding *found = NULL;
        for (size_t b = 0; binding != 0 && b < fact->binding_count; b++) {
            if (fact->bindings[b].binding != binding) continue;
            if (found != NULL) return false;
            found = &fact->bindings[b];
        }
        if (found == NULL || found->origins == NULL) {
            if (published.ok && !published.meta && published.type != NULL &&
                semantic_classify_ownership_type(published.type, store->ctx) ==
                    OWNERSHIP_TYPE_COPY_ONLY) return true;
            return false;
        }
        *has = (found->origins[0] & UINT64_C(1)) != 0;
        return true;
    }
    uint32_t id = ast_node_stable_id(value);
    const FunctionParamFlowBackingNode *found = NULL;
    for (size_t n = 0; id != 0 && n < fact->node_count; n++) {
        if (fact->nodes[n].node != value || fact->nodes[n].id != id) continue;
        if (found != NULL) return false;
        found = &fact->nodes[n];
    }
    if (found == NULL || found->origins == NULL) return false;
    *has = (found->origins[0] & UINT64_C(1)) != 0;
    return true;
}

bool function_param_flow_backing_value_origin_current(
    FunctionParamFlowSummaryStore *store,
    const FunctionParamFlowBackingFact *fact, const ASTNode *value,
    bool *has_origin)
{
    return backing_fact_value_has_origin(store, fact, value, has_origin);
}

static bool call_result_path(FunctionParamFlowSummaryStore *store,
    ASTNode *call, size_t actual_ordinal, FunctionParamFlowResultPath *path)
{
    function_param_flow_result_path_clear(path);
    if (store == NULL || store->failed || call == NULL || call->type != AST_CALL ||
        path == NULL || actual_ordinal >= ast_call_arg_count(call) ||
        !semantic_param_publication_checked_argument(store->ctx, call,
            actual_ordinal)) return false;
    ASTNode *callee = semantic_param_publication_callee(store->ctx, call,
        actual_ordinal);
    size_t formal = SIZE_MAX;
    if (callee == NULL || !semantic_param_publication_formal_for_actual(
            store->ctx, call, actual_ordinal, &formal) ||
        formal >= ast_func_param_count(callee))
        return false;
    size_t entry = function_param_flow_find(store, ast_node_stable_id(callee),
        formal);
    if (store->solving && entry != SIZE_MAX &&
        (store->entries[entry].state == FUNCTION_PARAM_FLOW_EVALUATED ||
         store->entries[entry].state == FUNCTION_PARAM_FLOW_COMPLETE)) {
        /* backing_origin already demanded this call edge in the same frame.
         * Register this projection as another read of that admitted entry,
         * without replaying its whole currentness graph a second time. */
        if (!function_param_flow_closure_read(store, entry)) return false;
    } else {
        SlotFunctionLookup lookup = {store->ctx, store->program_root};
        (void)function_param_flow_summary_for_call(&lookup, call,
            actual_ordinal);
        entry = function_param_flow_find(store, ast_node_stable_id(callee),
            formal);
    }
    if (store->failed || entry == SIZE_MAX ||
        (store->entries[entry].state != FUNCTION_PARAM_FLOW_EVALUATED &&
         store->entries[entry].state != FUNCTION_PARAM_FLOW_COMPLETE) ||
        store->entries[entry].returned_backing_unproved ||
        store->entries[entry].returned_backing_pending)
        return false;
    unsigned outward_effects = SLOT_PARAM_SUMMARY_NONE;
    if (!function_param_flow_entry_outward_effects_current(store, entry,
            &outward_effects))
        return false;
    if ((outward_effects & SLOT_PARAM_SUMMARY_RETURN_ESCAPE) == 0) return true;

    if (entry == SIZE_MAX || store->entries[entry].function_decl != callee ||
        store->entries[entry].analysis_unsupported ||
        store->entries[entry].returned_backing_unproved ||
        store->entries[entry].returned_backing_pending ||
        !store->entries[entry].output_dependencies_ready ||
        !store->entries[entry].result_path_ready ||
        !store->entries[entry].result_path.present)
        return false;
    *path = store->entries[entry].result_path;
    return true;
}

static bool backing_identifier_result_path(FunctionParamFlowSummaryStore *store,
    ASTNode *decl, const FunctionParamFlowBackingFact *fact,
    const ASTNode *value, const ASTNode *seed,
    const FunctionParamFlowResultPath *seed_path, size_t depth,
    FunctionParamFlowResultPath *path)
{
    uint32_t binding = semantic_param_publication_binding(store->ctx, value);
    ASTNode *definition = NULL;
    for (size_t p = 0; binding != 0 && p < ast_func_param_count(decl); p++) {
        FuncParam *formal = ast_func_param(decl, p);
        if (formal != NULL && ast_func_param_stable_id(formal) == binding) {
            path->present = true;
            return true;
        }
    }
    for (size_t c = 0; binding != 0 && c < fact->claims->count; c++) {
        const FunctionParamFlowIndexClaim *claim = &fact->claims->rows[c];
        if (claim->id == binding && claim->node != NULL &&
            claim->node->type == AST_LET_DECL) {
            if (definition != NULL) return false;
            definition = claim->node;
        }
        if (claim->node != NULL && claim->node->type == AST_ASSIGNMENT) {
            ASTNode *target = ast_assignment_target(claim->node);
            if (target != NULL && target->type == AST_IDENTIFIER &&
                semantic_param_publication_binding(store->ctx, target) == binding) {
                path->present = true;
                return true;
            }
        }
    }
    if (definition == NULL || ast_node_stable_id(definition) != binding) {
        path->present = true;
        return true;
    }
    ASTNode *initializer = ast_let_initializer(definition);
    return initializer != NULL && backing_value_result_path(store, decl, fact,
        initializer, seed, seed_path, depth + 1, path);
}

bool backing_value_result_path(FunctionParamFlowSummaryStore *store,
    ASTNode *decl, const FunctionParamFlowBackingFact *fact, const ASTNode *value,
    const ASTNode *seed, const FunctionParamFlowResultPath *seed_path,
    size_t depth, FunctionParamFlowResultPath *path)
{
    function_param_flow_result_path_clear(path);
    size_t bound = fact == NULL || store == NULL ? 0 :
        fact->node_count + fact->binding_count + store->count + 1;
    if (store == NULL || decl == NULL || fact == NULL || value == NULL ||
        path == NULL || bound < fact->node_count || depth > bound) return false;
    bool carries = false;
    if (!backing_fact_value_has_origin(store, fact, value, &carries)) return false;
    if (!carries) return true;
    if (value == seed) {
        if (!function_param_flow_result_path_valid(seed_path) ||
            !seed_path->present) return false;
        *path = *seed_path;
        return true;
    }
    if (value->type == AST_IDENTIFIER)
        return backing_identifier_result_path(store, decl, fact, value, seed,
            seed_path, depth, path);
    if (value->type == AST_CAST)
        return backing_value_result_path(store, decl, fact,
            ast_cast_operand((ASTNode *)value), seed, seed_path, depth + 1,
            path);
    if (value->type != AST_CALL) {
        /* A selector, array/tuple aggregate or unsupported value still has a
         * safe enclosure: its whole value. It grants no sibling distinction. */
        path->present = true;
        return true;
    }

    PublishedNode *published = publication_result_current(store->ctx, value);
    const SemanticNominalResultSnapshot *nominal = published != NULL
        ? published->nominal_result : NULL;
    if (nominal != NULL && semantic_nominal_result_snapshot_current(store->ctx,
            value, nominal) && nominal->field_count == ast_call_arg_count(value)) {
        for (size_t a = 0; a < nominal->field_count; a++) {
            ASTNode *argument = ast_call_argument(value, a);
            bool argument_carries = false;
            if (!backing_fact_value_has_origin(store, fact, argument,
                    &argument_carries)) return false;
            if (!argument_carries) continue;
            FunctionParamFlowResultPath inside, selected;
            if (!backing_value_result_path(store, decl, fact, argument, seed,
                    seed_path, depth + 1, &inside) || !inside.present ||
                !function_param_flow_result_path_prepend(
                    nominal->fields[a].field_id, &inside, &selected) ||
                !function_param_flow_result_path_join(path, &selected))
                return false;
        }
        if (path->present) return true;
    }

    ASTNode *direct = semantic_param_publication_direct_callee(store->ctx,
        value);
    if (direct != NULL) {
        for (size_t a = 0; a < ast_call_arg_count(value); a++) {
            ASTNode *argument = ast_call_argument(value, a);
            bool argument_carries = false;
            if (!backing_fact_value_has_origin(store, fact, argument,
                    &argument_carries)) return false;
            if (!argument_carries) continue;
            FunctionParamFlowResultPath selected;
            if (!call_result_path(store, (ASTNode *)value, a, &selected))
                return false;
            if (selected.present &&
                !function_param_flow_result_path_join(path, &selected))
                return false;
        }
        if (path->present) return true;
    }

    /* The frame says this call carries the origin, but no current exact result
     * mapping was available. Whole-result enclosure preserves fail-closed
     * behavior without inventing a field. */
    path->present = true;
    path->count = 0;
    return true;
}

bool function_param_flow_call_result_path_current(FunctionParamFlowSummaryStore *store,
    ASTNode *call, size_t actual_ordinal, FunctionParamFlowResultPath *path)
{
    return call_result_path(store, call, actual_ordinal, path);
}

static bool call_result_claim_rows_current(
    FunctionParamFlowSummaryStore *store, ASTNode *caller, ASTNode *call,
    FunctionParamFlowIndexClaims **claims_out, size_t *call_row_out,
    size_t *parent_row_out)
{
    if (store == NULL || store->failed || caller == NULL ||
        caller->type != AST_FUNC_DECL || call == NULL ||
        call->type != AST_CALL || claims_out == NULL || call_row_out == NULL ||
        parent_row_out == NULL || ast_node_stable_id(caller) == 0 ||
        ast_node_stable_id(call) == 0)
        return false;
    FunctionParamFlowProgramPointIndex *index = NULL;
    if (!function_param_flow_program_point_index_build(store, caller,
            &index) || index == NULL || index->function_decl != caller ||
        index->function_id != ast_node_stable_id(caller) ||
        index->claims == NULL)
        return false;
    FunctionParamFlowIndexClaims *claims = index->claims;
    size_t call_row = SIZE_MAX;
    for (size_t i = 0; i < claims->count; i++) {
        if (claims->rows[i].node != call) continue;
        if (call_row != SIZE_MAX ||
            claims->rows[i].id != ast_node_stable_id(call) ||
            claims->rows[i].shape != AST_CALL)
            return false;
        call_row = i;
    }
    if (call_row == SIZE_MAX) return false;
    size_t parent_row = function_param_flow_claim_parent_row(claims,
        call_row);
    if (parent_row >= claims->count) return false;
    *claims_out = claims;
    *call_row_out = call_row;
    *parent_row_out = parent_row;
    return true;
}

bool function_param_flow_call_result_consumed_current(
    FunctionParamFlowSummaryStore *store, ASTNode *caller, ASTNode *call)
{
    FunctionParamFlowIndexClaims *claims = NULL;
    size_t call_row = SIZE_MAX, parent_row = SIZE_MAX;
    if (!call_result_claim_rows_current(store, caller, call, &claims,
            &call_row, &parent_row))
        return false;
    (void)call_row;
    const FunctionParamFlowIndexClaim *parent = &claims->rows[parent_row];
    return parent->node != NULL && parent->shape == parent->node->type &&
        parent->shape != AST_BLOCK;
}

bool function_param_flow_call_result_argument_consumer_current(
    FunctionParamFlowSummaryStore *store, ASTNode *caller, ASTNode *call,
    ASTNode **consumer, size_t *actual_ordinal)
{
    if (consumer == NULL || actual_ordinal == NULL) return false;
    *consumer = NULL;
    *actual_ordinal = SIZE_MAX;
    FunctionParamFlowIndexClaims *claims = NULL;
    size_t call_row = SIZE_MAX, parent_row = SIZE_MAX;
    if (!call_result_claim_rows_current(store, caller, call, &claims,
            &call_row, &parent_row))
        return false;
    (void)call_row;
    const FunctionParamFlowIndexClaim *parent = &claims->rows[parent_row];
    ASTNode *outer = parent->node;
    if (outer == NULL || parent->shape != AST_CALL || outer->type != AST_CALL ||
        parent->id == 0 || parent->id != ast_node_stable_id(outer))
        return false;
    size_t found = SIZE_MAX;
    for (size_t a = 0; a < ast_call_arg_count(outer); a++) {
        if (ast_call_argument(outer, a) != call) continue;
        if (found != SIZE_MAX) return false;
        found = a;
    }
    if (found == SIZE_MAX ||
        !semantic_param_publication_checked_argument(store->ctx, outer, found))
        return false;
    *consumer = outer;
    *actual_ordinal = found;
    return true;
}

bool function_param_flow_call_result_restores_actual_current(
    FunctionParamFlowSummaryStore *store, ASTNode *caller, ASTNode *call,
    size_t actual_ordinal)
{
    if (store == NULL || caller == NULL || call == NULL ||
        call->type != AST_CALL || actual_ordinal >= ast_call_arg_count(call))
        return false;
    FunctionParamFlowIndexClaims *claims = NULL;
    size_t call_row = SIZE_MAX, parent_row = SIZE_MAX;
    if (!call_result_claim_rows_current(store, caller, call, &claims,
            &call_row, &parent_row))
        return false;
    (void)call_row;
    const FunctionParamFlowIndexClaim *parent = &claims->rows[parent_row];
    ASTNode *assignment = parent->node;
    if (assignment == NULL || parent->shape != AST_ASSIGNMENT ||
        assignment->type != AST_ASSIGNMENT ||
        ast_assignment_value(assignment) != call)
        return false;

    ASTNode *actual = ast_call_argument(call, actual_ordinal);
    ASTNode *target = ast_assignment_target(assignment);
    const ASTNode *actual_root = NULL;
    const ASTNode *target_root = NULL;
    if (actual == NULL || target == NULL ||
        !function_param_flow_loan_storage_root(store, claims, caller,
            actual, &actual_root) ||
        !function_param_flow_loan_storage_root(store, claims, caller,
            target, &target_root) ||
        actual_root == NULL || target_root == NULL)
        return false;
    uint32_t actual_binding = semantic_param_publication_binding(
        store->ctx, actual_root);
    if (actual_binding == 0 || actual_binding !=
            semantic_param_publication_binding(store->ctx, target_root))
        return false;

    FunctionParamFlowResultPath actual_path = {0};
    FunctionParamFlowResultPath target_path = {0};
    FunctionParamFlowResultPath returned_path = {0};
    bool actual_path_current = function_param_flow_place_path_current(
        store->ctx, caller, actual, actual_binding, &actual_path);
    bool target_path_current = function_param_flow_place_path_current(
        store->ctx, caller, target, actual_binding, &target_path);
    bool result_path_current = function_param_flow_call_result_path_current(
        store, call, actual_ordinal, &returned_path);
    return actual_path_current && target_path_current &&
        function_param_flow_result_path_equal(&actual_path, &target_path) &&
        result_path_current && returned_path.present &&
        returned_path.count == 0;
}
