/* Publish only heap-backed expressions whose entire value is independent.
 * An independent address alone is insufficient (literal or arena). */
#include "function_param_publication_internal.h"
#include "../indexed_string_borrow_owner.h"
#include "../string_lifetime.h"
#include "../type_checker/type_checker_internal.h"
#include <stdlib.h>
#include <string.h>

static bool heap_string(const SemanticContext *ctx, const PublishedNode *row)
{
    const ASTNode *expr = row->node;
    if (!row->value_present || row->value_type != TYPE_STRING || row->meta ||
        (expr->type != AST_BINARY && expr->type != AST_CALL) ||
        !semantic_indexed_string_independent_result(expr, ctx)) return false;
    if (expr->type == AST_BINARY) return row->builtin_string_concat;
    if (row->builtin == BUILTIN_CLONE || row->builtin == BUILTIN_CONCAT) return true;
    if (!row->target_name || row->builtin != BUILTIN_NOT_BUILTIN) return false;
    if (strcmp(row->target_name, "ToString") == 0)
        /* Both native runtimes allocate physical scalar conversions, including
         * Bool. ToString(String) is identity and is never independent. */
        return row->arguments && row->argument_count == 1 &&
            publication_physical_scalar(row->arguments[0].type);
    return strcmp(row->target_name, "Substring") == 0 ||
           strcmp(row->target_name, "StringConcat") == 0;
}

static bool heap_operand(const PgyStringLifetime *facts, const ASTNode *node)
{
    return node && (pgy_string_site(facts, ast_node_stable_id(node)) & PGY_STRING_HEAP);
}

bool semantic_string_lifetime_collect(const SemanticContext *ctx,
    const PgyRegionEscapeFact *regions, size_t count, PgyStringLifetime *out)
{
    const FunctionParamPublicationStore *store = ctx->function_param_publications;
    if (!store) return true;
    out->sites = calloc(store->node_capacity, sizeof(*out->sites));
    if (!out->sites) return false;
    out->count = store->node_capacity;
    for (size_t i = 1; i < out->count; i++) {
        const PublishedNode *row = &store->nodes[i];
        if (row->node && heap_string(ctx, row)) out->sites[i] = PGY_STRING_HEAP;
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
        if (expr->type == AST_BINARY) {
            PgyTokenType op = ast_binary_operator(expr).type;
            if (!row->builtin_string_concat && op != TOKEN_EQUAL && op != TOKEN_NOT_EQUAL)
                continue;
            const ASTNode *left = ast_binary_left(expr), *right = ast_binary_right(expr);
            if (!heap_operand(out, left) && !heap_operand(out, right)) continue;
            const PublishedNode *a = publication_current_value(ctx, left);
            const PublishedNode *b = publication_current_value(ctx, right);
            if (!a || !b || !a->string_value || !b->string_value) continue;
            if (heap_operand(out, left)) out->sites[i] |= 1u;
            if (heap_operand(out, right)) out->sites[i] |= 2u;
        } else if (expr->type == AST_CALL && row->call_present) {
            for (size_t p = 0; p < row->argument_count && p < PGY_STRING_OPERANDS; p++) {
                if (heap_operand(out, ast_call_argument(expr, p)) &&
                    semantic_param_publication_string_argument_read_only(ctx, expr, p)) {
                    out->sites[i] |= 1u << p;
                    if (row->value_type == TYPE_VOID) out->sites[i] |= PGY_STRING_VOID;
                }
            }
        }
    }
    return true;
}
