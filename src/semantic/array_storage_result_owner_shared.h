/* Declarations shared by array_storage_result_owner.c, array_storage_result_current.c. */

#ifndef PGY_ARRAY_STORAGE_RESULT_OWNER_SHARED_H
#define PGY_ARRAY_STORAGE_RESULT_OWNER_SHARED_H

/* Owned Array result traversal and literal-element lifetime are one return owner. */
#include "array_storage_deferred_preservation_internal.h"
#include "type_checker/type_checker_internal.h"
#include "slot_analyzer_internal.h"
#include "slot_summary.h"
#include "function_param_flow/function_param_publication_owner.h"
#include "function_param_flow/function_param_flow_summary_internal.h"
#include "function_param_flow/function_param_flow_loan_order.h"
#include "array_storage_release_owner.h"
#include "array_storage_element_lifetime_owner.h"
#include "collection_ownership_fact.h"
#include "default_aggregate_move_rule.h"
#include "loan_copy_landing_owner.h"

#include <string.h>

typedef struct ArrayStorageResultVisit {
    const ASTNode *decl;
    const struct ArrayStorageResultVisit *parent;
} ArrayStorageResultVisit;

bool
owned_string_call_current(SemanticContext *ctx, const ASTNode *call,
    const ArrayStorageResultVisit *visit);
bool
owned_function_result_replay(SemanticContext *ctx, ASTNode *decl,
    const Type *result, const ArrayStorageResultVisit *parent, bool elements,
    const ASTNode *result_call, bool prepare,
    ArrayStorageLiteralResultObserver observer, void *user);
bool
owned_function_result_current(SemanticContext *ctx, ASTNode *decl,
    const Type *result, const ArrayStorageResultVisit *parent, bool elements,
    const ASTNode *result_call);
bool
generic_function_result_current(SemanticContext *ctx, const ASTNode *call,
    const ArrayStorageResultVisit *parent);
bool
owned_string_result_plan_current(SemanticContext *ctx, ASTNode *decl,
    const Type *result, const ArrayStorageResultVisit *parent,
    const ASTNode *result_call);
bool
literal_return_current(SemanticContext *ctx,
    const FunctionParamFlowIndexClaims *claims, const ArrayStorageOwnedReturn *event,
    const ASTNode **declaration_out, const ASTNode **literal_out);

#endif
