#include "codegen_place_order.h"

#include <string.h>

#include "../parser/ast_api.h"
#include "codegen_match_variant_policy.h"

/* A literal, a read and the operators over them have nothing to order. */
static bool
expression_runs_code(ASTNode *node)
{
    if (node == NULL)
        return false;
    switch (node->type) {
    case AST_NUMBER:
    case AST_STRING:
    case AST_BOOLEAN:
    case AST_IDENTIFIER:
        return false;
    case AST_MEMBER_ACCESS:
        return expression_runs_code(ast_member_object(node));
    case AST_ARRAY_ACCESS:
        return expression_runs_code(ast_array_access_array(node))
            || expression_runs_code(ast_array_access_index(node));
    case AST_BINARY:
        return expression_runs_code(ast_binary_left(node))
            || expression_runs_code(ast_binary_right(node));
    case AST_UNARY:
        return expression_runs_code(ast_unary_operand(node));
    default:
        return true;
    }
}

size_t
codegen_place_indexed_parts(ASTNode *target, ASTNode **parts, size_t capacity)
{
    ASTNode *inner;
    size_t count;

    if (target == NULL)
        return 0;
    if (target->type == AST_MEMBER_ACCESS)
        return codegen_place_indexed_parts(ast_member_object(target), parts,
                                           capacity);
    if (target->type != AST_ARRAY_ACCESS)
        return 0;
    inner = ast_array_access_array(target);
    count = codegen_place_indexed_parts(inner, parts, capacity);
    if (parts != NULL && count < capacity)
        parts[count] = target;
    return count + 1;
}

static const ASTNode *
place_root(ASTNode *target)
{
    while (target != NULL && (target->type == AST_MEMBER_ACCESS
            || target->type == AST_ARRAY_ACCESS))
        target = target->type == AST_MEMBER_ACCESS
            ? ast_member_object(target) : ast_array_access_array(target);
    return target;
}

bool
codegen_assignment_needs_order(ASTNode *target, ASTNode *value)
{
    const ASTNode *root = place_root(target);
    size_t indexed = codegen_place_indexed_parts(target, NULL, 0);
    bool runs = expression_runs_code(value);

    if (indexed == 0 || root == NULL || root->type != AST_IDENTIFIER)
        return false;
    for (ASTNode *at = target; at != root; ) {
        if (at->type == AST_MEMBER_ACCESS) {
            at = ast_member_object(at);
            continue;
        }
        runs = runs || expression_runs_code(ast_array_access_index(at));
        at = ast_array_access_array(at);
    }
    /* `rows[0] = F()` has one step to run and no address inside a buffer. */
    return runs && !(indexed == 1 && target->type == AST_ARRAY_ACCESS
        && ast_array_access_index(target)->type == AST_NUMBER);
}

static const char *const storage_receiver_builtins[] = {
    "ArrayPush", "ArrayPushOwnedString", "ArraySet",
    "ListGet", "ListPush", "ListRemove", "ListSet",
    "MapGet", "MapHas", "MapRemove", "MapSet",
    "QueuePush",
    "SetAdd", "SetHas", "SetRemove",
};

ASTNode *
codegen_storage_call_place(ASTNode *call)
{
    ASTNode *callee = call != NULL && call->type == AST_CALL
        ? ast_call_callee(call) : NULL;
    ASTNode *place = callee != NULL && ast_call_arg_count(call) >= 2
        ? ast_call_argument(call, 0) : NULL;
    const ASTNode *root = place_root(place);

    if (place == NULL || callee->type != AST_IDENTIFIER
        || ast_call_semantic_callee_value_binding_id(call) != 0
        || ast_call_semantic_callee_decl_id(call) != 0
        || ast_call_semantic_callee_declared_callable(call)
        || root == NULL || root->type != AST_IDENTIFIER
        || codegen_place_indexed_parts(place, NULL, 0) == 0)
        return NULL;
    for (size_t i = 0; i < sizeof(storage_receiver_builtins)
            / sizeof(storage_receiver_builtins[0]); i++) {
        if (strcmp(storage_receiver_builtins[i],
                ast_identifier_name(callee)) == 0)
            return place;
    }
    return NULL;
}

static bool
call_operand_is_none(const ASTNode *arg)
{
    if (arg != NULL && arg->type == AST_CALL && ast_call_arg_count(arg) == 0)
        arg = ast_call_callee(arg);
    return arg != NULL && arg->type == AST_IDENTIFIER
        && strcmp(ast_identifier_name(arg), "None") == 0;
}

ASTNode *
codegen_call_operand(ASTNode *arg)
{
    while (arg != NULL && arg->type == AST_CALL && ast_call_arg_count(arg) == 1
           && ast_call_semantic_callee_decl_id(arg) == 0
           && ast_call_semantic_callee_value_binding_id(arg) == 0
           && ast_call_callee(arg) != NULL
           && ast_call_callee(arg)->type == AST_IDENTIFIER
           && pgy_codegen_match_variant_is_builtin(
                  pgy_codegen_match_variant_lookup(
                      ast_identifier_name(ast_call_callee(arg)))))
        arg = ast_call_argument(arg, 0);
    return arg;
}

bool
codegen_call_operand_is_literal(const ASTNode *arg)
{
    return arg != NULL && (arg->type == AST_NUMBER || arg->type == AST_STRING
        || arg->type == AST_BOOLEAN
        || (arg->type == AST_ARRAY_LITERAL && ast_array_literal_count(arg) == 0)
        || (arg->type == AST_SET_LITERAL && ast_set_literal_count(arg) == 0)
        || (arg->type == AST_MAP_LITERAL && ast_map_literal_count(arg) == 0)
        || call_operand_is_none(arg));
}
