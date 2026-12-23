/* Declarations shared by ast_identity.c, ast_identity_node.c, ast_identity_api.c. */

#ifndef PGY_AST_IDENTITY_SHARED_H
#define PGY_AST_IDENTITY_SHARED_H

/*
 * Copyright (c) 2026 Pergyra Language Project
 * AST stable identity assignment.
 */

#include "ast.h"
#include "ast_api.h"
#include "../common/string_compat.h"

#include <stdint.h>
#include <stdlib.h>

typedef struct {
    uint64_t next_id;
    bool exhausted;
    bool preserve_existing;
    bool inspect_only;
    FuncParam **params;
    size_t param_count;
    size_t param_capacity;
    /* Nodes whose identity is listed, gathered by an inspecting walk. */
    const uint32_t *collect_ids;
    size_t collect_count;
    ASTNode **collected;
    size_t collected_count, collected_capacity;
    /* Called on each node before its children, which it may replace. */
    void (*visit)(ASTNode *node, void *context);
    void *visit_context;
} AstIdentityState;

void
ast_collect_listed(AstIdentityState *state, ASTNode *node);
uint32_t
ast_take_stable_id(AstIdentityState *next_id);
uint32_t
ast_complete_id(AstIdentityState *state, uint32_t existing);
void
ast_assign_array(ASTNode **nodes, size_t count, AstIdentityState *next_id);
void
ast_assign_generic_params(GenericParams *params, AstIdentityState *next_id);
void
ast_assign_where_clause(WhereClause *where, AstIdentityState *next_id);
void
ast_assign_params(FuncParam **params, size_t count, AstIdentityState *next_id);
void
ast_assign_fields(ClassField **fields, size_t count, AstIdentityState *next_id);
void
ast_assign_enum_variant_params(ASTNode *node, AstIdentityState *next_id);
void
ast_assign_decl_methods(ASTNode *node, AstIdentityState *next_id);
void
ast_assign_node(ASTNode *node, AstIdentityState *next_id);

#endif
