/* Declarations shared by type_checker_expr_member.c, type_checker_expr_member_access.c. */

#ifndef PGY_TYPE_CHECKER_EXPR_MEMBER_SHARED_H
#define PGY_TYPE_CHECKER_EXPR_MEMBER_SHARED_H

// Typed member resolution and publication; expression dispatch owns entry.
#include <stdlib.h>
#include <string.h>
#include "type_checker_internal.h"
#include "type_checker_visibility.h"
#include "../function_param_flow/function_param_publication_owner.h"
#include "../function_param_flow/function_param_publication_internal.h"
#include "../function_param_flow/function_param_flow_summary_internal.h"
#include "../callable_capability_inference.h"
#include "../../common/string_compat.h"
#include "../diag_codes.h"

typedef struct {
    ASTNode *declaration;
    Type *bound_type;
    Type *field_type;
    PgyDeclField field;
    size_t field_ordinal;
    size_t field_count;
    bool found;
} GenericBoundFieldSelection;

bool
generic_bound_field_select(SemanticContext *ctx, const ASTNode *caller,
    const Type *receiver_type, const char *field_name,
    GenericBoundFieldSelection *selection);
void
projection_record_member(SemanticContext *ctx, ASTNode *value,
    ASTNode *receiver, const Type *receiver_type, ASTNode *declaration,
    size_t ordinal, size_t count, PgyDeclField field,
    const Type *field_type, const Type *result_type);
bool
semantic_param_publication_projection_root_current(const SemanticContext *ctx,
    const ASTNode *value, ASTNode **caller_out, ASTNode **root_out);
bool semantic_param_publication_member_projection_syntax_current(const ASTNode *value,
    const ASTNode *caller, const PublishedProjection *p);

#endif
