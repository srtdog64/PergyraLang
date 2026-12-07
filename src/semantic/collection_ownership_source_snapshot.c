#include "collection_ownership_source_snapshot_shared.h"

/* Pure intrinsic results are reusable. Their original role edges, however,
 * cannot be replaced by another original node or a foreign caller. */
bool collection_independent_role(const PgyCollectionEffectSnapshot *s,
    uint32_t caller, const ASTNode *parent, const ASTNode *value, size_t ordinal,
    ASTNodeType expected_parent, bool *matched)
{
    if (matched != NULL) *matched = false;
    if (s == NULL || s->independent_string_result_count != s->sealed_independent_string_results) return false;
    if (s->independent_string_result_count == 0) return true;
    bool sensitive_value = false, sensitive_parent = false;
    const FunctionParamFlowIndexClaims *owner = NULL;
    for (size_t c = 0; c < s->caller_count; c++) {
        if (s->callers[c].independent_string_result_count == 0) continue;
        const FunctionParamFlowIndexClaims *claims = s->claims[c];
        if (claims == NULL || claims->failed || claims->rows == NULL) return false;
        size_t next = claims->readfile_first_plus_one, visited = 0;
        while (next != 0) {
            if (next > claims->count || visited++ >= s->callers[c].independent_string_result_count) return false;
            const FunctionParamFlowIndexClaim *row = &claims->rows[next - 1];
            next = row->readfile_next_plus_one;
            if (!row->readfile_result) return false;
            bool source = value != NULL && (row->node == value || row->id == ast_node_stable_id(value));
            bool sink = parent != NULL && (row->node == parent || row->id == ast_node_stable_id(parent));
            if (!source && !sink) continue;
            if (s->callers[c].decl_id != caller ||
                !function_param_flow_readfile_claim_current(NULL, claims, row) ||
                (source && row->node != value) || (sink && row->node != parent) ||
                (owner != NULL && owner != claims)) return false;
            owner = claims;
            sensitive_value |= source;
            sensitive_parent |= sink;
        }
        if (visited != s->callers[c].independent_string_result_count) return false;
    }
    /* Also protect the reverse edge: an original role containing the issued
     * result cannot silently receive another actual value. */
    for (size_t c = 0; parent != NULL && c < s->caller_count; c++) {
        if (s->callers[c].decl_id != caller || s->callers[c].independent_string_result_count == 0) continue;
        const FunctionParamFlowIndexClaims *claims = s->claims[c];
        for (size_t r = 0; r < claims->count; r++) {
            const FunctionParamFlowIndexClaim *row = &claims->rows[r];
            if (row->node != parent && row->id != ast_node_stable_id(parent)) continue;
            if (ordinal >= row->child_count || row->child_claim_ordinals == NULL) continue;
            size_t child = row->child_claim_ordinals[ordinal];
            if (child >= claims->count || !claims->rows[child].readfile_result) continue;
            if (row->node != parent || s->callers[c].decl_id != caller ||
                (owner != NULL && owner != claims)) return false;
            owner = claims;
            sensitive_parent = true;
        }
    }
    if (!sensitive_value && !sensitive_parent) return true;
    if (matched != NULL) *matched = true;
    if (parent == NULL) return true; /* Value identity only; role checked by its caller. */
    if (owner == NULL || value == NULL || (expected_parent != 0 && parent->type != expected_parent)) return false;
    for (size_t r = 0; r < owner->count; r++) {
        const FunctionParamFlowIndexClaim *row = &owner->rows[r];
        if (row->node != parent || row->id != ast_node_stable_id(parent) || row->shape != parent->type ||
            ordinal >= row->child_count || row->children == NULL || row->child_ids == NULL ||
            row->child_claim_ordinals == NULL) continue;
        size_t child = row->child_claim_ordinals[ordinal];
        return child < owner->count && row->children[ordinal] == value &&
            row->child_ids[ordinal] == ast_node_stable_id(value) &&
            owner->rows[child].node == value && owner->rows[child].id == ast_node_stable_id(value);
    }
    return false;
}

/* A selected result's value may be reused, but an executable return still
 * belongs to its original statement even when the value wraps that result. */
bool collection_independent_return_current(const PgyCollectionEffectSnapshot *s,
    uint32_t caller_id, const ASTNode *statement, const ASTNode *value)
{
    if (value == NULL) return true;
    bool selected_caller = false;
    for (size_t c = 0; c < s->caller_count; c++) {
        if (s->callers[c].decl_id != caller_id ||
            s->callers[c].independent_string_result_count == 0) continue;
        if (selected_caller || statement == NULL || statement->type != AST_RETURN ||
            ast_node_stable_id(statement) == 0 || ast_node_stable_id(value) == 0 ||
            ast_return_value(statement) != value) return false;
        selected_caller = true;
        const FunctionParamFlowIndexClaims *claims = s->claims[c];
        if (claims == NULL || claims->failed || claims->rows == NULL) return false;
        bool found = false;
        for (size_t r = 0; r < claims->count; r++) {
            const FunctionParamFlowIndexClaim *row = &claims->rows[r];
            if (row->node != statement && row->id != ast_node_stable_id(statement)) continue;
            if (found || row->node != statement || row->id != ast_node_stable_id(statement) ||
                row->shape != AST_RETURN || !row->snapshot_complete || row->snapshot_active ||
                row->child_count != 1 || row->children == NULL || row->child_ids == NULL ||
                row->child_claim_ordinals == NULL || row->children[0] != value ||
                row->child_ids[0] != ast_node_stable_id(value) ||
                row->child_claim_ordinals[0] >= claims->count) return false;
            const FunctionParamFlowIndexClaim *child = &claims->rows[row->child_claim_ordinals[0]];
            if (child->node != value || child->id != row->child_ids[0] ||
                child->shape != value->type || !child->snapshot_complete || child->snapshot_active)
                return false;
            found = true;
        }
        if (!found) return false;
    }
    return true;
}

bool semantic_collection_effect_snapshot_source_occurrence(const PgyCollectionEffectSnapshot *s,
    uint32_t caller_id, const ASTNode *value, const ASTNode *execution_root, size_t *ordinal)
{
    if (ordinal == NULL) return false;
    *ordinal = SIZE_MAX;
    if (s == NULL || s->refs == 0 ||
        s->independent_string_result_count != s->sealed_independent_string_results ||
        s->caller_count != s->sealed_callers ||
        (s->caller_count != 0 && (s->callers == NULL || s->claims == NULL))) return false;
    size_t prefix = 0, selected = SIZE_MAX;
    for (size_t c = 0; c < s->caller_count; c++) {
        size_t count = 0, local = SIZE_MAX;
        if (!function_param_flow_readfile_claim_count(s->claims[c], &count) ||
            count != s->callers[c].independent_string_result_count ||
            count > SIZE_MAX - prefix ||
            !function_param_flow_readfile_occurrence_ordinal(s->claims[c], value, execution_root, &local)) return false;
        if (local != SIZE_MAX) {
            if (caller_id == 0 || s->callers[c].decl_id != caller_id ||
                selected != SIZE_MAX || local >= count) return false;
            selected = prefix + local;
        }
        prefix += count;
    }
    if (prefix != s->independent_string_result_count) return false;
    *ordinal = selected;
    return true;
}

/* The boundary already replayed shared claims. Per-use queries only consume
 * their membership and immutable admission edges, not another whole body. */
bool semantic_collection_effect_snapshot_source_root(const PgyCollectionEffectSnapshot *s,
    uint32_t caller_id, const ASTNode *root)
{
    if (s == NULL || s->refs == 0 || s->source_use_count != s->sealed_source_uses ||
        s->string_definition_count != s->sealed_string_definitions ||
        s->nonowner_risk_count != s->sealed_nonowner_risks ||
        s->permanent_element_count != s->sealed_permanent_elements ||
        s->independent_string_result_count != s->sealed_independent_string_results) return false;
    if ((s->source_use_count == 0 && s->nonowner_risk_count == 0 &&
            s->string_definition_count == 0 && s->permanent_element_count == 0 &&
            s->independent_string_result_count == 0) || root == NULL) return true;
    if (!collection_independent_role(s, caller_id, NULL, root, 0, 0, NULL)) return false;
    if (caller_id == 0 || ast_node_stable_id(root) == 0) return false;
    for (size_t p = 0; p < s->permanent_element_count; p++)
        if (!semantic_indexed_string_permanent_source_root(s->permanent_elements[p], caller_id, root)) return false;
    for (size_t c = 0; c < s->caller_count; c++) {
        if (s->callers[c].decl_id != caller_id) continue;
        const FunctionParamFlowIndexClaims *claims = s->claims[c];
        if (claims == NULL || claims->failed || claims->rows == NULL) return false;
        for (size_t r = 0; r < claims->count; r++) {
            const FunctionParamFlowIndexClaim *row = &claims->rows[r];
            if (row->node == root) return row->id == ast_node_stable_id(root) &&
                row->shape == root->type && row->snapshot_complete && !row->snapshot_active;
        }
        return false;
    }
    return true; /* No field permission: the visitor still checks global edges. */
}

bool semantic_collection_effect_snapshot_source_use(const PgyCollectionEffectSnapshot *s,
    uint32_t caller_id, const ASTNode *sink, size_t ordinal, const ASTNode *value)
{
    if (ordinal == SIZE_MAX || !collection_independent_role(s, caller_id, sink, value, ordinal + 1, AST_CALL, NULL)) return false;
    if (s == NULL || s->refs == 0 || s->source_use_count != s->sealed_source_uses ||
        s->string_definition_count != s->sealed_string_definitions ||
        s->nonowner_risk_count != s->sealed_nonowner_risks ||
        s->permanent_element_count != s->sealed_permanent_elements ||
        s->independent_string_result_count != s->sealed_independent_string_results ||
        sink == NULL || sink->type != AST_CALL || value == NULL) return false;
    for (size_t p = 0; p < s->permanent_element_count; p++)
        if (!semantic_indexed_string_permanent_source_use(s->permanent_elements[p],
                caller_id, sink, ordinal, value)) return false;
    uint32_t binding = 0;
    if (!collection_source_place_binding(value, &binding)) return false;
    for (size_t n = 0; n < s->string_definition_count; n++) {
        const IndexedStringDefinitionRecipe *r = s->string_definitions[n];
        if (r == NULL || r->use_count != r->sealed_uses || r->use_count > r->use_capacity ||
            (r->use_count != 0 && r->uses == NULL) || r->assignment_count == SIZE_MAX ||
            r->assignment_count != r->sealed_assignments ||
            r->assignment_count > r->assignment_capacity ||
            (r->assignment_count != 0 && r->assignments == NULL)) return false;
        for (size_t input = 0; input <= r->assignment_count; input++) {
            const IndexedStringResultInputs *inputs = input == 0 ? &r->birth.named_inputs :
                &r->assignments[input - 1].rhs.named_inputs;
            if (!semantic_indexed_string_result_inputs_source_use(inputs,
                    caller_id, sink, ordinal, value)) return false;
        }
        size_t matched = 0;
        bool slot_seen = false, value_seen = false;
        for (size_t u = 0; u < r->use_count; u++) {
            const IndexedStringDefinitionUse *use = &r->uses[u];
            bool slot = (use->sink == sink || use->sink_id == ast_node_stable_id(sink)) &&
                use->actual_ordinal == ordinal;
            bool source = use->value == value || use->value_id == ast_node_stable_id(value);
            slot_seen |= slot;
            value_seen |= source;
            if (!slot || !source) continue;
            if (++matched != 1 || caller_id != r->caller_id || use->sink != sink ||
                use->sink_id != ast_node_stable_id(sink) || use->value != value ||
                use->value_id != ast_node_stable_id(value) || use->value_shape != value->type ||
                use->binding_id != binding || binding != r->binding_id ||
                ordinal >= ast_call_arg_count(sink) || ast_call_argument(sink, ordinal) != value) return false;
        }
        if ((slot_seen || value_seen || binding == r->binding_id) &&
            (!slot_seen || !value_seen || matched != 1)) return false;
    }
    for (size_t n = 0; n < s->nonowner_risk_count; n++) {
        const IndexedStringNonownerRisk *risk = s->nonowner_risks[n];
        if (risk == NULL || risk->use_count != risk->sealed_uses || risk->use_count > risk->use_capacity ||
            (risk->use_count != 0 && risk->uses == NULL)) return false;
        if (binding == risk->binding_id) {
            size_t caller = 0, ignored = SIZE_MAX;
            for (; caller < s->caller_count; caller++) if (s->callers[caller].decl_id == caller_id) break;
            if (caller_id != risk->caller_id || caller == s->caller_count ||
                !semantic_collection_effect_snapshot_call(s, caller, sink, &ignored) ||
                ordinal >= ast_call_arg_count(sink) || ast_call_argument(sink, ordinal) != value) return false;
        }
        size_t matched = 0;
        bool slot_seen = false, value_seen = false;
        for (size_t u = 0; u < risk->use_count; u++) {
            const IndexedStringNonownerUse *use = &risk->uses[u];
            bool slot = (use->sink == sink || use->sink_id == ast_node_stable_id(sink)) && use->actual_ordinal == ordinal;
            bool source = use->value == value || use->value_id == ast_node_stable_id(value);
            slot_seen |= slot;
            value_seen |= source;
            if (!slot || !source) continue;
            if (++matched != 1 || caller_id != risk->caller_id || use->sink != sink ||
                use->sink_id != ast_node_stable_id(sink) || use->value != value ||
                use->value_id != ast_node_stable_id(value) || use->shape != value->type ||
                use->binding_id != ast_identifier_binding_syntax_id(value) ||
                ordinal >= ast_call_arg_count(sink) || ast_call_argument(sink, ordinal) != value) return false;
        }
        if ((slot_seen || value_seen) && (!slot_seen || !value_seen || matched != 1)) return false;
    }
    size_t matches = 0;
    for (size_t u = 0; u < s->source_use_count; u++) {
        const IndexedStringFieldRecipe *r = s->source_uses[u];
        if (r == NULL) return false;
        bool slot = (r->sink == sink || r->sink_id == ast_node_stable_id(sink)) && r->sink_ordinal == ordinal;
        bool source = r->value == value || r->value_id == ast_node_stable_id(value);
        if (!slot && !source) continue;
        if (!slot || !source || ++matches != 1) return false;
        if (!r->issued || r->caller_id != caller_id || r->sink != sink ||
            r->sink_id != ast_node_stable_id(sink) || r->value != value ||
            r->value_id != ast_node_stable_id(value) || ordinal >= ast_call_arg_count(sink) ||
            ast_call_argument(sink, ordinal) != value) return false;
    }
    return true;
}

bool semantic_collection_effect_snapshot_source_value(const PgyCollectionEffectSnapshot *s,
    uint32_t caller_id, const ASTNode *value)
{
    if (!collection_independent_role(s, caller_id, NULL, value, 0, 0, NULL)) return false;
    if (s == NULL || s->refs == 0 || s->source_use_count != s->sealed_source_uses ||
        s->string_definition_count != s->sealed_string_definitions ||
        s->nonowner_risk_count != s->sealed_nonowner_risks ||
        s->permanent_element_count != s->sealed_permanent_elements ||
        s->independent_string_result_count != s->sealed_independent_string_results || value == NULL) return false;
    for (size_t p = 0; p < s->permanent_element_count; p++)
        if (!semantic_indexed_string_permanent_source_value(s->permanent_elements[p], caller_id, value)) return false;
    for (size_t u = 0; u < s->string_definition_count; u++) {
        const IndexedStringDefinitionRecipe *r = s->string_definitions[u];
        if (r == NULL || r->claims == NULL || r->assignment_count == SIZE_MAX ||
            r->assignment_count != r->sealed_assignments ||
            r->assignment_count > r->assignment_capacity ||
            (r->assignment_count != 0 && r->assignments == NULL)) return false;
        for (size_t input = 0; input <= r->assignment_count; input++) {
            const IndexedStringResultInputs *inputs = input == 0 ? &r->birth.named_inputs :
                &r->assignments[input - 1].rhs.named_inputs;
            if (!semantic_indexed_string_result_inputs_source_value(inputs,
                    caller_id, value)) return false;
        }
        bool sensitive = value == r->declaration || value == r->birth.value ||
            ast_node_stable_id(value) == r->binding_id ||
            (value->type == AST_IDENTIFIER && ast_identifier_binding_syntax_id(value) == r->binding_id);
        if (!sensitive) continue;
        if (caller_id != r->caller_id) return false;
        bool matched = false;
        for (size_t c = 0; c < r->claims->count; c++) {
            const FunctionParamFlowIndexClaim *row = &r->claims->rows[c];
            if (row->node == value && row->id == ast_node_stable_id(value) && row->shape == value->type)
                matched = true;
        }
        if (!matched) return false;
    }
    for (size_t u = 0; u < s->nonowner_risk_count; u++) {
        const IndexedStringNonownerRisk *risk = s->nonowner_risks[u];
        if (risk == NULL || risk->claims == NULL || risk->use_count != risk->sealed_uses ||
            risk->use_count > risk->use_capacity || (risk->use_count != 0 && risk->uses == NULL)) return false;
        for (size_t i = 0; i < risk->use_count; i++) {
            const IndexedStringNonownerUse *use = &risk->uses[i];
            if (use->value != value && use->value_id != ast_node_stable_id(value)) continue;
            if (caller_id != risk->caller_id || use->value != value || use->value_id != ast_node_stable_id(value) ||
                use->shape != value->type || use->binding_id != ast_identifier_binding_syntax_id(value)) return false;
        }
        bool sensitive = value == risk->definition || value == risk->initializer ||
            ast_node_stable_id(value) == risk->binding_id || ast_node_stable_id(value) == risk->initializer_id ||
            (value->type == AST_IDENTIFIER && ast_identifier_binding_syntax_id(value) == risk->binding_id);
        if (!sensitive) continue;
        if (caller_id != risk->caller_id) return false;
        bool matched = false;
        for (size_t r = 0; r < risk->claims->count; r++) {
            const FunctionParamFlowIndexClaim *row = &risk->claims->rows[r];
            if (row->node == value && row->id == ast_node_stable_id(value) && row->shape == value->type)
                matched = true;
        }
        if (!matched) return false;
    }
    for (size_t u = 0; u < s->source_use_count; u++) {
        const IndexedStringFieldRecipe *r = s->source_uses[u];
        if (r == NULL) return false;
        if (r->value != value && r->value_id != ast_node_stable_id(value)) continue;
        if (!r->issued || r->caller_id != caller_id || r->value != value ||
            r->value_id != ast_node_stable_id(value) || value->type != AST_MEMBER_ACCESS) return false;
    }
    return true;
}
