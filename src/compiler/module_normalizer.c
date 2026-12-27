/*
 * Copyright (c) 2025 Pergyra Language Project
 * All rights reserved.
 */

#include "module_normalizer.h"
#include "module_normalizer_internal.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "../common/string_compat.h"
#include "../parser/ast_api.h"

typedef struct
{
    ASTNode **items;
    size_t    count;
    size_t    capacity;
} ASTVec;

static bool
astvec_push(ASTVec *vec, ASTNode *node)
{
    if (vec->count == vec->capacity) {
        size_t next = 8;
        if (vec->capacity != 0) {
            if (vec->capacity > SIZE_MAX / 2)
                return false;
            next = vec->capacity * 2;
        }
        if (next > SIZE_MAX / sizeof(ASTNode *)) {
            return false;
        }
        ASTNode **grown = realloc(vec->items, next * sizeof(ASTNode *));
        if (grown == NULL)
            return false;
        vec->items = grown;
        vec->capacity = next;
    }
    vec->items[vec->count++] = node;
    return true;
}

static char *
join_names(const char *a, const char *b)
{
    size_t alen = a != NULL ? strlen(a) : 0;
    size_t blen = b != NULL ? strlen(b) : 0;
    if (alen > SIZE_MAX - blen - 1)
        return NULL;
    char *result = malloc(alen + blen + 1);
    if (result == NULL)
        return NULL;
    if (alen > 0)
        memcpy(result, a, alen);
    if (blen > 0)
        memcpy(result + alen, b, blen);
    result[alen + blen] = '\0';
    return result;
}

static char *
namespace_prefix_join(const char *prefix, const char *name)
{
    size_t plen = prefix != NULL ? strlen(prefix) : 0;
    size_t nlen = strlen(name);
    if (plen > SIZE_MAX - nlen - 2)
        return NULL;
    char *result = malloc(plen + nlen + 2);
    if (result == NULL)
        return NULL;
    if (plen > 0)
        memcpy(result, prefix, plen);
    memcpy(result + plen, name, nlen);
    result[plen + nlen] = '_';
    result[plen + nlen + 1] = '\0';
    return result;
}

static bool
module_has_explicit_exports_in_stmt(ASTNode *node)
{
    if (node == NULL)
        return false;
    if (node->has_explicit_export)
        return true;
    if (node->type == AST_NAMESPACE_DECL) {
        for (size_t i = 0; i < ast_namespace_statement_count(node); i++) {
            if (module_has_explicit_exports_in_stmt(
                    ast_namespace_statement(node, i))) {
                return true;
            }
        }
    }
    return false;
}

static bool
module_has_explicit_exports(ASTNode *program)
{
    if (program == NULL || program->type != AST_PROGRAM)
        return false;
    for (size_t i = 0; i < ast_program_statement_count(program); i++) {
        if (module_has_explicit_exports_in_stmt(
                ast_program_statement(program, i))) {
            return true;
        }
    }
    return false;
}

static bool
normalize_statement_list(ASTNode **statements,
                         size_t count,
                         const char *public_prefix,
                         const char *private_prefix,
                         bool imported,
                         bool has_explicit_exports,
                         bool inherited_export,
                         ModuleRenameScope *parent_scope,
                         ASTVec *flat, ASTVec *namespace_shells,
                         AstPrivateDeclNames *private_names)
{
    ModuleRenameScope scope = { .parent = parent_scope,
        .lexical_statements = statements, .lexical_count = count };
    ModuleShadowNames shadow = {0};

    for (size_t i = 0; i < count; i++) {
        ASTNode *stmt = statements[i];
        const char *name;
        if (stmt == NULL || stmt->type == AST_NAMESPACE_DECL)
            continue;
        bool explicit_private =
            stmt->has_explicit_access
            && (stmt->access == ACCESS_PRIVATE || stmt->access == ACCESS_PROTECTED);
        /* Imported explicit privacy owns the name as well as the export bit.
         * The root module retains its local spelling. Inherited exports and
         * implicit exports still publish declarations without private access. */
        bool visible = !imported || (!explicit_private
            && (!has_explicit_exports || inherited_export || stmt->is_exported));
        name = ast_declaration_name(stmt);
        if (name == NULL) {
            /* An intent has no renamable name slot, so it keeps its name,
             * but it takes the file's export visibility like a function:
             * a file with no `export` publishes it, one with exports keeps
             * it private unless it is exported. */
            if (imported && stmt->type == AST_INTENT_DECL)
                stmt->is_exported = visible && !explicit_private;
            continue;
        }

        char *public_name = join_names(public_prefix, name);
        char *final_name = visible
            ? pergyra_strdup(public_name)
            : join_names(private_prefix, public_name);
        if (public_name == NULL || final_name == NULL) {
            free(public_name);
            free(final_name);
            module_rename_scope_destroy(&scope);
            module_shadow_destroy(&shadow);
            return false;
        }

        if (imported && explicit_private && strcmp(public_name, final_name) != 0
            && !ast_private_decl_names_add_take(private_names, stmt, &public_name,
                    has_explicit_exports ? AST_PRIV_MODULE_EXPORT_EXPLICIT
                                         : AST_PRIV_MODULE_EXPORT_IMPLICIT)) {
            free(public_name);
            free(final_name);
            module_rename_scope_destroy(&scope);
            module_shadow_destroy(&shadow);
            return false;
        }

        if (strcmp(name, final_name) != 0) {
            if (!module_rename_scope_add(&scope, name, final_name, stmt)
                || !ast_replace_declaration_name_copy(stmt, final_name)) {
                free(public_name);
                free(final_name);
                module_rename_scope_destroy(&scope);
                module_shadow_destroy(&shadow);
                return false;
            }
        }

        free(public_name);
        free(final_name);

        if (imported)
            stmt->is_exported = visible && !explicit_private;
    }

    for (size_t i = 0; i < count; i++) {
        ASTNode *stmt = statements[i];
        if (stmt == NULL)
            continue;
        if (stmt->type == AST_NAMESPACE_DECL) {
            char *child_prefix =
                namespace_prefix_join(public_prefix, ast_namespace_name(stmt));
            size_t child_count = 0;
            ASTNode **children = ast_namespace_statements(stmt, &child_count);
            bool child_export = inherited_export || stmt->is_exported;
            if (child_prefix == NULL
                || !normalize_statement_list(children,
                                             child_count,
                                             child_prefix,
                                             private_prefix,
                                             imported,
                                             has_explicit_exports,
                                             child_export,
                                             &scope,
                                             flat, namespace_shells, private_names)) {
                free(child_prefix);
                module_rename_scope_destroy(&scope);
                module_shadow_destroy(&shadow);
                return false;
            }
            free(child_prefix);
            /* The original root still owns the unflattened graph until
             * final statement replacement succeeds. Defer shell destruction
             * so later allocation failure cannot leave a dangling root. */
            if (!astvec_push(namespace_shells, stmt)) {
                module_rename_scope_destroy(&scope);
                module_shadow_destroy(&shadow);
                return false;
            }
            continue;
        }

        module_normalizer_normalize_node_refs(stmt, &scope, &shadow);
        if (scope.failed || !astvec_push(flat, stmt)) {
            module_rename_scope_destroy(&scope);
            module_shadow_destroy(&shadow);
            return false;
        }
    }

    module_rename_scope_destroy(&scope);
    module_shadow_destroy(&shadow);
    return true;
}

bool
module_normalize_ast(ASTNode *program, bool imported, const char *private_prefix)
{
    if (program == NULL || program->type != AST_PROGRAM)
        return false;

    ASTVec flat = {0};
    ASTVec namespace_shells = {0};
    AstPrivateDeclNames private_names = {0};
    bool has_explicit = imported && module_has_explicit_exports(program);
    size_t statement_count = 0;
    ASTNode **statements = ast_program_statements(program, &statement_count);
    bool ok = normalize_statement_list(statements,
                                       statement_count,
                                       "",
                                       private_prefix != NULL ? private_prefix : "",
                                       imported,
                                       has_explicit,
                                       false,
                                       NULL,
                                       &flat, &namespace_shells, &private_names);
    if (!ok) {
        free(flat.items);
        free(namespace_shells.items);
        ast_private_decl_names_destroy(&private_names);
        return false;
    }

    if (!ast_program_replace_statements(program,
                                        flat.items,
                                        flat.count,
                                        flat.capacity)) {
        free(flat.items);
        free(namespace_shells.items);
        ast_private_decl_names_destroy(&private_names);
        return false;
    }
    /* Statement replacement is now the sole ownership commit. Shells
     * were collected postorder; shell-only destruction never touches the
     * transferred declaration children. */
    for (size_t i = 0; i < namespace_shells.count; i++)
        ast_destroy_namespace_shell_only(namespace_shells.items[i]);
    free(namespace_shells.items);
    if (!ast_program_private_decl_names_install_take(program, &private_names)) {
        ast_private_decl_names_destroy(&private_names);
        return false;
    }
    return true;
}
