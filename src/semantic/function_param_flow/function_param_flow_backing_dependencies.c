#include "function_param_flow_backing_dependencies_shared.h"
#include "../array_storage_element_lifetime_owner.h"

bool function_param_flow_receiver_independent(ReturnedBacking *state, ASTNode *call)
{
    ASTNode *decl = function_param_flow_receiver_readonly_current(state->store, call, true), *receiver = NULL;
    if (decl == NULL || !semantic_param_publication_instance_receiver(state->store->ctx, call, &receiver)) return false;
    SemanticPublishedValue value = semantic_param_publication_value(state->store->ctx, receiver);
    size_t at = backing_node(state, call);
    if (at == SIZE_MAX || !value.ok || value.meta) return false;
    FunctionParamFlowBackingNode *row = &state->fact->nodes[at];
    uint32_t id = ast_node_stable_id(receiver), formal = ast_func_param_stable_id(ast_func_param(decl, 0));
    if (id == 0 || formal == 0 || (row->receiver != NULL
        && (row->receiver_summarized || row->receiver != receiver || row->receiver_id != id || row->receiver_type != value.type
            || row->receiver_callee_id != ast_node_stable_id(decl) || row->receiver_formal_id != formal))) return false;
    row->receiver = receiver; row->receiver_id = id; row->receiver_type = value.type;
    row->receiver_callee_id = ast_node_stable_id(decl); row->receiver_formal_id = formal;
    return true;
}

/* The method's summary for its receiver formal, once that summary is
 * complete: its entry, or SIZE_MAX. */
size_t function_param_flow_receiver_formal_summary(ReturnedBacking *state, ASTNode *decl)
{
    FunctionParamFlowSummaryStore *store = state->store;
    if (decl == NULL) return SIZE_MAX;
    if (!store->validating_current) (void)function_param_flow_summary_demand(&state->lookup, decl, 0);
    size_t index = function_param_flow_find(store, ast_node_stable_id(decl), 0);
    if (store->failed || index == SIZE_MAX) return SIZE_MAX;
    const FunctionParamFlowSummaryEntry *entry = &store->entries[index];
    if (entry->function_decl != decl || entry->analysis_unsupported ||
        (entry->state != FUNCTION_PARAM_FLOW_COMPLETE &&
         !(store->solving && entry->state == FUNCTION_PARAM_FLOW_EVALUATED)) ||
        entry->returned_backing_unproved || entry->returned_backing_pending ||
        !entry->output_dependencies_ready || entry->output_dependencies == NULL ||
        entry->output_count != ast_func_param_count(decl)) return SIZE_MAX;
    return index;
}

/* A receiver the method may change or keep follows the method's summary for
 * its receiver formal. The edge is recorded on the call's row so the currency
 * check revalidates it. Returns that summary's entry, or SIZE_MAX while it is
 * not complete; an unsupported summary makes the frame unsupported. */
size_t backing_receiver_summary(ReturnedBacking *state, ASTNode *call, ASTNode *receiver)
{
    ASTNode *decl = semantic_param_publication_direct_callee(state->store->ctx, call);
    SemanticPublishedValue value = semantic_param_publication_value(state->store->ctx, receiver);
    if (decl == NULL || !value.ok || value.meta) return SIZE_MAX;
    size_t index = function_param_flow_receiver_formal_summary(state, decl);
    if (index == SIZE_MAX) { (void)function_param_flow_receiver_unsupported(state, call, decl); return SIZE_MAX; }
    size_t at = backing_node(state, call);
    if (at == SIZE_MAX) return SIZE_MAX;
    FunctionParamFlowBackingNode *row = &state->fact->nodes[at];
    uint32_t id = ast_node_stable_id(receiver), formal = ast_func_param_stable_id(ast_func_param(decl, 0));
    if (id == 0 || formal == 0 || (row->receiver != NULL
        && (!row->receiver_summarized || row->receiver != receiver || row->receiver_id != id ||
            row->receiver_type != value.type || row->receiver_callee_id != ast_node_stable_id(decl) ||
            row->receiver_formal_id != formal))) return SIZE_MAX;
    row->receiver = receiver; row->receiver_id = id; row->receiver_type = value.type;
    row->receiver_callee_id = ast_node_stable_id(decl); row->receiver_formal_id = formal;
    row->receiver_summarized = true;
    return index;
}

FunctionParamFlowBackingBinding *backing_identifier_row(ReturnedBacking *state, ASTNode *value)
{
    FunctionParamFlowBackingBinding *row = backing_binding(state,
        semantic_param_publication_binding(state->store->ctx, value), false);
    if (row == NULL)
        row = backing_iteration_binding_row(state,
            semantic_param_publication_binding(state->store->ctx, value));
    if (row != NULL || !ast_identifier_binding_is_host_field(value)) return row;
    for (size_t p = 0; p < ast_func_param_count(state->decl); p++) {
        FuncParam *param = ast_func_param(state->decl, p);
        if (param != NULL && param->type == NULL && param->name != NULL && strcmp(param->name, "self") == 0)
            return backing_binding(state, ast_func_param_stable_id(param), false);
    }
    return NULL;
}

/* An enum value whose payloads hold no storage, such as a unit variant,
 * carries no backing, whether it is a variable or a variant constant. */
bool backing_storage_free_enum(ReturnedBacking *state, SemanticPublishedValue value)
{
    return value.ok && !value.meta && value.type != NULL && value.type->kind == TYPE_KIND_ENUM &&
        semantic_array_storage_plain_element(value.type, state->store->ctx);
}

/* A bare unit variant is bound to its enum's declaration (a payload variant
 * is a constructor), and holds no storage whatever the other variants do. */
bool backing_unit_variant(ReturnedBacking *state, SemanticPublishedValue value, uint32_t binding)
{
    ASTNode *decl = value.ok && !value.meta && value.type != NULL && value.type->kind == TYPE_KIND_ENUM
        ? semantic_find_enum_decl_by_name(state->store->ctx, value.type->name) : NULL;
    return decl != NULL && decl->type == AST_ENUM_DECL && binding != 0 && ast_node_stable_id(decl) == binding;
}

bool backing_path_merge(ReturnedBacking *state,
    FunctionParamFlowBackingBinding *binding,
    const FunctionParamFlowResultPath *path)
{
    if (state == NULL || binding == NULL ||
        !function_param_flow_result_path_valid(path) || !path->present) {
        if (state != NULL && state->fact != NULL) state->fact->complete = false;
        return false;
    }
    FunctionParamFlowResultPath before = {0};
    if (binding->origin_path != NULL) before = *binding->origin_path;
    else {
        binding->origin_path = calloc(1, sizeof(*binding->origin_path));
        if (binding->origin_path == NULL) {
            function_param_flow_fail(state->store, state->decl,
                "backing binding result path allocation failed");
            state->fact->complete = false;
            return false;
        }
    }
    if (!function_param_flow_result_path_join(binding->origin_path, path)) {
        state->fact->complete = false;
        return false;
    }
    bool changed = !function_param_flow_result_path_equal(&before,
        binding->origin_path);
    state->fact->changed |= changed &&
        binding->origin_read_epoch == state->fact->epoch;
    return true;
}

/* Control projection expands a for-loop into its header/body children, so the
 * loop node itself is not an executable step. Materialize the typed element
 * binding lazily when the first body identifier reads it. The sealed loop
 * claim and published element kind own whether this is a value or a backing
 * alias; a missing claim must not become a zero-origin default. A String
 * variable is a value that still names the text of an element, as a local
 * bound to `items[i]` does, so it keeps the Array's origin. */
FunctionParamFlowBackingBinding *backing_iteration_binding_row(
    ReturnedBacking *state, uint32_t binding)
{
    if (state == NULL || state->fact == NULL ||
        state->fact->claims == NULL || binding == 0)
        return NULL;
    ASTNode *loop = NULL;
    for (size_t c = 0; c < state->fact->claims->count; c++) {
        const FunctionParamFlowIndexClaim *claim =
            &state->fact->claims->rows[c];
        if (claim->id != binding || claim->shape != AST_FOR_LOOP)
            continue;
        if (loop != NULL) {
            state->fact->complete = false;
            return NULL;
        }
        loop = claim->node;
    }
    if (loop == NULL || loop->type != AST_FOR_LOOP ||
        ast_node_stable_id(loop) != binding || ast_for_variable(loop) == NULL) {
        return NULL;
    }
    bool shares = false, names_text = false;
    if (!semantic_param_publication_iteration_binding_shares_backing(
            state->store->ctx, loop, &shares, &names_text)) {
        state->fact->complete = false;
        return NULL;
    }
    FunctionParamFlowBackingBinding *row = backing_binding(state, binding,
        true);
    if (row == NULL)
        return NULL;
    row->local = true;
    ASTNode *iterable = ast_for_iterable(loop);
    if (iterable == NULL)
        return row;
    const uint64_t *bits = backing_origin(state, iterable);
    if (bits == NULL) {
        state->fact->complete = false;
        return NULL;
    }
    if ((!shares && !names_text) || !backing_any_origin(state, bits))
        return row;
    bool grew = backing_merge(state->fact->origin_words, row->origins, bits);
    state->fact->changed |= grew &&
        row->origin_read_epoch == state->fact->epoch;
    FunctionParamFlowResultPath element_path = {.present = true};
    return backing_path_merge(state, row, &element_path) ? row : NULL;
}

static bool backing_path_concatenate(const FunctionParamFlowResultPath *outer,
    const FunctionParamFlowResultPath *inner,
    FunctionParamFlowResultPath *result)
{
    function_param_flow_result_path_clear(result);
    if (result == NULL ||
        !function_param_flow_result_path_valid(outer) ||
        !function_param_flow_result_path_valid(inner) ||
        !outer->present || !inner->present || outer->branch_count != 0 ||
        outer->count > FUNCTION_PARAM_FLOW_RESULT_PATH_LIMIT - inner->count)
        return false;
    *result = *inner;
    if (inner->count != 0)
        memmove(&result->fields[outer->count], result->fields,
            inner->count * sizeof(*result->fields));
    if (outer->count != 0)
        memcpy(result->fields, outer->fields,
            outer->count * sizeof(*result->fields));
    result->count = outer->count + inner->count;
    return true;
}

bool backing_member_origin_path(ReturnedBacking *state, ASTNode *member,
    FunctionParamFlowResultPath *path, bool *current, bool *carries)
{
    function_param_flow_result_path_clear(path);
    if (current != NULL) *current = false;
    if (carries != NULL) *carries = false;
    if (state == NULL || member == NULL || member->type != AST_MEMBER_ACCESS ||
        path == NULL || current == NULL || carries == NULL) return false;
    ASTNode *caller = NULL, *receiver = NULL, *root = NULL;
    SemanticPublishedSelectedField field = {0};
    if (!semantic_param_publication_member_projection_field_current(
            state->store->ctx, member, &caller, &receiver, &root, &field) ||
        caller != state->decl || receiver == NULL || root == NULL ||
        root->type != AST_IDENTIFIER || field.field_id == 0)
        return true;
    uint32_t binding = semantic_param_publication_binding(
        state->store->ctx, root);
    FunctionParamFlowBackingBinding *row =
        backing_identifier_row(state, root);
    FunctionParamFlowResultPath selected = {0};
    if (binding == 0 || row == NULL || row->origin_path == NULL ||
        !row->origin_path->present ||
        !function_param_flow_place_path_current(state->store->ctx, state->decl,
            member, binding, &selected) || !selected.present)
        return true;
    *current = true;
    return function_param_flow_result_path_select(row->origin_path,
        &selected, path, carries);
}

bool backing_value_origin_path(ReturnedBacking *state, ASTNode *value,
    FunctionParamFlowResultPath *path)
{
    function_param_flow_result_path_clear(path);
    if (state == NULL || value == NULL || path == NULL) return false;
    const uint64_t *bits = backing_origin(state, value);
    if (bits == NULL) return false;
    if (!backing_any_origin(state, bits)) return true;
    if (value == state->loan_seed) {
        path->present = true;
        return true;
    }
    if (value->type == AST_IDENTIFIER) {
        FunctionParamFlowBackingBinding *row =
            backing_identifier_row(state, value);
        if (row == NULL || row->origin_path == NULL ||
            !row->origin_path->present) return false;
        *path = *row->origin_path;
        return true;
    }
    size_t at = backing_node(state, value);
    if (at == SIZE_MAX) return false;
    FunctionParamFlowBackingNode *row = &state->fact->nodes[at];
    if (row->origin_path_epoch != state->fact->epoch ||
        row->origin_path == NULL || !row->origin_path->present) return false;
    *path = *row->origin_path;
    return true;
}

bool backing_node_origin_path_publish(ReturnedBacking *state, size_t at,
    const FunctionParamFlowResultPath *path)
{
    if (state == NULL || state->fact == NULL || at >= state->fact->node_count ||
        !function_param_flow_result_path_valid(path) || !path->present)
        return false;
    FunctionParamFlowBackingNode *row = &state->fact->nodes[at];
    if (row->origin_path == NULL) {
        row->origin_path = malloc(sizeof(*row->origin_path));
        if (row->origin_path == NULL) {
            function_param_flow_fail(state->store, state->decl,
                "backing node result path allocation failed");
            state->fact->complete = false;
            return false;
        }
    }
    *row->origin_path = *path;
    row->origin_path_epoch = state->fact->epoch;
    return true;
}

static bool backing_store_restores_loan_owner(ReturnedBacking *state,
    ASTNode *target, const uint64_t *origins, ASTNode *carrier)
{
    if (state == NULL || state->loan_seed == NULL ||
        !state->loan_owner_path_current || state->loan_restore_owner_id == 0 ||
        target == NULL || origins == NULL || carrier == NULL ||
        !backing_any_origin(state, origins) || state->consumer == NULL ||
        state->consumer->type != AST_ASSIGNMENT ||
        ast_assignment_target(state->consumer) != target ||
        ast_assignment_value(state->consumer) != carrier)
        return false;
    FunctionParamFlowResultPath target_path = {0};
    if (!function_param_flow_place_path_current(state->store->ctx,
            state->decl, target, state->loan_restore_owner_id, &target_path) ||
        !target_path.present ||
        !function_param_flow_result_path_equal(
            &target_path, &state->loan_owner_path))
        return false;
    return true;
}

void backing_store(ReturnedBacking *state, ASTNode *target, const uint64_t *origins, bool replacement,
    ASTNode *carrier)
{
    /* A stored value carrying none of this frame's origins moves no backing. */
    if (!backing_any_origin(state, origins)) return;
    uint32_t place = function_param_flow_backing_place(state, target);
    FunctionParamFlowBackingBinding *row = backing_binding(state, place, false);
    if (row == NULL) { backing_effect_carried(state, origins, SLOT_PARAM_SUMMARY_CALL_ESCAPE, carrier); state->fact->complete = false; return; }
    FunctionParamFlowResultPath target_path = {.present = true};
    FunctionParamFlowResultPath carrier_path = {.present = true};
    FunctionParamFlowResultPath stored_path = {0};
    FunctionParamFlowResultPath selected = {0};
    if (function_param_flow_place_path_current(state->store->ctx, state->decl,
            target, place, &selected) && selected.present)
        target_path = selected;
    if (carrier != NULL &&
        !backing_value_origin_path(state, carrier, &carrier_path)) {
        state->fact->complete = false;
        return;
    }
    if (!backing_path_concatenate(&target_path, &carrier_path,
            &stored_path)) {
        state->fact->complete = false;
        return;
    }
    if (!replacement) row->destination_read_epoch = state->fact->epoch;
    bool output = false;
    for (size_t w = 0; !replacement && w < state->fact->destination_words; w++) output |= row->destinations[w] != 0;
    for (size_t p = 0; !replacement && p < state->fact->origin_count; p++) if ((origins[p / 64] & (UINT64_C(1) << (p % 64))) != 0)
        backing_merge(state->fact->destination_words, &state->fact->outputs[p * state->fact->destination_words], row->destinations);
    bool restores_loan_owner = backing_store_restores_loan_owner(state,
        target, origins, carrier);
    if (output && !restores_loan_owner &&
        !backing_origins_held(state, origins, row->origins)) {
        backing_effect_carried(state, origins, SLOT_PARAM_SUMMARY_CALL_ESCAPE, carrier);
    }
    /* A by-value or own parameter is this call's storage, as a local is: a
     * write through it (an inout argument) keeps the backing in the frame,
     * and a later return or escape of the parameter carries it. A declared
     * result frame keeps its parameters free of origins. */
    bool owned_parameter = false;
    for (size_t p = 0; !row->local && !state->checking_declared_result &&
         p < ast_func_param_count(state->decl); p++) {
        FuncParam *param = ast_func_param(state->decl, p);
        if (param != NULL && ast_func_param_stable_id(param) == row->binding &&
            (param->mode == PARAM_MODE_DEFAULT || param->mode == PARAM_MODE_OWN)) owned_parameter = true;
    }
    if (row->local || replacement || owned_parameter) {
        bool grew = backing_merge(state->fact->origin_words, row->origins, origins);
        state->fact->changed |= grew && row->origin_read_epoch == state->fact->epoch;
        if (!backing_path_merge(state, row, &stored_path)) return;
    }
    else if (!output) { backing_effect_carried(state, origins, SLOT_PARAM_SUMMARY_CALL_ESCAPE, carrier); state->fact->complete = false; }
}
