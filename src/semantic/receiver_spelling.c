/*
 * Spells the receiver that a method leaves out.
 */

#include "receiver_spelling.h"

#include <stdlib.h>
#include <string.h>

#include "../common/string_compat.h"
#include "../parser/ast_api.h"
#include "type_checker/type_checker_internal.h"

typedef struct {
    ASTNode *host;
    /* Names a parameter or a local binds here, innermost last. */
    const char **names;
    size_t name_count, name_capacity;
    ASTNode **nodes;
    size_t node_count, node_capacity;
    bool failed;
} ReceiverSpelling;

static bool
spelling_reserve(void **rows, size_t *capacity, size_t count, size_t size)
{
    if (count < *capacity)
        return true;
    size_t grown = *capacity == 0 ? 32 : *capacity * 2;
    void *moved = grown > SIZE_MAX / size ? NULL : realloc(*rows, grown * size);
    if (moved == NULL)
        return false;
    *rows = moved;
    *capacity = grown;
    return true;
}

static void
spelling_bind(ReceiverSpelling *spelling, const char *name)
{
    if (name == NULL)
        return;
    if (!spelling_reserve((void **)&spelling->names, &spelling->name_capacity,
                          spelling->name_count, sizeof(*spelling->names))) {
        spelling->failed = true;
        return;
    }
    spelling->names[spelling->name_count++] = name;
}

static void
spelling_collect(ASTNode *node, void *context)
{
    ReceiverSpelling *spelling = context;
    if (!spelling_reserve((void **)&spelling->nodes, &spelling->node_capacity,
                          spelling->node_count, sizeof(*spelling->nodes))) {
        spelling->failed = true;
        return;
    }
    spelling->nodes[spelling->node_count++] = node;
}

static bool
spelling_is_bound(const ReceiverSpelling *spelling, const char *name)
{
    for (size_t i = 0; i < spelling->name_count; i++)
        if (strcmp(spelling->names[i], name) == 0)
            return true;
    return false;
}

static bool
spelling_host_has_field(const ReceiverSpelling *spelling, const char *name)
{
    size_t count = 0;
    ClassField **fields = ast_class_fields(spelling->host, &count);
    for (size_t i = 0; fields != NULL && i < count; i++)
        if (fields[i] != NULL && fields[i]->name != NULL
            && strcmp(fields[i]->name, name) == 0)
            return true;
    return false;
}

static bool
spelling_host_has_method(const ReceiverSpelling *spelling, const char *name)
{
    size_t count = 0;
    ASTNode **methods = ast_class_methods(spelling->host, &count);
    /* A reserved builtin keeps its bare spelling. */
    if (semantic_builtin_name_reserved_family(name) != NULL)
        return false;
    for (size_t i = 0; methods != NULL && i < count; i++) {
        const char *method = ast_declaration_name(methods[i]);
        if (method != NULL && strcmp(method, name) == 0)
            return true;
    }
    return false;
}

/* The identifier keeps its place and identity and becomes `self.name`. */
static void
spelling_name_receiver(ReceiverSpelling *spelling, ASTNode *identifier)
{
    ASTNode *receiver = ast_create_identifier("self");
    char *name = receiver != NULL
        ? pergyra_strdup(ast_identifier_name(identifier)) : NULL;
    if (name == NULL) {
        ast_destroy(receiver);
        spelling->failed = true;
        return;
    }
    receiver->line = identifier->line;
    receiver->column = identifier->column;
    free(identifier->data.identifier.name);
    memset(&identifier->data, 0, sizeof(identifier->data));
    identifier->type = AST_MEMBER_ACCESS;
    identifier->data.member.object = receiver;
    identifier->data.member.name = name;
}

static void
spelling_bind_pattern_names(ReceiverSpelling *spelling, ASTNode *match_case)
{
    size_t first = spelling->node_count;
    for (size_t i = 0; i < ast_match_case_pattern_count(match_case); i++)
        ast_visit_nodes(ast_match_case_pattern_at(match_case, i),
                        spelling_collect, spelling);
    ast_visit_nodes(ast_match_case_pattern(match_case), spelling_collect, spelling);
    for (size_t i = first; i < spelling->node_count; i++)
        if (spelling->nodes[i]->type == AST_IDENTIFIER)
            spelling_bind(spelling, ast_identifier_name(spelling->nodes[i]));
    spelling->node_count = first;
}

static void
spelling_bind_declared(ReceiverSpelling *spelling, ASTNode *node)
{
    switch (node->type) {
    case AST_LET_DECL:
        spelling_bind(spelling, ast_let_name(node));
        break;
    case AST_LET_DESTRUCTURE:
        for (size_t i = 0; i < ast_let_destructure_name_count(node); i++)
            spelling_bind(spelling, ast_let_destructure_name(node, i));
        break;
    case AST_FOR_LOOP:
        spelling_bind(spelling, ast_for_variable(node));
        break;
    case AST_WITH_STMT:
        spelling_bind(spelling, ast_with_alias(node));
        break;
    case AST_MATCH_CASE:
        spelling_bind_pattern_names(spelling, node);
        break;
    case AST_LAMBDA_EXPR:
        for (size_t i = 0; i < ast_lambda_param_count(node); i++)
            spelling_bind(spelling, ast_identifier_name(ast_lambda_param(node, i)));
        break;
    default:
        break;
    }
}

/* An expression, or a statement the walk below does not open. A name bound
 * anywhere inside, by a lambda parameter for one, stays bare throughout. */
static void
spelling_whole(ReceiverSpelling *spelling, ASTNode *root)
{
    size_t bound = spelling->name_count;
    spelling->node_count = 0;
    ast_visit_nodes(root, spelling_collect, spelling);
    size_t count = spelling->node_count;
    for (size_t i = 0; i < count; i++)
        spelling_bind_declared(spelling, spelling->nodes[i]);
    for (size_t i = 0; i < count && !spelling->failed; i++) {
        ASTNode *node = spelling->nodes[i];
        ASTNode *callee = node->type == AST_CALL ? ast_call_callee(node) : NULL;
        const char *name = ast_identifier_name(callee);
        if (name == NULL)
            continue;
        /* A callee is a name, not a value: a field of that name is not read. */
        if (!spelling_is_bound(spelling, name)
            && !spelling_host_has_field(spelling, name)
            && spelling_host_has_method(spelling, name)) {
            spelling_name_receiver(spelling, callee);
            continue;
        }
        for (size_t j = i + 1; j < count; j++)
            if (spelling->nodes[j] == callee)
                spelling->nodes[j] = node;
    }
    for (size_t i = 0; i < count && !spelling->failed; i++) {
        const char *name = ast_identifier_name(spelling->nodes[i]);
        if (name != NULL && !spelling_is_bound(spelling, name)
            && spelling_host_has_field(spelling, name))
            spelling_name_receiver(spelling, spelling->nodes[i]);
    }
    spelling->name_count = bound;
}

static void
spelling_statement(ReceiverSpelling *spelling, ASTNode *node)
{
    if (node == NULL || spelling->failed)
        return;
    size_t bound = spelling->name_count;
    switch (node->type) {
    case AST_BLOCK: {
        size_t count = 0;
        ASTNode **statements = ast_block_statements(node, &count);
        for (size_t i = 0; statements != NULL && i < count; i++)
            spelling_statement(spelling, statements[i]);
        break;
    }
    case AST_LET_DECL:
        spelling_whole(spelling, ast_let_initializer(node));
        spelling_bind_declared(spelling, node);
        return;
    case AST_LET_DESTRUCTURE:
        spelling_whole(spelling, ast_let_destructure_initializer(node));
        spelling_bind_declared(spelling, node);
        return;
    case AST_FOR_LOOP:
        spelling_whole(spelling, ast_for_range_start(node));
        spelling_whole(spelling, ast_for_range_end(node));
        spelling_whole(spelling, ast_for_iterable(node));
        spelling_bind_declared(spelling, node);
        spelling_statement(spelling, ast_for_body(node));
        break;
    case AST_WHILE_LOOP:
        spelling_whole(spelling, ast_while_condition(node));
        spelling_statement(spelling, ast_while_body(node));
        break;
    case AST_IF_STMT:
        spelling_whole(spelling, ast_if_condition(node));
        spelling_statement(spelling, ast_if_then_branch(node));
        spelling_statement(spelling, ast_if_else_branch(node));
        break;
    case AST_MATCH_STMT:
        spelling_whole(spelling, ast_match_subject(node));
        for (size_t i = 0; i < ast_match_case_count(node); i++) {
            ASTNode *match_case = ast_match_case_at(node, i);
            spelling_bind_declared(spelling, match_case);
            spelling_whole(spelling, ast_match_case_guard(match_case));
            spelling_statement(spelling, ast_match_case_body(match_case));
            spelling->name_count = bound;
        }
        spelling_statement(spelling, ast_match_default_body(node));
        break;
    default:
        spelling_whole(spelling, node);
        break;
    }
    spelling->name_count = bound;
}

static void
spelling_class(ASTNode *node, void *context)
{
    ReceiverSpelling *spelling = context;
    size_t count = 0;
    ASTNode **methods = ast_class_methods(node, &count);
    spelling->host = node;
    for (size_t i = 0; methods != NULL && i < count; i++) {
        FuncParam *receiver = ast_func_param(methods[i], 0);
        if (receiver == NULL || receiver->name == NULL
            || strcmp(receiver->name, "self") != 0)
            continue;
        spelling->name_count = 0;
        for (size_t p = 0; p < ast_func_param_count(methods[i]); p++)
            spelling_bind(spelling, ast_func_param(methods[i], p)->name);
        spelling_statement(spelling, ast_func_body(methods[i]));
    }
}

bool
semantic_spell_receivers(ASTNode *program)
{
    ReceiverSpelling classes = {0};
    ReceiverSpelling spelling = {0};
    ast_visit_nodes(program, spelling_collect, &classes);
    for (size_t i = 0; !classes.failed && i < classes.node_count; i++)
        if (classes.nodes[i]->type == AST_CLASS_DECL)
            spelling_class(classes.nodes[i], &spelling);
    bool spelled = !classes.failed && !spelling.failed;
    free(classes.nodes);
    free(spelling.names);
    free(spelling.nodes);
    return spelled;
}
