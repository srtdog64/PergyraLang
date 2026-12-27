/*
 * Copyright (c) 2025 Pergyra Language Project
 * AST (Abstract Syntax Tree) implementation
 */

#include "ast.h"
#include "ast_api.h"
#include <string.h>
#include <stdint.h>
#include <stdlib.h>

// ============= AST mutation helpers =============

static bool
ast_append_node(ASTNode ***items, size_t *count, size_t *capacity,
                ASTNode *item)
{
    if (items == NULL || count == NULL || capacity == NULL)
        return false;

    if (*count >= *capacity) {
        size_t new_capacity = *capacity == 0 ? 4 : *capacity * 2;
        ASTNode **grown;

        if (new_capacity < *capacity
            || new_capacity > SIZE_MAX / sizeof(ASTNode *)) {
            return false;
        }

        grown = realloc(*items, new_capacity * sizeof(ASTNode *));
        if (grown == NULL)
            return false;

        *items = grown;
        *capacity = new_capacity;
    }

    (*items)[(*count)++] = item;
    return true;
}

static bool
ast_reserve_call_argument_capacity(ASTNode *call, size_t required_capacity)
{
    size_t new_capacity;
    ASTNode **grown_arguments;
    char **grown_names = NULL;

    if (call == NULL || call->type != AST_CALL)
        return false;
    if (required_capacity <= call->data.call.arg_capacity)
        return true;

    new_capacity = call->data.call.arg_capacity == 0
        ? 4
        : call->data.call.arg_capacity;
    while (new_capacity < required_capacity) {
        if (new_capacity > SIZE_MAX / 2)
            return false;
        new_capacity *= 2;
    }
    if (new_capacity > SIZE_MAX / sizeof(ASTNode *)
        || new_capacity > SIZE_MAX / sizeof(char *)) {
        return false;
    }

    grown_arguments = realloc(call->data.call.arguments,
        new_capacity * sizeof(ASTNode *));
    if (grown_arguments == NULL)
        return false;

    if (call->data.call.arg_names != NULL) {
        grown_names = realloc(call->data.call.arg_names,
            new_capacity * sizeof(char *));
        if (grown_names == NULL) {
            call->data.call.arguments = grown_arguments;
            return false;
        }
        call->data.call.arg_names = grown_names;
    }

    call->data.call.arguments = grown_arguments;
    call->data.call.arg_capacity = new_capacity;
    return true;
}

static bool
private_decl_names_shape(const AstPrivateDeclNames *names)
{
    return names != NULL && names->count <= names->capacity &&
        ((names->rows == NULL) == (names->capacity == 0));
}

static bool
private_decl_names_reserve(AstPrivateDeclNames *names, size_t required)
{
    if (!private_decl_names_shape(names))
        return false;
    if (required <= names->capacity)
        return true;
    size_t cap = names->capacity ? names->capacity : 4;
    while (cap < required) {
        if (cap > SIZE_MAX / 2)
            return false;
        cap *= 2;
    }
    if (cap > SIZE_MAX / sizeof(*names->rows))
        return false;
    AstPrivateDeclName *grown = realloc(names->rows, cap * sizeof(*grown));
    if (grown == NULL)
        return false;
    names->rows = grown;
    names->capacity = cap;
    return true;
}

static size_t
private_decl_name_row(const AstPrivateDeclNames *names, const ASTNode *decl)
{
    for (size_t i = 0; i < names->count; i++)
        if (names->rows[i].decl == decl)
            return i;
    return SIZE_MAX;
}

bool
ast_private_decl_names_add_take(AstPrivateDeclNames *names, ASTNode *decl,
                                char **source_name,
                                AstPrivateModuleExportPolicy module_export_policy)
{
    if (!private_decl_names_shape(names) || decl == NULL || source_name == NULL
        || (module_export_policy != AST_PRIV_MODULE_EXPORT_IMPLICIT
            && module_export_policy != AST_PRIV_MODULE_EXPORT_EXPLICIT)
        || *source_name == NULL || **source_name == '\0'
        || decl->origin_path == NULL || ast_declaration_name(decl) == NULL
        || private_decl_name_row(names, decl) != SIZE_MAX
        || names->count == SIZE_MAX
        || !private_decl_names_reserve(names, names->count + 1))
        return false;
    names->rows[names->count++] = (AstPrivateDeclName) {
        .decl = decl, .source_qualified_name = *source_name,
        .origin_path = decl->origin_path, .kind = decl->type,
        .line = decl->line, .column = decl->column,
        .module_export_policy = module_export_policy
    };
    *source_name = NULL;
    return true;
}

void
ast_private_decl_names_destroy(AstPrivateDeclNames *names)
{
    if (names == NULL)
        return;
    for (size_t i = 0; i < names->count; i++)
        free(names->rows[i].source_qualified_name);
    free(names->rows);
    *names = (AstPrivateDeclNames){0};
}

const AstPrivateDeclNames *
ast_program_private_decl_names(const ASTNode *program)
{
    return program != NULL && program->type == AST_PROGRAM
        ? &program->data.program.private_decl_names : NULL;
}

/* Rows are checked only against live root-owned declarations. Never
 * dereference a row's borrowed pointers before its current owner matches. */
static bool
private_decl_names_ready(const ASTNode *program, const AstPrivateDeclNames *names)
{
    if (program == NULL || program->type != AST_PROGRAM ||
        program->data.program.count > program->data.program.capacity ||
        (program->data.program.count && !program->data.program.statements) ||
        !private_decl_names_shape(names))
        return false;
    for (size_t i = 0; i < names->count; i++) {
        const AstPrivateDeclName *row = &names->rows[i];
        ASTNode *decl = NULL;
        size_t matches = 0;
        for (size_t j = 0; j < program->data.program.count; j++)
            if (program->data.program.statements[j] == row->decl) {
                decl = program->data.program.statements[j];
                matches++;
            }
        if (matches != 1 || decl == NULL || row->source_qualified_name == NULL
            || (row->module_export_policy != AST_PRIV_MODULE_EXPORT_IMPLICIT
                && row->module_export_policy != AST_PRIV_MODULE_EXPORT_EXPLICIT)
            || decl->origin_path == NULL || decl->origin_path != row->origin_path
            || decl->type != row->kind || decl->line != row->line
            || decl->column != row->column || !decl->has_explicit_access
            || decl->is_exported || (decl->access != ACCESS_PRIVATE
                && decl->access != ACCESS_PROTECTED)
            || ast_declaration_name(decl) == NULL
            || strcmp(row->source_qualified_name, ast_declaration_name(decl)) == 0
            || private_decl_name_row(names, decl) != i)
            return false;
        for (size_t j = 0; j < i; j++)
            if (names->rows[j].source_qualified_name == row->source_qualified_name)
                return false;
    }
    return true;
}

bool
ast_program_private_decl_names_install_take(ASTNode *program,
                                           AstPrivateDeclNames *names)
{
    if (program == NULL || program->type != AST_PROGRAM || names == NULL
        || !private_decl_names_shape(&program->data.program.private_decl_names)
        || program->data.program.private_decl_names.rows != NULL
        || !private_decl_names_ready(program, names))
        return false;
    program->data.program.private_decl_names = *names;
    *names = (AstPrivateDeclNames){0};
    return true;
}

bool
ast_program_private_decl_names_seal(ASTNode *program)
{
    if (program == NULL || program->type != AST_PROGRAM)
        return false;
    AstPrivateDeclNames *names = &program->data.program.private_decl_names;
    if (!private_decl_names_shape(names))
        return false;
    /* Programmatic read-only ASTs need not carry mutable statement capacity.
     * With no private source occurrences there is no authority to seal. */
    if (names->count == 0)
        return true;
    if (!private_decl_names_ready(program, names))
        return false;
    for (size_t i = 0; i < names->count; i++) {
        uint32_t id = ast_node_stable_id(names->rows[i].decl);
        size_t matches = 0;
        if (id == 0)
            return false;
        for (size_t j = 0; j < program->data.program.count; j++)
            if (ast_node_stable_id(program->data.program.statements[j]) == id)
                matches++;
        if (matches != 1)
            return false;
    }
    for (size_t i = 0; i < names->count; i++)
        names->rows[i].sealed_decl_id = ast_node_stable_id(names->rows[i].decl);
    return true;
}

static void
private_decl_name_remove(AstPrivateDeclNames *names, size_t row)
{
    if (row >= names->count)
        return;
    free(names->rows[row].source_qualified_name);
    memmove(names->rows + row, names->rows + row + 1,
            (names->count - row - 1) * sizeof(*names->rows));
    names->count--;
}

static void
private_decl_names_invalidate_seal(AstPrivateDeclNames *names)
{
    for (size_t i = 0; i < names->count; i++)
        names->rows[i].sealed_decl_id = 0;
}

bool
ast_program_append_statement(ASTNode* node, ASTNode* statement)
{
    if (node == NULL || node->type != AST_PROGRAM || statement == NULL ||
        !private_decl_names_shape(&node->data.program.private_decl_names))
        return false;
    if (!ast_append_node(&node->data.program.statements,
                         &node->data.program.count,
                         &node->data.program.capacity, statement))
        return false;
    private_decl_names_invalidate_seal(&node->data.program.private_decl_names);
    return true;
}

ASTNode*
ast_program_detach_statement(ASTNode* node, size_t index)
{
    ASTNode *statement;

    if (node == NULL || node->type != AST_PROGRAM
        || index >= node->data.program.count
        || node->data.program.count > node->data.program.capacity
        || node->data.program.statements == NULL) {
        return NULL;
    }

    statement = node->data.program.statements[index];
    /* A diagnostic source occurrence must move with its declaration. */
    if (!private_decl_names_shape(&node->data.program.private_decl_names) ||
        private_decl_name_row(&node->data.program.private_decl_names, statement)
            != SIZE_MAX)
        return NULL;
    node->data.program.statements[index] = NULL;
    private_decl_names_invalidate_seal(&node->data.program.private_decl_names);
    return statement;
}

bool
ast_program_move_statement_take(ASTNode *dst, ASTNode *src, size_t index)
{
    if (dst == NULL || src == NULL || dst == src || dst->type != AST_PROGRAM
        || src->type != AST_PROGRAM || index >= src->data.program.count)
        return false;
    AstPrivateDeclNames *a = &dst->data.program.private_decl_names;
    AstPrivateDeclNames *b = &src->data.program.private_decl_names;
    if (!private_decl_names_ready(dst, a) || !private_decl_names_ready(src, b))
        return false;
    ASTNode *decl = src->data.program.statements[index];
    if (decl == NULL || private_decl_name_row(a, decl) != SIZE_MAX)
        return false;
    size_t source_matches = 0;
    for (size_t j = 0; j < src->data.program.count; j++)
        if (src->data.program.statements[j] == decl)
            source_matches++;
    if (source_matches != 1)
        return false;
    for (size_t j = 0; j < dst->data.program.count; j++)
        if (dst->data.program.statements[j] == decl)
            return false;
    size_t row = private_decl_name_row(b, decl);
    if (row != SIZE_MAX)
        for (size_t i = 0; i < a->count; i++)
            if (a->rows[i].source_qualified_name == b->rows[row].source_qualified_name)
                return false;
    if (row != SIZE_MAX && (a->count == SIZE_MAX ||
                           !private_decl_names_reserve(a, a->count + 1)))
        return false;
    if (!ast_program_append_statement(dst, decl))
        return false;
    if (row != SIZE_MAX) {
        a->rows[a->count] = b->rows[row];
        a->rows[a->count++].sealed_decl_id = 0;
        memmove(b->rows + row, b->rows + row + 1,
                (b->count - row - 1) * sizeof(*b->rows));
        b->count--;
    }
    src->data.program.statements[index] = NULL;
    private_decl_names_invalidate_seal(b);
    return true;
}

bool
ast_program_splice_take(ASTNode* node,
                        size_t index,
                        ASTNode* replacement_program)
{
    ASTNode **merged = NULL;
    ASTNode **old_statements;
    ASTNode **replacement_statements;
    ASTNode *removed;
    size_t old_count;
    size_t replacement_count;
    size_t merged_count;

    if (node == NULL || node->type != AST_PROGRAM
        || replacement_program == NULL
        || replacement_program->type != AST_PROGRAM
        || node == replacement_program
        || index >= node->data.program.count
        || node->data.program.count > node->data.program.capacity
        || node->data.program.statements == NULL
        || node->data.program.statements[index] == replacement_program) {
        return false;
    }

    AstPrivateDeclNames *a = &node->data.program.private_decl_names;
    AstPrivateDeclNames *b = &replacement_program->data.program.private_decl_names;
    if (!private_decl_names_ready(node, a) ||
        !private_decl_names_ready(replacement_program, b) ||
        b->count > SIZE_MAX - a->count)
        return false;
    for (size_t j = 0; j < b->count; j++)
        for (size_t k = 0; k < node->data.program.count; k++)
            if (node->data.program.statements[k] == b->rows[j].decl)
                return false;
    for (size_t j = 0; j < a->count; j++)
        for (size_t k = 0; k < b->count; k++)
            if (a->rows[j].source_qualified_name == b->rows[k].source_qualified_name)
                return false;
    for (size_t j = 0; j < a->count; j++)
        for (size_t k = 0; k < replacement_program->data.program.count; k++)
            if (replacement_program->data.program.statements[k] == a->rows[j].decl)
                return false;
    old_count = node->data.program.count;
    replacement_count = replacement_program->data.program.count;
    if (replacement_count > SIZE_MAX - (old_count - 1))
        return false;
    merged_count = old_count - 1 + replacement_count;
    if (merged_count > SIZE_MAX / sizeof(ASTNode *))
        return false;

    if (merged_count > 0) {
        merged = malloc(merged_count * sizeof(ASTNode *));
        if (merged == NULL)
            return false;
    }

    if (!private_decl_names_reserve(a, a->count + b->count)) {
        free(merged);
        return false;
    }
    old_statements = node->data.program.statements;
    replacement_statements = replacement_program->data.program.statements;
    removed = old_statements[index];

    for (size_t i = 0; i < index; i++)
        merged[i] = old_statements[i];
    for (size_t i = 0; i < replacement_count; i++)
        merged[index + i] = replacement_statements[i];
    for (size_t i = index + 1; i < old_count; i++)
        merged[i - 1 + replacement_count] = old_statements[i];

    node->data.program.statements = merged;
    node->data.program.count = merged_count;
    node->data.program.capacity = merged_count;
    replacement_program->data.program.statements = NULL;
    replacement_program->data.program.count = 0;
    replacement_program->data.program.capacity = 0;

    private_decl_name_remove(a, private_decl_name_row(a, removed));
    if (b->count)
        memcpy(a->rows + a->count, b->rows, b->count * sizeof(*b->rows));
    a->count += b->count;
    private_decl_names_invalidate_seal(a);
    b->count = 0;
    ast_private_decl_names_destroy(b);
    free(old_statements);
    free(replacement_statements);
    ast_destroy(removed);
    return true;
}

bool
ast_program_replace_statements(ASTNode* node,
                               ASTNode** statements,
                               size_t count,
                               size_t capacity)
{
    if (node == NULL || node->type != AST_PROGRAM || capacity < count
        || !private_decl_names_shape(&node->data.program.private_decl_names)
        || node->data.program.private_decl_names.count != 0)
        return false;
    free(node->data.program.statements);
    node->data.program.statements = statements;
    node->data.program.count = count;
    node->data.program.capacity = capacity;
    return true;
}

void ast_add_statement(ASTNode* parent, ASTNode* statement) {
    if (parent->type == AST_PROGRAM) {
        (void)ast_program_append_statement(parent, statement);
    } else if (parent->type == AST_BLOCK) {
        ast_append_node(&parent->data.block.statements,
                        &parent->data.block.count,
                        &parent->data.block.capacity,
                        statement);
    } else if (parent->type == AST_EXTERN_BLOCK) {
        ast_append_node(&parent->data.extern_block.declarations,
                        &parent->data.extern_block.count,
                        &parent->data.extern_block.capacity,
                        statement);
    } else if (parent->type == AST_NAMESPACE_DECL) {
        ast_append_node(&parent->data.namespace_decl.statements,
                        &parent->data.namespace_decl.count,
                        &parent->data.namespace_decl.capacity,
                        statement);
    }
}

void ast_add_parallel_task(ASTNode* parallel, ASTNode* task) {
    if (parallel->type != AST_PARALLEL_BLOCK) return;

    ast_append_node(&parallel->data.parallel.tasks,
                    &parallel->data.parallel.task_count,
                    &parallel->data.parallel.task_capacity,
                    task);
}

void ast_add_argument(ASTNode* call, ASTNode* arg) {
    size_t old_count;

    if (call->type != AST_CALL) return;

    old_count = call->data.call.arg_count;
    if (old_count == SIZE_MAX
        || !ast_reserve_call_argument_capacity(call, old_count + 1)) {
        return;
    }

    call->data.call.arguments[call->data.call.arg_count++] = arg;
    if (call->data.call.arg_names != NULL) {
        call->data.call.arg_names[old_count] = NULL;
    }
}
