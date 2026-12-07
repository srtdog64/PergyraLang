/* Declarations shared by indexed_string_nonowner_risk.c, indexed_string_nonowner_checks.c, indexed_string_nonowner_receipts.c. */

#ifndef PGY_INDEXED_STRING_NONOWNER_RISK_SHARED_H
#define PGY_INDEXED_STRING_NONOWNER_RISK_SHARED_H

#include "indexed_string_nonowner_risk_internal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "array_storage_element_lifetime_owner.h"
#include "array_storage_release_owner.h"
#include "default_aggregate_move_rule.h"
#include "diag_codes.h"
#include "formal_string_store_landing_owner.h"
#include "function_param_flow/function_param_publication_internal.h"
#include "indexed_string_borrow_owner.h"
#include "loan_copy_landing_owner.h"
#include "type_checker/type_checker_builtins_stdlib_collections_internal.h"
#include "type_checker/type_checker_internal.h"
#include "../common/string_compat.h"

bool nonowner_id(const ASTNode *node, uint32_t id);
bool nonowner_array_type(const Type *type);
bool nonowner_birth_syntax(const IndexedStringNonownerRisk *risk);
bool nonowner_birth_current(SemanticContext *ctx,
    const IndexedStringNonownerRisk *risk);
bool nonowner_raw_use_current(SemanticContext *ctx,
    const IndexedStringNonownerUse *use);
bool nonowner_read_append(IndexedStringNonownerRisk *risk,
    const FunctionParamFlowIndexClaims *claims,
    const FunctionParamFlowIndexClaim *row, size_t actual);
bool nonowner_read_matches(const IndexedStringNonownerRisk *risk,
    const ASTNode *call, size_t actual, size_t at);
bool nonowner_read_current(const IndexedStringNonownerRisk *risk,
    const FunctionParamFlowIndexClaims *claims,
    const FunctionParamFlowIndexClaim *row, size_t actual, size_t *at);
bool nonowner_owned_constructor_transfer_current(SemanticContext *ctx,
    const FunctionParamFlowIndexClaim *call_row, size_t actual);
bool nonowner_terminal_nominal_transfer_candidate_current(
    SemanticContext *ctx, const IndexedStringNonownerRisk *risk,
    const FunctionParamFlowIndexClaims *claims,
    const FunctionParamFlowIndexClaim *call_row, size_t actual);
bool nonowner_nominal_local_carrier_current(
    SemanticContext *ctx, const IndexedStringNonownerRisk *risk,
    const FunctionParamFlowIndexClaim *call_row, size_t actual);
bool nonowner_returned_nominal_transfer_candidate_current(
    SemanticContext *ctx, const IndexedStringNonownerRisk *risk,
    const FunctionParamFlowIndexClaim *call_row, size_t actual);
bool nonowner_declared_result_transfer_current(
    SemanticContext *ctx, const IndexedStringNonownerRisk *risk,
    const FunctionParamFlowIndexClaim *call_row, size_t actual);
bool nonowner_terminal_current(SemanticContext *ctx,
    IndexedStringNonownerRisk *risk, const FunctionParamFlowIndexClaims *claims,
    const FunctionParamFlowIndexClaim *call_row, size_t actual, bool seal,
    size_t *terminal_at);
bool nonowner_checked_array_read(SemanticContext *ctx,
    const FunctionParamFlowIndexClaim *row);
bool nonowner_checked_call(SemanticContext *ctx,
    IndexedStringNonownerRisk *risk, const FunctionParamFlowIndexClaims *claims,
    const FunctionParamFlowIndexClaim *row, size_t child, bool seal,
    size_t *terminal_at, size_t *read_at);
bool nonowner_uses_current(SemanticContext *ctx,
    const IndexedStringNonownerRisk *risk,
    const FunctionParamFlowIndexClaims *claims);
bool nonowner_promoted_use_current(SemanticContext *ctx,
    const IndexedStringNonownerRisk *risk,
    const FunctionParamFlowIndexClaims *claims,
    const IndexedStringNonownerUse *use);
bool nonowner_resolved_by_transfer_or_owned_after_selected_edges(
    SemanticContext *ctx,
    const IndexedStringNonownerRisk *risk, bool *uncovered);
void semantic_indexed_string_nonowner_destroy(IndexedStringNonownerRisk *risk);

#endif
