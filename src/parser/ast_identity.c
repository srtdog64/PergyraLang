#include "ast_identity_shared.h"

void
ast_collect_listed(AstIdentityState *state, ASTNode *node)
{
    bool listed = false;
    for (size_t i = 0; i < state->collect_count && !listed; i++)
        listed = node->stable_id != 0 && state->collect_ids[i] == node->stable_id;
    if (!listed)
        return;
    if (state->collected_count == state->collected_capacity) {
        size_t capacity = state->collected_capacity == 0 ? 8 : state->collected_capacity * 2;
        ASTNode **grown = realloc(state->collected, capacity * sizeof(*grown));
        if (grown == NULL) {
            state->exhausted = true;
            return;
        }
        state->collected = grown;
        state->collected_capacity = capacity;
    }
    state->collected[state->collected_count++] = node;
}

uint32_t
ast_take_stable_id(AstIdentityState *next_id)
{
    if (next_id == NULL || next_id->exhausted)
        return 0;
    if (next_id->next_id == 0 || next_id->next_id > UINT32_MAX) {
        next_id->exhausted = true;
        return 0;
    }
    return (uint32_t)next_id->next_id++;
}

uint32_t
ast_complete_id(AstIdentityState *state, uint32_t existing)
{
    if (state->inspect_only) {
        if (existing >= state->next_id)
            state->next_id = (uint64_t)existing + 1;
        return existing;
    }
    return state->preserve_existing && existing != 0
        ? existing : ast_take_stable_id(state);
}

void
ast_assign_array(ASTNode **nodes, size_t count, AstIdentityState *next_id)
{
    for (size_t i = 0; i < count; i++)
        ast_assign_node(nodes != NULL ? nodes[i] : NULL, next_id);
}

void
ast_assign_generic_params(GenericParams *params, AstIdentityState *next_id)
{
    if (params == NULL)
        return;
    for (size_t i = 0; i < params->count; i++) {
        GenericParam *param = params->params != NULL ? params->params[i] : NULL;
        if (param == NULL)
            continue;
        ast_assign_node(param->constraint, next_id);
        ast_assign_node(param->default_type, next_id);
    }
}

void
ast_assign_where_clause(WhereClause *where, AstIdentityState *next_id)
{
    if (where == NULL)
        return;
    for (size_t i = 0; i < where->count; i++) {
        TypeConstraint *constraint =
            where->constraints != NULL ? where->constraints[i] : NULL;
        if (constraint == NULL)
            continue;
        ast_assign_array(constraint->bounds, constraint->bound_count, next_id);
    }
}

void
ast_assign_params(FuncParam **params, size_t count, AstIdentityState *next_id)
{
    for (size_t i = 0; i < count; i++) {
        FuncParam *param = params != NULL ? params[i] : NULL;
        if (param == NULL)
            continue;
        if (next_id == NULL || next_id->exhausted)
            return;
        if (next_id->param_count == next_id->param_capacity) {
            size_t capacity = next_id->param_capacity == 0
                ? 16 : next_id->param_capacity;
            FuncParam **grown;

            if (next_id->param_capacity != 0
                && capacity > SIZE_MAX / 2) {
                next_id->exhausted = true;
                return;
            }
            if (next_id->param_capacity != 0)
                capacity *= 2;
            if (capacity > SIZE_MAX / sizeof(*grown)) {
                next_id->exhausted = true;
                return;
            }
            grown = realloc(next_id->params, capacity * sizeof(*grown));
            if (grown == NULL) {
                next_id->exhausted = true;
                return;
            }
            next_id->params = grown;
            next_id->param_capacity = capacity;
        }
        next_id->params[next_id->param_count++] = param;
        ast_assign_node(param->type, next_id);
        ast_assign_node(param->default_value, next_id);
    }
}

void
ast_assign_fields(ClassField **fields, size_t count, AstIdentityState *next_id)
{
    for (size_t i = 0; i < count; i++) {
        ClassField *field = fields != NULL ? fields[i] : NULL;
        if (field == NULL)
            continue;
        field->stable_id = ast_complete_id(next_id, field->stable_id);
        ast_assign_node(field->type, next_id);
    }
}

void
ast_assign_enum_variant_params(ASTNode *node, AstIdentityState *next_id)
{
    if (node == NULL || node->type != AST_ENUM_DECL)
        return;
    for (size_t i = 0; i < node->data.enum_decl.variant_count; i++) {
        ASTNode **params = node->data.enum_decl.variant_params != NULL
            ? node->data.enum_decl.variant_params[i]
            : NULL;
        size_t count = node->data.enum_decl.variant_param_counts != NULL
            ? node->data.enum_decl.variant_param_counts[i]
            : 0;
        ast_assign_array(params, count, next_id);
    }
}

void
ast_assign_decl_methods(ASTNode *node, AstIdentityState *next_id)
{
    ASTNode **methods = NULL;
    size_t method_count = 0;

    if (node == NULL)
        return;

    switch (node->type) {
    case AST_CLASS_DECL:
        methods = node->data.class_decl.methods;
        method_count = node->data.class_decl.method_count;
        break;
    case AST_ENUM_DECL:
        methods = node->data.enum_decl.methods;
        method_count = node->data.enum_decl.method_count;
        break;
    case AST_ABILITY_DECL:
        methods = node->data.ability_decl.methods;
        method_count = node->data.ability_decl.method_count;
        break;
    case AST_IMPL_ABILITY:
        methods = node->data.impl_ability.methods;
        method_count = node->data.impl_ability.method_count;
        break;
    case AST_PARTY_DECL:
        methods = node->data.party_decl.methods;
        method_count = node->data.party_decl.method_count;
        break;
    case AST_ROSTER_DECL:
        methods = node->data.roster_decl.methods;
        method_count = node->data.roster_decl.method_count;
        break;
    case AST_WORLD_DECL:
        methods = node->data.world_decl.methods;
        method_count = node->data.world_decl.method_count;
        break;
    case AST_RELATION_DECL:
        methods = node->data.relation_decl.methods;
        method_count = node->data.relation_decl.method_count;
        break;
    case AST_EFFECT_DECL:
        methods = node->data.effect_decl.methods;
        method_count = node->data.effect_decl.method_count;
        break;
    case AST_ZONE_DECL:
        methods = node->data.zone_decl.methods;
        method_count = node->data.zone_decl.method_count;
        break;
    default:
        return;
    }

    ast_assign_array(methods, method_count, next_id);
}
