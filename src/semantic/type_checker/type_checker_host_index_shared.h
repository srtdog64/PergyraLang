/* Declarations shared by type_checker_host_index.c, type_checker_host_index_callee.c. */

#ifndef PGY_TYPE_CHECKER_HOST_INDEX_SHARED_H
#define PGY_TYPE_CHECKER_HOST_INDEX_SHARED_H

#include <stdlib.h>
#include <string.h>

#include "type_checker_internal.h"
#include "../function_param_flow/function_param_publication_internal.h"
#include "../callable_capability_inference.h"

bool
host_decl_index_append(SemanticContext *ctx, ASTNode *decl);
bool
host_decl_index_append_nested_callable(SemanticContext *ctx, ASTNode *decl,
                                       ASTNode *alias_owner);
int
host_nested_callable_compare(const void *left, const void *right);
bool
host_role_for_type_append(SemanticContext *ctx, ASTNode *decl,
                          size_t source_order);
int
host_role_for_type_compare(const void *left, const void *right);
size_t
host_decl_key_hash(ASTNodeType type, const char *name);
void
host_decl_index_build_hash(SemanticContext *ctx);
bool semantic_param_publication_formal_for_actual(const SemanticContext *ctx,
    const ASTNode *call, size_t actual, size_t *formal);

#endif
