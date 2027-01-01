/* Publish only heap-backed expressions whose entire value is independent.
 * An independent address alone is insufficient (literal or arena). */
#include "function_param_publication_internal.h"
#include "../call_handoff_rule.h"
#include "../indexed_string_borrow_owner.h"
#include "../string_lifetime.h"
#include "../../common/match_variant_policy.h"
#include "../type_checker/type_checker_internal.h"
#include <stdlib.h>
#include <string.h>

static bool heap_string(const SemanticContext *ctx, const PublishedNode *row)
{
    const ASTNode *expr = row->node;
    if (!row->value_present || row->value_type != TYPE_STRING || row->meta ||
        (expr->type != AST_BINARY && expr->type != AST_CALL)) return false;
    /* Both spellings copy their parts. Even the empty result is allocated
     * by the runtime. Neither a borrowed argument nor a name proves this. */
    if (expr->type == AST_CALL && row->stdlib && row->builtin == BUILTIN_NOT_BUILTIN &&
        !row->declaration && !row->value_binding && !row->declared_callable &&
        row->target_shape == AST_IDENTIFIER && row->argument_count == 2 && row->target_name &&
        (!strcmp(row->target_name, "StringJoin") || !strcmp(row->target_name, "Join"))) {
        bool depends, retained;
        for (size_t p = 0; p < 2; p++)
            if (!semantic_param_publication_checked_result_relation(ctx, expr, p,
                    &depends, &retained) || depends || retained) return false;
        return true;
    }
    if (!semantic_indexed_string_independent_result(expr, ctx)) return false;
    if (expr->type == AST_BINARY) return row->builtin_string_concat;
    if (row->builtin == BUILTIN_CLONE || row->builtin == BUILTIN_CONCAT ||
        row->builtin == BUILTIN_READ_FILE) return true;
    if (!row->target_name || row->builtin != BUILTIN_NOT_BUILTIN) return false;
    if (strcmp(row->target_name, "ToString") == 0)
        /* Both native runtimes allocate physical scalar conversions, including
         * Bool. ToString(String) is identity and is never independent. */
        return row->arguments && row->argument_count == 1 &&
            publication_physical_scalar(row->arguments[0].type);
    return pgy_call_handoff_string_result_fresh(row->target_name, (int)row->argument_count, "String");
}

static bool heap_operand(const PgyStringLifetime *facts, const ASTNode *node)
{
    return node && (pgy_string_site(facts, ast_node_stable_id(node)) & PGY_STRING_HEAP);
}

bool semantic_string_lifetime_collect(const SemanticContext *ctx,
    const PgyRegionEscapeFact *regions, size_t count, PgyStringLifetime *out)
{
    const FunctionParamPublicationStore *store = ctx->function_param_publications;
    if (!store) return false;
    out->sites = calloc(store->node_capacity, sizeof(*out->sites));
    if (!out->sites) return false;
    out->count = store->node_capacity;
    for (size_t i = 1; i < out->count; i++) {
        const PublishedNode *row = &store->nodes[i];
        if (!row->node) continue;
        if (row->id != i || ast_node_stable_id(row->node) != i) return false;
        if (heap_string(ctx, row)) out->sites[i] = PGY_STRING_HEAP;
        if (row->builtin == BUILTIN_TEXT_BUILDER_FINISH &&
            semantic_param_publication_checked_finish_independent(ctx, row->node))
            out->sites[i] |= PGY_STRING_RESULT_BUFFER;
    }
    for (size_t i = 1; i < out->count; i++) {
        const PublishedOwnedStringResult *result = store->nodes[i].owned_string_result;
        for (size_t k = 0; result != NULL && k < result->source_count; k++) {
            uint32_t id = result->sources[k].value.id;
            if (id != 0 && id < out->count && result->sources[k].value.node == store->nodes[id].node)
                out->sites[id] |= PGY_STRING_HANDED_ON;
        }
    }
    /* Arena lifetime already has an owner, even inside a heap expression. */
    for (size_t i = 0; i < count; i++) {
        uint32_t id = regions[i].allocation_site_id;
        if (id < out->count) out->sites[id] = 0;
    }
    for (size_t i = 1; i < out->count; i++) {
        const PublishedNode *row = &store->nodes[i];
        const ASTNode *expr = row->node;
        if (!expr) continue;
        if (row->value_present && row->physical_scalar) out->sites[i] |= PGY_STRING_SCALAR;
        if (row->value_present && row->string_value) out->sites[i] |= PGY_STRING_VALUE;
        if (expr->type == AST_MEMBER_ACCESS &&
            semantic_param_publication_checked_unit_enum_selection(ctx, expr))
            out->sites[i] |= PGY_STRING_INERT_VALUE;
        if (expr->type == AST_BINARY) {
            PgyTokenType op = ast_binary_operator(expr).type;
            if (!row->builtin_string_concat && op != TOKEN_EQUAL && op != TOKEN_NOT_EQUAL)
                continue;
            const ASTNode *left = ast_binary_left(expr), *right = ast_binary_right(expr);
            const PublishedNode *a = publication_current_value(ctx, left);
            const PublishedNode *b = publication_current_value(ctx, right);
            if (!a || !b || !a->string_value || !b->string_value) continue;
            out->sites[i] |= PGY_STRING_READS(0) | PGY_STRING_READS(1);
            if (heap_operand(out, left)) out->sites[i] |= 1u;
            if (heap_operand(out, right)) out->sites[i] |= 2u;
        } else if (expr->type == AST_CALL && row->call_present) {
            if (row->stdlib && !row->declaration && !row->value_binding &&
                row->target_name && row->argument_count == 1 && row->value_type &&
                row->value_type->kind == TYPE_KIND_CONSTRUCTED && publication_result_current(ctx, expr)) {
                PgyMatchVariantKind tag = pgy_match_variant_lookup(row->target_name);
                if (row->value_type->data.constructed.constructor == TYPE_RESULT &&
                    (tag == PGY_MATCH_VARIANT_OK || tag == PGY_MATCH_VARIANT_ERR)) {
                    out->sites[i] |= PGY_STRING_VALUE_CONSTRUCTION;
                    if (tag == PGY_MATCH_VARIANT_OK) out->sites[i] |= PGY_STRING_RESULT_OK;
                }
                if (row->value_type->data.constructed.constructor == TYPE_OPTION &&
                    tag == PGY_MATCH_VARIANT_SOME)
                    out->sites[i] |= PGY_STRING_VALUE_CONSTRUCTION;
            }
            if (row->stdlib && !row->declaration && !row->value_binding &&
                row->target_name && strcmp(row->target_name, "CharFromCode") == 0 &&
                row->argument_count == 1 && row->value_type &&
                row->value_type->kind == TYPE_KIND_CONSTRUCTED &&
                row->value_type->data.constructed.constructor == TYPE_OPTION &&
                row->value_type->data.constructed.arg_count == 1 &&
                row->value_type->data.constructed.args[0] == TYPE_STRING &&
                publication_result_current(ctx, expr))
                out->sites[i] |= PGY_STRING_OPTION_HEAP;
            /* Only the String specialization duplicates the stored value.
             * The untyped retention table cannot grant this to aggregates. */
            if (row->stdlib && !row->declaration && !row->value_binding &&
                row->target_name && strcmp(row->target_name, "MapSet") == 0 &&
                row->argument_count == 3 && row->arguments && row->value_type == TYPE_VOID &&
                semantic_param_publication_checked_argument(ctx, expr, 2) &&
                row->arguments[2].type == TYPE_STRING &&
                type_is_constructed_named((Type *)row->arguments[0].type, "HashMap") &&
                type_get_constructed_arg(row->arguments[0].type, 1) == TYPE_STRING)
                out->sites[i] |= PGY_STRING_MAP_COPY;
            if (row->builtin == BUILTIN_CLONE && row->argument_count == 1) {
                bool depends, retained;
                if (semantic_param_publication_checked_result_relation(ctx, expr, 0, &depends, &retained)
                    && !depends && !retained)
                    out->sites[i] |= PGY_STRING_INDEPENDENT_CLONE;
            }
            if (row->builtin == BUILTIN_TEXT_BUILDER_APPEND &&
                semantic_param_publication_string_argument_read_only(ctx, expr, 1))
                out->sites[i] |= PGY_STRING_COPY_INPUT;
            if (row->value_type && row->value_type->kind == TYPE_KIND_ENUM &&
                row->declaration && row->argument_count) {
                bool depends, retained;
                if (semantic_param_publication_checked_result_relation(ctx, expr, 0, &depends, &retained)
                    && depends && !retained)
                    out->sites[i] |= PGY_STRING_VALUE_CONSTRUCTION;
            }
            if (semantic_param_publication_checked_none(ctx, expr))
                out->sites[i] |= PGY_STRING_INERT_VALUE;
            if (row->nominal_result && row->nominal_result->is_struct &&
                semantic_param_publication_nominal_result_complete(ctx, expr)) {
                /* MIR checks the sibling expressions before transferring a
                 * single direct String. Other fields keep their own backing. */
                out->sites[i] |= PGY_STRING_VALUE_CONSTRUCTION;
                size_t strings = 0;
                for (size_t p = 0; p < row->argument_count; p++) {
                    strings += row->arguments[p].type == TYPE_STRING;
                }
                if (strings == 1)
                    out->sites[i] |= PGY_STRING_RECORD;
            }
            for (size_t p = 0; p < row->argument_count && p < PGY_STRING_OPERANDS; p++) {
                if (!((p == 2 && (out->sites[i] & PGY_STRING_MAP_COPY)) ||
                      (p == 0 && (out->sites[i] & PGY_STRING_INDEPENDENT_CLONE) &&
                       row->value_type == TYPE_STRING) ||
                      semantic_param_publication_string_argument_read_only(ctx, expr, p))) continue;
                out->sites[i] |= PGY_STRING_READS(p);
                if (row->value_type == TYPE_VOID) out->sites[i] |= PGY_STRING_VOID;
                if (heap_operand(out, ast_call_argument(expr, p))) out->sites[i] |= 1u << p;
            }
        }
    }
    return true;
}
