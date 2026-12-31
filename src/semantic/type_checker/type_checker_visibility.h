/*
 * Copyright (c) 2025 Pergyra Language Project
 * All rights reserved.
 *
 * Type checker visibility / access-control helpers.
 *
 * Exported by type_checker_visibility.c so other semantic owner modules can
 * reference these checks without hidden include-order coupling.
 */

#ifndef PGY_TYPE_CHECKER_VISIBILITY_H
#define PGY_TYPE_CHECKER_VISIBILITY_H

#include <stdbool.h>

#include "type_checker_internal.h"

/* True if `decl` (an AST_CLASS_DECL) names the same nominal type as
 * `object_type`'s runtime class. */
bool nominal_decl_matches_runtime_type(ASTNode *decl, Type *object_type);

/* True if a private member of `decl` is reachable from the current
 * host nominal scope in `ctx`.  Requires nominal_decl_matches_runtime_type. */
bool private_member_access_allowed(ASTNode *decl,
                                   Type *object_type,
                                   SemanticContext *ctx);

/* True if both module paths are non-NULL and refer to the same module. */
bool same_module_origin(const char *left, const char *right);

/* True if a member access on `decl` would cross a module boundary
 * relative to the current scope. */
bool cross_module_member_access(ASTNode *decl, SemanticContext *ctx);

/* Member-access policy gate: combines public/private/protected rules
 * with module boundary checks. */
bool explicit_member_access_allowed(ASTNode *decl,
                                    Type *object_type,
                                    AccessModifier access,
                                    bool has_explicit_access,
                                    SemanticContext *ctx);

/* A call by name. A method called with its receiver as an argument keeps the
 * access of the method, which is no module export of its own. */
bool callable_reference_allowed(ASTNode *callable, const ASTNode *site,
                                SemanticContext *ctx);

/* True if a type/declaration reference at `site` may resolve to `decl`.
 * Honors `is_exported`, ability access modifier, and cross-module rules. */
bool explicit_type_reference_allowed(ASTNode *decl,
                                     const ASTNode *site,
                                     SemanticContext *ctx);

/* Error-only source occurrence queries. They never return a declaration,
 * Symbol, Type, selected callee, or any permission to admit a reference. */
typedef enum {
    SEM_HIDDEN_DECL_NONE,
    SEM_HIDDEN_DECL_CONSTRUCTOR,
    SEM_HIDDEN_DECL_CALLABLE,
    SEM_HIDDEN_DECL_KIND,
    SEM_HIDDEN_DECL_AMBIGUOUS
} SemanticHiddenDeclDiagnostic;
SemanticHiddenDeclDiagnostic
semantic_hidden_decl_kind_diagnostic(SemanticContext *ctx, const ASTNode *site,
                                     const char *name, ASTNodeType kind);
bool semantic_report_hidden_call_diagnostic(SemanticContext *ctx, ASTNode *site,
                                           const char *source_lookup_name,
                                           const char *display_name);
const char *semantic_decl_diagnostic_display_name(SemanticContext *ctx,
                                                 const ASTNode *decl);
#endif /* PGY_TYPE_CHECKER_VISIBILITY_H */
