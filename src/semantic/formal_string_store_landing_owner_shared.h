/* Declarations shared by formal_string_store_landing_owner.c, formal_string_store_landing_candidates.c, formal_string_store_landing_selection.c, formal_string_store_landing_finalize.c, formal_string_store_landing_select_owned.c. */

#ifndef PGY_FORMAL_STRING_STORE_LANDING_OWNER_SHARED_H
#define PGY_FORMAL_STRING_STORE_LANDING_OWNER_SHARED_H

/* A formal's String stored into an `inout` output lands as an owned copy. */
#include "formal_string_store_landing_owner.h"
#include "diag_codes.h"
#include "type_checker/type_checker_internal.h"
#include "type_checker/type_checker_resolution_metadata_internal.h"
#include "type_checker/type_checker_call_constructor_internal.h"
#include "function_param_flow/function_param_publication_owner.h"
#include "function_param_flow/function_param_publication_internal.h"
#include "function_param_flow/function_param_flow_summary_internal.h"
#include "collection_owned_element_requirement_owner.h"
#include "collection_ownership_fact.h"
#include "array_storage_deferred_preservation_owner.h"
#include "array_storage_element_lifetime_owner.h"
#include "indexed_string_borrow_owner.h"
#include "indexed_string_definition_recipe.h"
#include "loan_copy_landing_owner.h"
#include "../common/string_compat.h"
#include "../parser/ast_api.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef enum {
    OWNED_STRING_ARRAY_PUSH_CANDIDATE_RETURNED_ARRAY = 0,
    OWNED_STRING_ARRAY_PUSH_CANDIDATE_MEMBER_VALUE_COPY
} OwnedStringArrayPushCandidateKind;

struct OwnedStringArrayPushCandidate {
    OwnedStringArrayPushCandidateKind kind;
    const ASTNode *call;
    uint32_t call_id;
    const ASTNode *routine;
    uint32_t routine_id;
    const ASTNode *receiver;
    uint32_t receiver_id;
    uint32_t receiver_binding_id;
    const ASTNode *initializer;
    uint32_t initializer_id;
    bool blocked_by_uncopyable_aggregate_reuse;
};

FuncParam *store_landing_root_formal(const ASTNode *node, SemanticContext *ctx);
bool store_landing_value_landable(const ASTNode *value, SemanticContext *ctx);
uint32_t store_landing_value_formal_id(const ASTNode *value,
    SemanticContext *ctx);
bool store_landing_value_exact_local_string_path(
    const ASTNode *value, SemanticContext *ctx);
const Type *store_landing_receiver_element(const ASTNode *receiver, SemanticContext *ctx);
bool store_landing_planned(const ASTNode *call, const SemanticContext *ctx);
bool store_landing_planned_kind(const ASTNode *call,
    const SemanticContext *ctx, PgyStringStoreLandingKind kind);
bool store_landing_selected_kind(const SemanticContext *ctx,
    const ASTNode *call, PgyStringStoreLandingKind kind);
PgyStringStoreLandingKind
store_landing_kind_for_call(const ASTNode *call, SemanticContext *ctx);
const ASTNode *
store_landing_unassigned_definition_birth(SemanticContext *ctx,
    const ASTNode *value);
bool
store_landing_definition_birth_independent(SemanticContext *ctx,
    const ASTNode *value);
bool semantic_formal_string_store_landing_value_copy(const ASTNode *call,
    SemanticContext *ctx);
bool store_landing_record_for_routine_kind(SemanticContext *ctx,
    const ASTNode *node, const ASTNode *routine, uint32_t formal_id,
    PgyStringStoreLandingKind kind);
bool store_landing_record_for_routine(SemanticContext *ctx,
    const ASTNode *node, const ASTNode *routine, uint32_t formal_id);
bool semantic_formal_string_store_landing_member_value_copy_selected(
    const ASTNode *call, SemanticContext *ctx);
bool store_landing_owned_array_initializer_current(
    SemanticContext *ctx, const ASTNode *initializer);
bool store_landing_owned_array_literal_normalization_select(
    SemanticContext *ctx, const ASTNode *initializer);
bool store_landing_owned_array_plan_current(
    SemanticContext *ctx, const ASTNode *call);
bool store_landing_owned_array_candidate_current(
    SemanticContext *ctx, const OwnedStringArrayPushCandidate *candidate,
    const ASTNode **routine_out, bool *normalizing_out);
bool store_landing_member_value_copy_candidate_current(
    SemanticContext *ctx, const OwnedStringArrayPushCandidate *candidate,
    const ASTNode **routine_out);
bool store_landing_owned_array_candidate_recorded(
    const SemanticContext *ctx, const ASTNode *call);
bool semantic_formal_store_landing_select_held(SemanticContext *ctx,
    const ASTNode *call, size_t value_ordinal);
const FunctionParamFlowIndexClaim *store_landing_claim(
    const FunctionParamFlowIndexClaims *claims, const ASTNode *node);
bool store_landing_batch_candidate(SemanticContext *ctx,
    const FunctionParamFlowIndexClaims *claims, ASTNode *routine,
    ASTNode *candidate, uint32_t *formal_id_out);
bool store_landing_scalar_store_transparent(SemanticContext *ctx,
    const FunctionParamFlowIndexClaims *claims, ASTNode *candidate);
bool store_landing_pure_replay_expression(const ASTNode *node,
    size_t depth);
const ASTNode *store_landing_compiler_clone_input(
    const ASTNode *value);
bool semantic_formal_string_store_landing_select_owned(SemanticContext *ctx, const ASTNode *call);
bool semantic_formal_string_store_landing_select_value_copy(
    SemanticContext *ctx, const ASTNode *call);

#endif
