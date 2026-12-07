/* Declarations shared by collection_ownership_fact_result.c, collection_ownership_fact_mutation_effect.c, collection_ownership_fact_owned_string_candidate.c, collection_ownership_fact_owned_string_results.c. */

#ifndef PGY_COLLECTION_OWNERSHIP_FACT_RESULT_SHARED_H
#define PGY_COLLECTION_OWNERSHIP_FACT_RESULT_SHARED_H

#include "collection_ownership_fact_internal.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "diag_codes.h"
#include "symbol_table.h"
#include "type_checker.h"
#include "type_checker/type_checker_internal.h"
#include "function_param_flow/function_param_publication_owner.h"
#include "function_param_flow/function_param_publication_internal.h"
#include "function_param_flow/function_param_flow_summary_internal.h"
#include "formal_string_store_landing_owner.h"
#include "array_storage_deferred_preservation_owner.h"
#include "array_storage_release_owner.h"
#include "array_storage_element_lifetime_owner.h"
#include "collection_owned_element_requirement_owner.h"
#include "indexed_string_borrow_owner.h"
#include "indexed_string_result_inputs.h"
#include "loan_copy_landing_owner.h"
#include "region_retention_summary.h"
#include "../parser/ast_api.h"

typedef enum {
    OWNED_STRING_PARAMETER_PUSH,
    OWNED_STRING_PARAMETER_POP
} OwnedStringParameterMutation;

typedef struct OwnedStringResultVisit {
    const ASTNode *decl;
    const struct OwnedStringResultVisit *parent;
} OwnedStringResultVisit;

typedef struct OwnedStringExpressionVisit {
    const ASTNode *expression;
    const struct OwnedStringExpressionVisit *parent;
} OwnedStringExpressionVisit;

typedef struct {
    size_t static_count;
    bool saw_return, saw_owned, count_overflow;
} OwnedStringReturnScan;

bool
collection_call_is_unshadowed_builtin(const ASTNode *expr,
                                      const char *expected_name);
bool
collection_effect_publish(ASTNode *call,
    PgyCollectionOwnershipEffectKind kind, uint32_t receiver_binding_id,
    uint32_t source_binding_id, SemanticContext *ctx);
bool
semantic_collection_record_call_effect_from(ASTNode *call, ASTNode *receiver,
    PgyCollectionOwnershipEffectKind kind, uint32_t source_syntax_id, SemanticContext *ctx);
ASTNode *
collection_direct_let_for_binding(ASTNode *body, uint32_t binding_syntax_id);
bool
collection_owned_string_inputs_empty(const IndexedStringResultInputs *inputs);
bool
collection_owned_string_call_fact_current(
    const ASTNode *call, SemanticContext *ctx, PublishedNode **row_out);
bool collection_owned_string_source_current(const ASTNode *expression,
    SemanticContext *ctx, const OwnedStringResultVisit *parent,
    IndexedStringResultInputs *inputs);
bool
collection_owned_string_user_call_candidate(
    const ASTNode *call, SemanticContext *ctx);
bool
collection_owned_string_receipt_shape_current(
    const ASTNode *decl, SemanticContext *ctx,
    const PublishedOwnedStringResult *receipt);
bool
collection_owned_string_result_closed_cycle(
    const ASTNode *decl, SemanticContext *ctx,
    const OwnedStringResultVisit *parent);
bool collection_owned_string_receipt_current(const ASTNode *decl, SemanticContext *ctx,
    const OwnedStringResultVisit *parent);
bool
collection_callable_type_returns_owned_string_at(const ASTNode *call,
    SemanticContext *ctx, uint32_t *producer_id_out, const OwnedStringResultVisit *parent);
void collection_owned_string_receipt_destroy(PublishedOwnedStringResult *receipt);
bool
collection_owned_string_callee_static_only(const ASTNode *call, SemanticContext *ctx);
bool
collection_owned_string_statement_retains(const ASTNode *node,
    uint32_t binding_id, SemanticContext *ctx, int depth);
bool
semantic_collection_owned_string_call_result(
    const ASTNode *expression,
    SemanticContext *ctx,
    uint32_t *producer_syntax_id_out);

#endif
