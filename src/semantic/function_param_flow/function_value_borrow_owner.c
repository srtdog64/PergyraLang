/* Function values borrow their arguments
 * (docs/truth/decisions/2026-12-07_function_values_borrow_their_arguments.md).
 *
 * A call through a function value cannot name its callee, so the parameter
 * flow walks read every argument of such a call as borrowed for the call
 * and give its result none of the arguments' storage. That reading is sound
 * only when no function that becomes a value keeps, returns, changes or
 * releases the storage it receives. This owner records each point where a
 * function becomes a value and refuses any that could:
 * - a named function: each formal that can hold storage must have a
 *   parameter flow summary of at most READ;
 * - a lambda (not a summary routine): each use of a storage-holding
 *   parameter must sit where its value is only read. A lambda captures only
 *   copies, so its parameters are the only storage it receives. */
#include "function_param_publication_internal.h"
#include "../type_checker/type_checker_internal.h"
#include "function_param_flow_summary_internal.h"
#include "../diag_codes.h"
#include "../../parser/ast_analysis.h"
#include <stdlib.h>
#include <string.h>

static bool function_value_type_holds_storage(const Type *type)
{
    return type == NULL || (!publication_physical_scalar(type) && type->kind != TYPE_KIND_FUNCTION);
}

static FunctionValueSite *function_value_site_append(SemanticContext *ctx, ASTNode *node)
{
    FunctionParamPublicationStore *store = ctx->function_param_publications;
    if (node == NULL || ast_node_stable_id(node) == 0 ||
        !semantic_param_publication_reserve_storage((void **)&store->function_values,
            &store->function_value_capacity, store->function_value_count, sizeof(*store->function_values)))
        return NULL;
    FunctionValueSite *site = &store->function_values[store->function_value_count++];
    *site = (FunctionValueSite){.node = node, .node_id = ast_node_stable_id(node)};
    return site;
}

bool semantic_function_value_record_named(SemanticContext *ctx, ASTNode *identifier,
    uint32_t decl_id, const Type *function_type)
{
    if (!semantic_param_publication_pending(ctx) || decl_id == 0) return false;
    FunctionValueSite *site = function_value_site_append(ctx, identifier);
    if (site == NULL) return false;
    site->decl_id = decl_id;
    site->type = function_type;
    return true;
}

bool semantic_function_value_record_lambda(SemanticContext *ctx, ASTNode *lambda,
    Type *const *param_types, size_t param_count, const Type *return_type)
{
    if (!semantic_param_publication_pending(ctx) || lambda == NULL || lambda->type != AST_LAMBDA_EXPR ||
        param_count != ast_lambda_param_count(lambda) || (param_count != 0 && param_types == NULL)) return false;
    size_t *tracked = calloc(param_count == 0 ? 1 : param_count, sizeof(*tracked));
    if (tracked == NULL) return false;
    size_t count = 0;
    for (size_t p = 0; p < param_count; p++)
        if (function_value_type_holds_storage(param_types[p])) tracked[count++] = p;
    FunctionValueSite *site = function_value_site_append(ctx, lambda);
    if (site == NULL) { free(tracked); return false; }
    site->tracked = tracked;
    site->tracked_count = count;
    site->result_storage_free = return_type == TYPE_VOID || !function_value_type_holds_storage(return_type);
    return true;
}

void semantic_function_value_exclude(SemanticContext *ctx, const ASTNode *node)
{
    FunctionParamPublicationStore *store = ctx != NULL ? ctx->function_param_publications : NULL;
    for (size_t i = store != NULL ? store->function_value_count : 0; i-- > 0;) {
        if (store->function_values[i].node != node) continue;
        free(store->function_values[i].tracked);
        store->function_values[i] = store->function_values[--store->function_value_count];
    }
}

static const char *function_value_effect(unsigned mask)
{
    if (mask == SLOT_PARAM_SUMMARY_ALL) return "has no complete parameter flow summary";
    if ((mask & SLOT_PARAM_SUMMARY_RETURN_ESCAPE) != 0) return "returns storage it receives";
    if ((mask & (SLOT_PARAM_SUMMARY_CALL_ESCAPE | SLOT_PARAM_SUMMARY_CHANNEL_ESCAPE)) != 0)
        return "hands the storage it receives to something that keeps it";
    if ((mask & SLOT_PARAM_SUMMARY_WRITE) != 0) return "changes the storage it receives";
    return "releases the storage it receives";
}

/* The formals come from the published routine; a function without one is
 * known only by its type, and a storage-holding formal then has no summary. */
static void function_value_check_named(SemanticContext *ctx, const FunctionValueSite *site)
{
    PendingRoutine *row = publication_routine(ctx->function_param_publications, site->decl_id);
    const Type *type = site->type;
    if (row == NULL && (type == NULL || type->kind != TYPE_KIND_FUNCTION)) type = NULL;
    size_t count = row != NULL ? row->count : type != NULL ? type_function_param_count(type) : 1;
    bool summarized = row != NULL && row->decl != NULL && row->decl->type == AST_FUNC_DECL &&
        row->count == ast_func_param_count(row->decl);
    const char *name = ast_identifier_name(site->node);
    for (size_t i = 0; i < count; i++) {
        const Type *formal = row != NULL ? row->types[i] : type != NULL ? type_function_param_type(type, i) : NULL;
        if (!function_value_type_holds_storage(formal)) continue;
        unsigned mask = summarized ? function_param_flow_summary_for_param(ctx, row->decl, i) : SLOT_PARAM_SUMMARY_ALL;
        if ((mask & ~SLOT_PARAM_SUMMARY_READ) == 0) continue;
        const char *param = summarized && ast_func_param(row->decl, i) != NULL ? ast_func_param(row->decl, i)->name : NULL;
        semantic_error_with_hints(ctx, PGY_CODE_SEM_BORROW_ESCAPE, PGY_CAUSE_BORROW_ESCAPE,
            PGY_FIX_CHANGE_REF_TO_OWN_OR_STOP_ESCAPE, site->node,
            "'%s' cannot be used as a function value.\n"
            "Reason:\n"
            "- a call through a function value borrows each argument only for that call\n"
            "- parameter '%s' of '%s' %s\n"
            "Fix:\n"
            "- make '%s' read its arguments and build a fresh result\n"
            "- or call '%s' directly where its argument may be kept",
            name != NULL ? name : "function", param != NULL ? param : "?",
            name != NULL ? name : "function", function_value_effect(mask),
            name != NULL ? name : "function", name != NULL ? name : "function");
        return;
    }
}

typedef struct {
    SemanticContext *ctx;
    const FunctionValueSite *site;
    SlotFunctionLookup lookup;
    const ASTNode *refused;
    const char *param;
} LambdaBorrowWalk;

static const char *lambda_param_name(const ASTNode *param)
{
    if (param == NULL) return NULL;
    return param->type == AST_LET_DECL ? ast_let_name(param) :
        param->type == AST_IDENTIFIER ? ast_identifier_name(param) : NULL;
}

/* The tracked parameter `node` names, by binding identity. */
static const char *lambda_tracked_binding(const LambdaBorrowWalk *walk, const ASTNode *node)
{
    uint32_t binding = ast_identifier_binding_syntax_id(node);
    for (size_t t = 0; binding != 0 && t < walk->site->tracked_count; t++) {
        const ASTNode *param = ast_lambda_param(walk->site->node, walk->site->tracked[t]);
        if (param != NULL && ast_node_stable_id(param) == binding) return lambda_param_name(param);
    }
    return NULL;
}

/* The first tracked parameter whose name occurs free in `node`. */
static const char *lambda_tracked_mention(const LambdaBorrowWalk *walk, const ASTNode *node)
{
    for (size_t t = 0; t < walk->site->tracked_count; t++) {
        const char *name = lambda_param_name(ast_lambda_param(walk->site->node, walk->site->tracked[t]));
        if (name == NULL || ast_contains_free_identifier_ref(node, name)) return name != NULL ? name : "?";
    }
    return NULL;
}

static void lambda_walk(LambdaBorrowWalk *walk, ASTNode *node, bool read);

/* A call reads an argument when its callee keeps none of it and, unless the
 * call itself is only read, returns none of it. */
static void lambda_walk_call(LambdaBorrowWalk *walk, ASTNode *call, bool read)
{
    SemanticContext *ctx = walk->ctx;
    bool value_call = ast_call_semantic_callee_value_binding_id(call) != 0;
    ASTNode *direct = value_call ? NULL : semantic_param_publication_direct_callee(ctx, call);
    lambda_walk(walk, ast_call_callee(call), value_call);
    for (size_t p = 0; p < ast_call_arg_count(call) && walk->refused == NULL; p++) {
        ASTNode *arg = ast_call_argument(call, p);
        if (lambda_tracked_mention(walk, arg) == NULL) continue;
        bool arg_read = value_call;
        if (direct != NULL) {
            unsigned mask = function_param_flow_summary_for_call(&walk->lookup, call, p);
            arg_read = (mask & ~(SLOT_PARAM_SUMMARY_READ | SLOT_PARAM_SUMMARY_RETURN_ESCAPE)) == 0 &&
                ((mask & SLOT_PARAM_SUMMARY_RETURN_ESCAPE) == 0 || read);
        } else if (!value_call) {
            bool depends = true, retains = true;
            if (semantic_param_publication_checked_backing_relation(ctx, call, p, &depends, &retains))
                arg_read = !retains && (!depends || read);
            else
                arg_read = read && semantic_param_publication_argument_borrowed_for_call(ctx, call, p);
        }
        lambda_walk(walk, arg, arg_read);
    }
}

/* `read`: the parent only reads this node's value and keeps none of it. */
static void lambda_walk(LambdaBorrowWalk *walk, ASTNode *node, bool read)
{
    if (node == NULL || walk->refused != NULL) return;
    read = read || semantic_param_publication_value_is_physical_scalar(walk->ctx, node);
    switch (node->type) {
    case AST_NUMBER: case AST_STRING: case AST_BOOLEAN: case AST_LAMBDA_EXPR: return;
    case AST_IDENTIFIER:
        if (!read && lambda_tracked_binding(walk, node) != NULL) {
            walk->refused = node;
            walk->param = lambda_tracked_binding(walk, node);
        }
        return;
    case AST_MEMBER_ACCESS: lambda_walk(walk, ast_member_object(node), read); return;
    case AST_ARRAY_ACCESS:
        lambda_walk(walk, ast_array_access_array(node), read);
        lambda_walk(walk, ast_array_access_index(node), false);
        return;
    case AST_BINARY: case AST_UNARY: {
        /* An operator keeps no operand; a fresh result shares none. */
        SemanticPublishedValue value = semantic_param_publication_value(walk->ctx, node);
        bool operands = read || (value.ok && (value.meta || value.origin_ready));
        lambda_walk(walk, node->type == AST_BINARY ? ast_binary_left(node) : ast_unary_operand(node), operands);
        if (node->type == AST_BINARY) lambda_walk(walk, ast_binary_right(node), operands);
        return;
    }
    case AST_CALL: lambda_walk_call(walk, node, read); return;
    case AST_RETURN: lambda_walk(walk, ast_return_value(node), walk->site->result_storage_free); return;
    case AST_BLOCK:
        for (size_t s = 0; s < ast_block_statement_count(node) && walk->refused == NULL; s++) {
            ASTNode *statement = ast_block_statement(node, s);
            lambda_walk(walk, statement, statement != NULL && statement->type == AST_CALL);
        }
        return;
    default:
        walk->param = lambda_tracked_mention(walk, node);
        if (walk->param != NULL) walk->refused = node;
        return;
    }
}

static void function_value_check_lambda(SemanticContext *ctx, const FunctionValueSite *site)
{
    if (site->tracked_count == 0) return;
    LambdaBorrowWalk walk = {ctx, site, {ctx, ctx->program_root}, NULL, NULL};
    lambda_walk(&walk, ast_lambda_body(site->node), site->result_storage_free);
    if (walk.refused == NULL) return;
    semantic_error_with_hints(ctx, PGY_CODE_SEM_BORROW_ESCAPE, PGY_CAUSE_BORROW_ESCAPE,
        PGY_FIX_CHANGE_REF_TO_OWN_OR_STOP_ESCAPE, (ASTNode *)walk.refused,
        "This lambda cannot be used as a function value: it may keep or return its parameter '%s'.\n"
        "Reason:\n"
        "- a call through a function value borrows each argument only for that call\n"
        "- this use of '%s' is not only read\n"
        "Fix:\n"
        "- read fields of '%s' and build a fresh result\n"
        "- or Clone the part the lambda returns",
        walk.param, walk.param, walk.param);
}

static int function_value_site_compare(const void *a, const void *b)
{
    uint32_t left = ((const FunctionValueSite *)a)->node_id, right = ((const FunctionValueSite *)b)->node_id;
    return (left > right) - (left < right);
}

bool semantic_function_value_borrow_finalize(SemanticContext *ctx)
{
    FunctionParamPublicationStore *store = ctx != NULL ? ctx->function_param_publications : NULL;
    if (store == NULL || store->function_value_count == 0) return true;
    /* A checker pass may visit one node more than once; check it once. */
    qsort(store->function_values, store->function_value_count, sizeof(*store->function_values),
        function_value_site_compare);
    for (size_t i = 0; i < store->function_value_count; i++) {
        const FunctionValueSite *site = &store->function_values[i];
        if (i > 0 && store->function_values[i - 1].node_id == site->node_id) continue;
        if (site->node->type == AST_LAMBDA_EXPR) function_value_check_lambda(ctx, site);
        else function_value_check_named(ctx, site);
    }
    return !ctx->has_error;
}
