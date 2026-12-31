/*
 * Copyright (c) 2025 Pergyra Language Project
 * All rights reserved.
 *
 * Type checker visibility / access-control helpers (implementation).
 *
 * Visibility checks are owned by this translation unit and exported through a
 * narrow internal header so the rest of the type checker does not depend on
 * include-order side effects.
 */

#include <string.h>

#include "type_checker_visibility.h"
#include "../diag_codes.h"
#include "parser/ast_api.h"

bool
nominal_decl_matches_runtime_type(ASTNode *decl, Type *object_type)
{
    return decl != NULL
        && decl->type == AST_CLASS_DECL
        && object_type != NULL
        && object_type->kind == TYPE_KIND_CLASS
        && ast_class_name(decl) != NULL
        && object_type->name != NULL
        && strcmp(ast_class_name(decl), object_type->name) == 0;
}

/* Whether the body being checked belongs to `decl`. */
static bool
inside_class_decl(const ASTNode *decl, SemanticContext *ctx)
{
    ASTNode *host = current_host_decl(ctx);

    if (decl == NULL || host == NULL || host->type != AST_CLASS_DECL)
        return false;

    if (host == decl)
        return true;

    return ast_class_name(host) != NULL
        && ast_class_name(decl) != NULL
        && strcmp(ast_class_name(host), ast_class_name(decl)) == 0;
}

bool
private_member_access_allowed(ASTNode *decl, Type *object_type, SemanticContext *ctx)
{
    return nominal_decl_matches_runtime_type(decl, object_type)
        && inside_class_decl(decl, ctx);
}

bool
same_module_origin(const char *left, const char *right)
{
    return left != NULL && right != NULL && strcmp(left, right) == 0;
}

bool
cross_module_member_access(ASTNode *decl, SemanticContext *ctx)
{
    if (decl == NULL || ctx == NULL)
        return false;
    if (ctx->current_module_path == NULL || decl->origin_path == NULL)
        return false;
    return !same_module_origin(ctx->current_module_path, decl->origin_path);
}

static bool
member_access_allowed(ASTNode *decl, AccessModifier access,
                      bool has_explicit_access, bool inside, SemanticContext *ctx)
{
    if (!has_explicit_access || access == ACCESS_PUBLIC || inside)
        return true;
    if (access == ACCESS_PRIVATE)
        return false;
    return access != ACCESS_PROTECTED || !cross_module_member_access(decl, ctx);
}

bool
explicit_member_access_allowed(ASTNode *decl,
                               Type *object_type,
                               AccessModifier access,
                               bool has_explicit_access,
                               SemanticContext *ctx)
{
    return member_access_allowed(decl, access, has_explicit_access,
        private_member_access_allowed(decl, object_type, ctx), ctx);
}

bool
explicit_type_reference_allowed(ASTNode *decl, const ASTNode *site, SemanticContext *ctx)
{
    const char *site_module = NULL;

    if (decl == NULL || site == NULL || ctx == NULL)
        return true;
    site_module = site->origin_path != NULL
        ? site->origin_path
        : ctx->current_module_path;
    if (site_module == NULL || decl->origin_path == NULL)
        return true;
    if (same_module_origin(site_module, decl->origin_path))
        return true;
    if (decl->type == AST_ABILITY_DECL) {
        if (!ast_ability_has_explicit_access(decl))
            return true;
        return ast_ability_access(decl) == ACCESS_PUBLIC;
    }
    return decl->is_exported;
}

bool
callable_reference_allowed(ASTNode *callable, const ASTNode *site,
                           SemanticContext *ctx)
{
    ASTNode *host = ast_func_param_is_written_receiver(ast_func_param(callable, 0))
        ? semantic_host_index_callable_owner(ctx, callable) : NULL;
    if (host == NULL)
        return explicit_type_reference_allowed(callable, site, ctx);
    return member_access_allowed(host, ast_func_access(callable),
        ast_func_has_explicit_access(callable), inside_class_decl(host, ctx), ctx);
}

/* Compare the borrowed row pointer to a current host index entry before
 * reading the declaration. The index belongs to the active semantic root. */
static const ASTNode *
private_name_current_decl(SemanticContext *ctx, const AstPrivateDeclName *row)
{
    if (ctx == NULL || ctx->program_root == NULL || row == NULL
        || row->decl == NULL || row->source_qualified_name == NULL
        || (row->module_export_policy != AST_PRIV_MODULE_EXPORT_IMPLICIT
            && row->module_export_policy != AST_PRIV_MODULE_EXPORT_EXPLICIT))
        return NULL;
    const ASTNode *decl = NULL;
    size_t matches = 0;
    for (size_t i = 0; i < ctx->host_decl_index.count; i++)
        if (ctx->host_decl_index.decls[i] == row->decl) {
            decl = ctx->host_decl_index.decls[i];
            matches++;
        }
    if (matches != 1 || decl == NULL || decl->type != row->kind
        || decl->origin_path == NULL || decl->origin_path != row->origin_path
        || decl->line != row->line || decl->column != row->column
        || row->sealed_decl_id == 0
        || ast_node_stable_id(decl) != row->sealed_decl_id || !decl->has_explicit_access
        || (decl->access != ACCESS_PRIVATE && decl->access != ACCESS_PROTECTED)
        || decl->is_exported
        || ast_declaration_name(decl) == NULL
        || semantic_host_index_find_decl_by_name(ctx, decl->type,
                                     ast_declaration_name(decl)) != decl)
        return NULL;
    return decl;
}

static SemanticHiddenDeclDiagnostic
hidden_decl_call_kind(ASTNodeType kind)
{
    switch (kind) {
        case AST_CLASS_DECL:
        case AST_PARTY_DECL:
        case AST_RELATION_DECL:
        case AST_EFFECT_DECL:
        case AST_ROSTER_DECL:
        case AST_WORLD_DECL:
        case AST_ZONE_DECL:
            return SEM_HIDDEN_DECL_CONSTRUCTOR;
        case AST_FUNC_DECL:
        case AST_EVENT_DECL:
            return SEM_HIDDEN_DECL_CALLABLE;
        default:
            return SEM_HIDDEN_DECL_NONE;
    }
}

static SemanticHiddenDeclDiagnostic
hidden_decl_diagnostic(SemanticContext *ctx, const ASTNode *site,
                       const char *name, ASTNodeType expected_kind, bool call)
{
    if (ctx == NULL || site == NULL || name == NULL)
        return SEM_HIDDEN_DECL_NONE;
    const char *site_path = site->origin_path != NULL ? site->origin_path
        : ctx->current_module_path;
    const AstPrivateDeclNames *names =
        ast_program_private_decl_names(ctx->program_root);
    if (site_path == NULL || names == NULL || names->count > names->capacity
        || (names->count != 0 && names->rows == NULL))
        return SEM_HIDDEN_DECL_NONE;
    SemanticHiddenDeclDiagnostic found = SEM_HIDDEN_DECL_NONE;
    for (size_t i = 0; i < names->count; i++) {
        const AstPrivateDeclName *row = &names->rows[i];
        const ASTNode *decl = private_name_current_decl(ctx, row);
        if (decl == NULL || same_module_origin(site_path, decl->origin_path)
            || strcmp(row->source_qualified_name, name) != 0)
            continue;
        /* Missing calls into an explicit-export module must not expose
         * non-exported declarations. Implicit-export modules preserve the
         * established explicit-private visibility diagnostic instead.
         * This does not affect resolved references or typed contract errors. */
        if (call && row->module_export_policy != AST_PRIV_MODULE_EXPORT_IMPLICIT)
            continue;
        SemanticHiddenDeclDiagnostic kind = call ? hidden_decl_call_kind(decl->type)
            : (decl->type == expected_kind ? SEM_HIDDEN_DECL_KIND : SEM_HIDDEN_DECL_NONE);
        if (kind == SEM_HIDDEN_DECL_NONE)
            continue;
        if (found != SEM_HIDDEN_DECL_NONE)
            return SEM_HIDDEN_DECL_AMBIGUOUS;
        found = kind;
    }
    return found;
}

SemanticHiddenDeclDiagnostic
semantic_hidden_decl_kind_diagnostic(SemanticContext *ctx, const ASTNode *site,
                                     const char *name, ASTNodeType kind)
{
    return hidden_decl_diagnostic(ctx, site, name, kind, false);
}

bool
semantic_report_hidden_call_diagnostic(SemanticContext *ctx, ASTNode *site,
                                      const char *source_lookup_name,
                                      const char *display_name)
{
    SemanticHiddenDeclDiagnostic kind = hidden_decl_diagnostic(ctx, site,
        source_lookup_name, AST_CLASS_DECL, true);
    if (kind == SEM_HIDDEN_DECL_NONE)
        return false;
    if (kind == SEM_HIDDEN_DECL_AMBIGUOUS) {
        semantic_error_with_hints(ctx, PGY_CODE_SEM_VISIBILITY_BOUNDARY,
            PGY_CAUSE_VISIBILITY_BOUNDARY_CROSS, PGY_FIX_WIDEN_VISIBILITY_OR_MOVE_CALLER,
            site, "Call '%s' refers to multiple inaccessible declarations",
            display_name);
    } else if (kind == SEM_HIDDEN_DECL_CONSTRUCTOR) {
        semantic_error_with_hints(ctx, PGY_CODE_SEM_CLASS_CONTRACT_INVALID,
            PGY_CAUSE_CLASS_CONTRACT, PGY_FIX_SATISFY_GENERIC_BOUND_OR_WIDEN,
            site, "Constructor '%s' is not accessible across the current visibility boundary",
            display_name);
    } else {
        semantic_error_with_hints(ctx, PGY_CODE_SEM_VISIBILITY_BOUNDARY,
            PGY_CAUSE_VISIBILITY_BOUNDARY_CROSS, PGY_FIX_WIDEN_VISIBILITY_OR_MOVE_CALLER,
            site, "Callable '%s' is not accessible across the current visibility boundary",
            display_name);
    }
    return true;
}

const char *
semantic_decl_diagnostic_display_name(SemanticContext *ctx, const ASTNode *decl)
{
    if (ctx == NULL || decl == NULL)
        return NULL;
    const AstPrivateDeclNames *names =
        ast_program_private_decl_names(ctx->program_root);
    if (names == NULL || names->count > names->capacity ||
        (names->count && names->rows == NULL))
        return NULL;
    const char *found = NULL;
    for (size_t i = 0; i < names->count; i++) {
        const AstPrivateDeclName *row = &names->rows[i];
        if (row->decl != decl)
            continue;
        if (found != NULL || private_name_current_decl(ctx, row) != decl)
            return NULL;
        found = row->source_qualified_name;
    }
    return found;
}
