/*
 * Copyright (c) 2026 Pergyra Language Project
 *
 * `let x = operand?;` as a held wrapper, a tested exit and an unwrap.
 *
 * The exit used to be written by each backend in the middle of the let, past
 * the function's own return: deferred statements did not run and `inout`
 * values were not written back. As a return statement it takes the same path
 * as one the program spells out.
 */

#include "ast_try_let_lowering.h"

#include "ast_api.h"
#include "ast_identity_shared.h"

#include <stdio.h>

#define PGY_TRY_LOCAL_PREFIX "__pgy_try_"

typedef struct {
    const AstTryRow *rows;
    size_t count;
    bool failed;
} TryLowering;

/* The row naming `node`, or NULL when it is no `?` or has no row. */
static const AstTryRow *
try_row_for_node(const TryLowering *lowering, const ASTNode *node)
{
    if (node == NULL || node->type != AST_UNARY
        || ast_unary_operator(node).type != TOKEN_QUESTION)
        return NULL;
    for (size_t i = 0; i < lowering->count; i++)
        if (lowering->rows[i].node_id == node->stable_id)
            return &lowering->rows[i];
    return NULL;
}

static const AstTryRow *
try_row_for_let(const TryLowering *lowering, const ASTNode *statement)
{
    if (statement == NULL || statement->type != AST_LET_DECL)
        return NULL;
    return try_row_for_node(lowering, ast_let_initializer(statement));
}

/* The rank of the `?` in source order names its local. */
static size_t
try_row_rank(const TryLowering *lowering, const AstTryRow *row)
{
    size_t rank = 0;

    for (size_t i = 0; i < lowering->count; i++)
        if (lowering->rows[i].node_id < row->node_id)
            rank++;
    return rank;
}

/* Every synthetic node reports the place of the let it came from. */
static ASTNode *
try_place(TryLowering *lowering, ASTNode *node, const ASTNode *let)
{
    if (node == NULL) {
        lowering->failed = true;
        return NULL;
    }
    node->line = let->line;
    node->column = let->column;
    if (let->origin_path != NULL) {
        node->origin_path = pergyra_strdup(let->origin_path);
        if (node->origin_path == NULL)
            lowering->failed = true;
    }
    return node;
}

static ASTNode *
try_name(TryLowering *lowering, const char *name, const ASTNode *let)
{
    return try_place(lowering, ast_create_identifier(name), let);
}

static ASTNode *
try_call(TryLowering *lowering, const char *callee, ASTNode *argument,
         const ASTNode *let)
{
    ASTNode *call = try_place(lowering,
        ast_create_call(try_name(lowering, callee, let)), let);

    if (call == NULL)
        return NULL;
    ast_add_argument(call, argument);
    if (argument == NULL || ast_call_arg_count(call) != 1)
        lowering->failed = true;
    return call;
}

static ASTNode *
try_exit_value(TryLowering *lowering, const AstTryRow *row, const char *held,
               const ASTNode *let)
{
    switch (row->exit) {
    case AST_TRY_EXIT_NONE:
        return try_name(lowering, "None", let);
    case AST_TRY_EXIT_SAME_RESULT:
        return try_name(lowering, held, let);
    case AST_TRY_EXIT_REBUILT_ERROR:
        return try_call(lowering, "Err",
            try_call(lowering, "UnwrapErr", try_name(lowering, held, let), let),
            let);
    default:
        lowering->failed = true;
        return NULL;
    }
}

/* `if !IsSome(held) { return ..; }` or `if IsErr(held) { return ..; }` */
static ASTNode *
try_exit_statement(TryLowering *lowering, const AstTryRow *row,
                   const char *held, const ASTNode *let)
{
    ASTNode *test = try_call(lowering, row->is_option ? "IsSome" : "IsErr",
        try_name(lowering, held, let), let);
    ASTNode *leave = try_place(lowering, ast_create_return_statement(), let);
    ASTNode *body = try_place(lowering, ast_create_block(), let);
    ASTNode *branch = try_place(lowering, ast_create_if_statement(), let);

    if (row->is_option) {
        Token negation = { .type = TOKEN_NOT };
        negation.line = let->line;
        negation.column = let->column;
        test = try_place(lowering, ast_create_unary(negation, test), let);
    }
    if (leave == NULL || body == NULL || branch == NULL)
        return branch;
    leave->data.return_stmt.value = try_exit_value(lowering, row, held, let);
    ast_add_statement(body, leave);
    if (body->data.block.count != 1)
        lowering->failed = true;
    branch->data.if_stmt.condition = test;
    branch->data.if_stmt.then_branch = body;
    return branch;
}

/* Writes the statements that replace one let into `out`; returns how many. */
static size_t
try_lower_let(TryLowering *lowering, const AstTryRow *row, ASTNode *let,
              ASTNode **out)
{
    ASTNode *value = ast_let_initializer(let);
    char held[sizeof(PGY_TRY_LOCAL_PREFIX) + 20];
    size_t count = 0;

    snprintf(held, sizeof(held), PGY_TRY_LOCAL_PREFIX "%zu",
        try_row_rank(lowering, row));
    ASTNode *held_let = try_place(lowering,
        ast_create_let_declaration(held), let);
    ASTNode *unwrapped = try_call(lowering,
        row->is_option ? "UnwrapOption" : "Unwrap",
        try_name(lowering, held, let), let);
    if (held_let == NULL || unwrapped == NULL) {
        out[count++] = let;
        return count;
    }
    ast_let_attach_initializer(held_let, value->data.unary.operand);
    value->data.unary.operand = NULL;
    ast_let_attach_initializer(let, unwrapped);
    ast_destroy(value);
    out[count++] = held_let;
    if (row->exit != AST_TRY_EXIT_PANIC) {
        ASTNode *leave = try_exit_statement(lowering, row, held, let);
        if (leave != NULL)
            out[count++] = leave;
    }
    out[count++] = let;
    return count;
}

static void
try_lower_statements(TryLowering *lowering, ASTNode ***statements,
                     size_t *count, size_t *capacity)
{
    size_t tries = 0;

    for (size_t i = 0; i < *count; i++)
        if (try_row_for_let(lowering, (*statements)[i]) != NULL)
            tries++;
    if (tries == 0 || lowering->failed)
        return;
    if (tries > (SIZE_MAX / sizeof(ASTNode *) - *count) / 2) {
        lowering->failed = true;
        return;
    }
    size_t room = *count + tries * 2;
    ASTNode **grown = malloc(room * sizeof(*grown));
    if (grown == NULL) {
        lowering->failed = true;
        return;
    }
    size_t written = 0;
    for (size_t i = 0; i < *count; i++) {
        ASTNode *statement = (*statements)[i];
        const AstTryRow *row = try_row_for_let(lowering, statement);
        if (row == NULL)
            grown[written++] = statement;
        else
            written += try_lower_let(lowering, row, statement, grown + written);
    }
    free(*statements);
    *statements = grown;
    *count = written;
    *capacity = room;
}

static void
try_visit(ASTNode *node, void *context)
{
    TryLowering *lowering = context;

    if (node->type == AST_BLOCK)
        try_lower_statements(lowering, &node->data.block.statements,
            &node->data.block.count, &node->data.block.capacity);
    else if (node->type == AST_ASYNC_BLOCK)
        try_lower_statements(lowering, &node->data.async_block.statements,
            &node->data.async_block.statement_count,
            &node->data.async_block.statement_capacity);
}

static void
try_cover_visit(ASTNode *node, void *context)
{
    TryLowering *lowering = context;

    if (node->type == AST_UNARY
        && ast_unary_operator(node).type == TOKEN_QUESTION
        && try_row_for_node(lowering, node) == NULL)
        lowering->failed = true;
}

/* The identity walk reaches every node of the program. It changes no
 * identity here. */
static bool
try_walk(ASTNode *root, const AstTryRow *rows, size_t count,
         void (*visit)(ASTNode *node, void *context))
{
    if (count == 0)
        return true;
    if (root == NULL || rows == NULL)
        return false;
    TryLowering lowering = { .rows = rows, .count = count };
    AstIdentityState state = {
        .next_id = 1, .preserve_existing = true, .inspect_only = true,
        .visit = visit, .visit_context = &lowering,
    };
    ast_assign_node(root, &state);
    free(state.params);
    return !state.exhausted && !lowering.failed;
}

bool
ast_lower_try_lets(ASTNode *root, const AstTryRow *rows, size_t count)
{
    return try_walk(root, rows, count, try_visit);
}

bool
ast_try_rows_cover(ASTNode *root, const AstTryRow *rows, size_t count)
{
    return try_walk(root, rows, count, try_cover_visit);
}
