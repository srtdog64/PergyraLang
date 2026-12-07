#include "collection_ownership_source_snapshot_shared.h"

static const ASTNode *collection_source_place_parent(const ASTNode *place)
{
    return place != NULL && place->type == AST_MEMBER_ACCESS ? ast_member_object(place) :
        place != NULL && place->type == AST_ARRAY_ACCESS ? ast_array_access_array(place) : NULL;
}

bool collection_source_place_binding(const ASTNode *place, uint32_t *binding)
{
    const ASTNode *slow = place, *fast = place;
    while (fast != NULL && collection_source_place_parent(fast) != NULL) {
        slow = collection_source_place_parent(slow);
        fast = collection_source_place_parent(collection_source_place_parent(fast));
        if (slow == fast) return false;
    }
    const ASTNode *parent;
    while ((parent = collection_source_place_parent(place)) != NULL) place = parent;
    *binding = place != NULL && place->type == AST_IDENTIFIER ? ast_identifier_binding_syntax_id(place) :
        place != NULL && place->type == AST_LET_DECL ? ast_node_stable_id(place) : 0;
    return true;
}

static bool collection_source_evaluation_current(const PgyCollectionEffectSnapshot *s,
    uint32_t caller_id, const ASTNode *value, bool standalone)
{
    if (s == NULL || s->refs == 0 || s->source_use_count != s->sealed_source_uses ||
        s->string_definition_count != s->sealed_string_definitions ||
        s->nonowner_risk_count != s->sealed_nonowner_risks ||
        s->permanent_element_count != s->sealed_permanent_elements ||
        s->independent_string_result_count != s->sealed_independent_string_results) return false;
    for (size_t p = 0; standalone && p < s->permanent_element_count; p++)
        if (!semantic_indexed_string_permanent_source_evaluation(s->permanent_elements[p], caller_id, value)) return false;
    for (size_t u = 0; u < s->string_definition_count; u++) {
        const IndexedStringDefinitionRecipe *r = s->string_definitions[u];
        if (r == NULL || r->assignment_count == SIZE_MAX ||
            r->assignment_count != r->sealed_assignments ||
            r->assignment_count > r->assignment_capacity ||
            (r->assignment_count != 0 && r->assignments == NULL)) return false;
        /* A definition RHS has its own exact statement/place/value join
         * below. Only a standalone root is checked as a bare evaluation. */
        for (size_t input = 0; standalone && input <= r->assignment_count; input++) {
            const IndexedStringResultInputs *inputs = input == 0 ? &r->birth.named_inputs :
                &r->assignments[input - 1].rhs.named_inputs;
            if (!semantic_indexed_string_result_inputs_source_evaluation(inputs,
                    caller_id, value)) return false;
        }
        /* A call actual or binary child is not a standalone executable root.
         * Assignment targets are checked separately by the definition role. */
        if (value != NULL && value->type == AST_IDENTIFIER &&
            ast_identifier_binding_syntax_id(value) == r->binding_id) return false;
    }
    for (size_t u = 0; u < s->nonowner_risk_count; u++) {
        const IndexedStringNonownerRisk *risk = s->nonowner_risks[u];
        if (risk == NULL || risk->terminal_count != risk->sealed_terminals ||
            risk->terminal_count > risk->terminal_capacity ||
            (risk->terminal_count != 0 && risk->terminals == NULL)) return false;
        if (value != NULL && value->type == AST_IDENTIFIER &&
            ast_identifier_binding_syntax_id(value) == risk->binding_id) return false;
        for (size_t t = 0; value != NULL && t < risk->terminal_count; t++)
            if (risk->terminals[t].call == value ||
                risk->terminals[t].call_id == ast_node_stable_id(value)) return false;
    }
    return true;
}

bool semantic_collection_effect_snapshot_source_evaluation(const PgyCollectionEffectSnapshot *s,
    uint32_t caller_id, const ASTNode *value)
{
    return collection_source_evaluation_current(s, caller_id, value, true);
}

bool semantic_collection_effect_snapshot_source_definition(const PgyCollectionEffectSnapshot *s,
    uint32_t caller_id, uint32_t binding_id, bool initialization,
    const ASTNode *statement, const ASTNode *place, const ASTNode *value,
    size_t *write_ordinal)
{
    bool independent = false;
    if (!collection_independent_role(s, caller_id, statement, value, initialization ? 0 : 1,
            initialization ? AST_LET_DECL : AST_ASSIGNMENT, &independent)) return false;
    if (independent && (statement == NULL || (initialization ? place != statement ||
            binding_id != ast_node_stable_id(statement) || ast_let_initializer(statement) != value :
            ast_assignment_target(statement) != place || ast_assignment_value(statement) != value))) return false;
    if (independent && !initialization && place != NULL && place->type == AST_IDENTIFIER &&
        binding_id != ast_identifier_binding_syntax_id(place)) return false;
    if (write_ordinal != NULL) *write_ordinal = SIZE_MAX;
    if (s == NULL || s->refs == 0 || s->source_use_count != s->sealed_source_uses ||
        s->string_definition_count != s->sealed_string_definitions ||
        s->nonowner_risk_count != s->sealed_nonowner_risks ||
        s->permanent_element_count != s->sealed_permanent_elements ||
        s->independent_string_result_count != s->sealed_independent_string_results) return false;
    if (!collection_source_evaluation_current(s, caller_id, value, false)) return false;
    if (s->source_use_count == 0 && s->nonowner_risk_count == 0 &&
        s->string_definition_count == 0 && s->permanent_element_count == 0 &&
        s->independent_string_result_count == 0) return true;
    uint32_t actual_binding = 0;
    if (!collection_source_place_binding(place, &actual_binding)) return false;
    size_t offset = 0, matched_write = SIZE_MAX;
    for (size_t u = 0; u < s->string_definition_count; u++) {
        const IndexedStringDefinitionRecipe *r = s->string_definitions[u];
        if (r == NULL || r->assignment_count != r->sealed_assignments ||
            r->assignment_count > r->assignment_capacity ||
            (r->assignment_count != 0 && r->assignments == NULL) ||
            r->assignment_count == SIZE_MAX ||
            offset > SIZE_MAX - 1 - r->assignment_count) return false;
        uint32_t statement_id = statement == NULL ? 0 : ast_node_stable_id(statement);
        bool protected_statement = statement != NULL &&
            (statement == r->declaration || statement_id == r->declaration_id);
        for (size_t a = 0; a < r->assignment_count; a++)
            if (statement != NULL && (statement == r->assignments[a].assignment ||
                statement_id == r->assignments[a].assignment_id)) protected_statement = true;
        bool protected_rhs = value != NULL && value->type == AST_IDENTIFIER &&
            ast_identifier_binding_syntax_id(value) == r->binding_id;
        if (binding_id == r->binding_id || actual_binding == r->binding_id ||
            protected_rhs || protected_statement) {
            if (caller_id != r->caller_id || binding_id != r->binding_id || actual_binding != r->binding_id)
                return false;
            if (initialization) {
                if (statement != r->declaration || statement_id != r->declaration_id ||
                    place != r->declaration || ast_node_stable_id(place) != r->declaration_id ||
                    value != r->birth.value || ast_node_stable_id(value) != r->birth.value_id ||
                    matched_write != SIZE_MAX) return false;
                matched_write = offset;
            } else {
                size_t matches = 0;
                for (size_t a = 0; a < r->assignment_count; a++) {
                    const IndexedStringDefinitionAssignment *row = &r->assignments[a];
                    if (statement == row->assignment && statement_id == row->assignment_id &&
                        place == row->target && ast_node_stable_id(place) == row->target_id &&
                        value == row->rhs.value && ast_node_stable_id(value) == row->rhs.value_id &&
                        row->binding_id == r->binding_id) {
                        matches++;
                        matched_write = offset + 1 + a;
                    }
                }
                if (matches != 1) return false;
            }
        }
        offset += 1 + r->assignment_count;
        for (size_t input = 0; input <= r->assignment_count; input++) {
            const IndexedStringResultInputs *inputs = input == 0 ? &r->birth.named_inputs :
                &r->assignments[input - 1].rhs.named_inputs;
            size_t count = 0, local = SIZE_MAX;
            if (!semantic_indexed_string_result_inputs_source_write_count(inputs, &count) ||
                count > SIZE_MAX - offset ||
                !semantic_indexed_string_result_inputs_source_definition(inputs,
                    caller_id, binding_id, initialization, statement, place, value, &local)) return false;
            if (local != SIZE_MAX) {
                if (local >= count) return false;
                /* Shared immutable proof inputs may name the same original
                 * birth. Every join must match; one actual write always uses
                 * its first stable ordinal, never a second permission. */
                if (matched_write == SIZE_MAX) matched_write = offset + local;
            }
            offset += count;
        }
    }
    for (size_t p = 0; p < s->permanent_element_count; p++) {
        const IndexedStringPermanentElementRecipe *recipe = s->permanent_elements[p];
        size_t count = 0, local = SIZE_MAX;
        if (!semantic_indexed_string_permanent_source_write_count(recipe, &count) ||
            count > SIZE_MAX - offset ||
            !semantic_indexed_string_permanent_source_definition(recipe,
                caller_id, binding_id, initialization, statement, place, value, &local)) return false;
        if (local != SIZE_MAX) {
            if (local >= count) return false;
            if (matched_write == SIZE_MAX) matched_write = offset + local;
        }
        offset += count;
    }
    for (size_t c = 0; c < s->caller_count; c++) {
        size_t count = s->callers[c].independent_string_write_count, local = SIZE_MAX;
        if (count > SIZE_MAX - offset) return false;
        if (independent && s->callers[c].decl_id == caller_id) {
            if (!function_param_flow_readfile_write_ordinal(s->claims[c], statement, &local) ||
                local == SIZE_MAX || local >= count) return false;
            if (matched_write == SIZE_MAX) matched_write = offset + local;
        }
        offset += count;
    }
    for (size_t u = 0; u < s->nonowner_risk_count; u++) {
        const IndexedStringNonownerRisk *r = s->nonowner_risks[u];
        if (r == NULL) return false;
        bool binding = binding_id == r->binding_id || actual_binding == r->binding_id;
        bool birth = value != NULL && (value == r->initializer || ast_node_stable_id(value) == r->initializer_id);
        if (!binding && !birth) continue;
        if (!initialization || caller_id != r->caller_id || binding_id != r->binding_id ||
            actual_binding != r->binding_id || place != r->definition || value != r->initializer ||
            ast_node_stable_id(place) != r->binding_id || ast_node_stable_id(value) != r->initializer_id) return false;
    }
    for (size_t u = 0; u < s->source_use_count; u++) {
        const IndexedStringFieldRecipe *r = s->source_uses[u];
        if (r == NULL) return false;
        bool root = binding_id == r->binding_id || actual_binding == r->binding_id;
        bool producer = value != NULL && (value == r->producer || ast_node_stable_id(value) == r->producer_id);
        if (root || (initialization && producer)) {
            if (!initialization || caller_id != r->caller_id || binding_id != r->binding_id ||
                actual_binding != r->binding_id || place != r->definition ||
                ast_node_stable_id(place) != r->definition_id || value != r->producer ||
                ast_node_stable_id(value) != r->producer_id) return false;
        }
        if (caller_id != r->producer_decl_id) continue;
        for (size_t t = 0; t < r->return_count; t++) {
            uint32_t formal = r->returns[t].formal_id;
            if (formal != 0 && (binding_id == formal || actual_binding == formal)) return false;
        }
    }
    if (write_ordinal != NULL) *write_ordinal = matched_write;
    return true;
}

bool semantic_collection_effect_snapshot_source_return(const PgyCollectionEffectSnapshot *s,
    uint32_t caller_id, const ASTNode *statement, const ASTNode *value)
{
    if (!collection_independent_role(s, caller_id, statement, value, 0, AST_RETURN, NULL)) return false;
    if (s == NULL || s->refs == 0 || s->source_use_count != s->sealed_source_uses ||
        s->string_definition_count != s->sealed_string_definitions ||
        s->nonowner_risk_count != s->sealed_nonowner_risks ||
        s->permanent_element_count != s->sealed_permanent_elements ||
        s->independent_string_result_count != s->sealed_independent_string_results ||
        !collection_independent_return_current(s, caller_id, statement, value)) return false;
    for (size_t p = 0; p < s->permanent_element_count; p++)
        if (!semantic_indexed_string_permanent_source_return(s->permanent_elements[p],
                caller_id, statement, value)) return false;
    for (size_t u = 0; u < s->string_definition_count; u++) {
        const IndexedStringDefinitionRecipe *r = s->string_definitions[u];
        if (r == NULL || r->assignment_count == SIZE_MAX ||
            r->assignment_count != r->sealed_assignments ||
            r->assignment_count > r->assignment_capacity ||
            (r->assignment_count != 0 && r->assignments == NULL) ||
            r->use_count != r->sealed_uses ||
            r->use_count > r->use_capacity ||
            (r->use_count != 0 && r->uses == NULL)) return false;
        for (size_t input = 0; input <= r->assignment_count; input++) {
            const IndexedStringResultInputs *inputs = input == 0 ? &r->birth.named_inputs :
                &r->assignments[input - 1].rhs.named_inputs;
            if (!semantic_indexed_string_result_inputs_source_return(inputs,
                    caller_id, statement, value)) return false;
        }
        bool returned_binding = value != NULL && value->type == AST_IDENTIFIER &&
            ast_identifier_binding_syntax_id(value) == r->binding_id;
        size_t matched = 0;
        for (size_t use_index = 0; use_index < r->use_count; use_index++) {
            const IndexedStringDefinitionUse *use = &r->uses[use_index];
            bool return_slot = use->sink == statement ||
                (statement != NULL && use->sink_id == ast_node_stable_id(statement));
            bool return_value = use->value == value ||
                (value != NULL && use->value_id == ast_node_stable_id(value));
            if (!return_slot && !return_value)
                continue;
            if (!returned_binding || caller_id != r->caller_id ||
                use->sink != statement ||
                use->sink_id != ast_node_stable_id(statement) ||
                use->value != value ||
                use->value_id != ast_node_stable_id(value) ||
                use->binding_id != r->binding_id ||
                use->actual_ordinal != SIZE_MAX ||
                statement == NULL || statement->type != AST_RETURN ||
                ast_return_value(statement) != value)
                return false;
            matched++;
        }
        if (returned_binding ? matched != 1 : matched != 0)
            return false;
    }
    for (size_t u = 0; u < s->nonowner_risk_count; u++) {
        const IndexedStringNonownerRisk *risk = s->nonowner_risks[u];
        if (risk == NULL || risk->terminal_count != risk->sealed_terminals ||
            risk->terminal_count > risk->terminal_capacity ||
            (risk->terminal_count != 0 && risk->terminals == NULL)) return false;
        if (value != NULL && value->type == AST_IDENTIFIER &&
            ast_identifier_binding_syntax_id(value) == risk->binding_id) return false;
        for (size_t t = 0; value != NULL && t < risk->terminal_count; t++) {
            const IndexedStringNonownerTerminal *terminal = &risk->terminals[t];
            if (terminal->call != value && terminal->call_id != ast_node_stable_id(value)) continue;
            if (caller_id != risk->caller_id || statement != terminal->statement || statement == NULL ||
                statement->type != AST_RETURN || ast_node_stable_id(statement) != terminal->statement_id ||
                value != terminal->call || ast_node_stable_id(value) != terminal->call_id ||
                ast_return_value(statement) != value) return false;
        }
    }
    for (size_t u = 0; u < s->source_use_count; u++) {
        const IndexedStringFieldRecipe *r = s->source_uses[u];
        if (r == NULL) return false;
        bool matched = false;
        for (size_t t = 0; t < r->return_count; t++) {
            const IndexedStringFieldReturn *ret = &r->returns[t];
            if (value == NULL || (value != ret->constructor && ast_node_stable_id(value) != ret->constructor_id)) continue;
            if (caller_id != r->producer_decl_id || value != ret->constructor ||
                ast_node_stable_id(value) != ret->constructor_id) return false;
            matched = true;
        }
        if (caller_id == r->producer_decl_id && !matched) return false;
    }
    return true;
}
