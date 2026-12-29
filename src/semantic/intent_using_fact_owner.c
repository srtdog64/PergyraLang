#include "type_checker/type_checker_internal.h"
#include "type_checker/type_checker_ability_match_internal.h"
#include "type_checker/type_checker_ability_ref_internal.h"
#include "type_checker/type_checker_intent_helpers_internal.h"
#include "type_checker/type_checker_module_contract_internal.h"
#include "type_checker/type_checker_intent_step_sequence_internal.h"
#include "diag_codes.h"
#include "type_checker/type_checker_intent_internal.h"

#include <string.h>
#include <stdlib.h>

/* The expression checker already recorded the resolved symbol's declaration.
 * Keep the checked identity while the binding scope and zone are both live. */
bool
intent_record_using(SemanticContext *ctx, ASTNode *intent, ASTNode *step,
                    size_t index, size_t count, ASTNode *zone, ASTNode *expr)
{
    PgyIntentUsingFact row = {
        .program_id = ast_node_stable_id(ctx->program_root),
        .intent_id = ast_node_stable_id(intent),
        .step_id = ast_node_stable_id(step),
        .step_index = index, .step_count = count,
        .kind = PGY_USING_NONE, .participant_index = SIZE_MAX
    };
    ast_intent_decl_involves(intent, &row.participant_count);
    if (!row.program_id || !row.intent_id || !row.step_id || index >= count)
        return false;
    if (expr != NULL) {
        if (ast_intent_step_derived_using_from_transfer(step))
            row.kind = PGY_USING_DERIVED_TRANSFER;
        else if (ast_intent_step_derived_using_from_where(step))
            row.kind = PGY_USING_DERIVED_WHERE;
        else if (expr->type != AST_IDENTIFIER || !ast_identifier_name(expr))
            return false;
        else if (zone == NULL && ast_intent_step_where_type(step) == NULL)
            row.kind = PGY_USING_OTHER;
        else {
            const char *name = ast_identifier_name(expr);
            ASTNode *value = find_intent_value_local(intent, name);
            Symbol *sym = scope_lookup(ctx->scope, name);
            uint32_t binding = ast_identifier_binding_syntax_id(expr);
            size_t n = 0;
            ASTNode **params = ast_intent_decl_involves(intent, &n);
            if (!binding || !sym || !sym->is_parameter || sym->decl_syntax_id != binding
                || !zone || zone->type != AST_ZONE_DECL || !ast_node_stable_id(zone)
                || intent_find_zone_decl_for_type(sym->type, ctx) != zone)
                return false;
            for (size_t j = 0; j < n; ++j) {
                ASTNode *param = params[j];
                const char *alias = ast_intent_involves_alias(param);
                if (ast_node_stable_id(param) != binding &&
                    (!alias || strcmp(alias, name) != 0))
                    continue;
                if (value || row.participant_index != SIZE_MAX || !alias ||
                    strcmp(alias, name) != 0 || ast_node_stable_id(param) != binding ||
                    intent_find_zone_decl_for_type(
                        intent_resolve_involves_type(param, ctx), ctx) != zone)
                    return false;
                row.participant_index = j;
            }
            if (value) {
                if (ast_node_stable_id(value) != binding)
                    return false;
                row.kind = PGY_USING_VALUE;
            } else {
                if (row.participant_index == SIZE_MAX || !ast_node_stable_id(expr))
                    return false;
                row.kind = PGY_USING_EXPLICIT_ZONE_READ;
                row.expression_id = ast_node_stable_id(expr);
                row.participant_decl_id = binding;
                row.zone_decl_id = ast_node_stable_id(zone);
            }
        }
    }
    size_t used = ctx->intent_using_count;
    if (index > used || used >= SIZE_MAX / sizeof(row))
        return false;
    for (size_t k = 0; k < used; ++k) {
        const PgyIntentUsingFact *old = &ctx->intent_using_facts[k];
        if (old->step_id == row.step_id ||
            (row.expression_id && old->expression_id == row.expression_id) ||
            (old->intent_id == row.intent_id) != (k >= used - index))
            return false;
    }
    if (used == ctx->intent_using_capacity) {
        size_t cap = used ? used * 2 : 8;
        if (cap > SIZE_MAX / sizeof(row))
            return false;
        PgyIntentUsingFact *next = realloc(ctx->intent_using_facts, cap * sizeof(row));
        if (!next)
            return false;
        ctx->intent_using_facts = next;
        ctx->intent_using_capacity = cap;
    }
    ctx->intent_using_facts[ctx->intent_using_count++] = row;
    return true;
}
