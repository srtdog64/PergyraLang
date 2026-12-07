/* Declarations shared by collection_owned_element_member_requirement_owner.c, collection_owned_element_aggregate_proof.c, collection_owned_element_member_validation.c. */

#ifndef PGY_COLLECTION_OWNED_ELEMENT_MEMBER_REQUIREMENT_OWNER_SHARED_H
#define PGY_COLLECTION_OWNED_ELEMENT_MEMBER_REQUIREMENT_OWNER_SHARED_H

/* Captures and validates the String-element requirement induced when an
 * Array field moved out of a default aggregate is deep-mutated. */
#include "collection_owned_element_requirement_internal.h"

#include "array_storage_release_owner.h"
#include "builtin_kind.h"
#include "call_handoff_rule.h"
#include "collection_ownership_fact_internal.h"
#include "default_aggregate_move_rule.h"
#include "diag_codes.h"
#include "function_param_flow/function_param_publication_internal.h"
#include "loan_copy_landing_owner.h"
#include "type_checker/type_checker_internal.h"
#include "../parser/ast_api.h"

#include <string.h>

typedef struct OwnedElementAggregateRequirementVisit {
    uint32_t function_id;
    uint32_t formal_id;
    const uint32_t *field_ids;
    size_t field_count;
    bool *cycle_seen;
    const struct OwnedElementAggregateRequirementVisit *parent;
} OwnedElementAggregateRequirementVisit;

typedef struct OwnedElementAggregateValueVisit {
    uint32_t function_id;
    uint32_t value_id;
    bool local_binding;
    const uint32_t *field_ids;
    size_t field_count;
    bool *cycle_seen;
    size_t memo_index;
    const struct OwnedElementAggregateValueVisit *parent;
} OwnedElementAggregateValueVisit;

typedef struct OwnedElementAggregateCallFrame {
    ASTNode *call;
    ASTNode *callee;
    ASTNode *caller;
} OwnedElementAggregateCallFrame;

bool
aggregate_actual_current(SemanticContext *ctx,
                         const OwnedElementAggregateActual *actual);
bool
aggregate_requirement_same(
    const OwnedElementAggregateRequirementVisit *visit,
    uint32_t function_id, uint32_t formal_id,
    const uint32_t *field_ids, size_t field_count);
bool
aggregate_requirement_memo_same(
    const OwnedElementAggregateRequirementMemo *memo,
    uint32_t function_id, uint32_t formal_id,
    const uint32_t *field_ids, size_t field_count);
bool
aggregate_value_visit_same(const OwnedElementAggregateValueVisit *visit,
                           uint32_t function_id, uint32_t value_id,
                           bool local_binding,
                           const uint32_t *field_ids, size_t field_count);
void
aggregate_value_cycle_mark(
    CollectionOwnedElementRequirementStore *store,
    const OwnedElementAggregateValueVisit *parent,
    const OwnedElementAggregateValueVisit *matched);
bool
aggregate_value_proves(
    SemanticContext *ctx, CollectionOwnedElementRequirementStore *store,
    ASTNode *function, ASTNode *value, uint32_t value_binding_id,
    const uint32_t *field_ids, size_t field_count,
    const OwnedElementAggregateCallFrame *frame,
    const OwnedElementAggregateRequirementVisit *requirements,
    const OwnedElementAggregateValueVisit *parent);
bool
aggregate_requirement_validate(
    SemanticContext *ctx, CollectionOwnedElementRequirementStore *store,
    uint32_t function_id, uint32_t formal_id,
    const uint32_t *field_ids, size_t field_count,
    const OwnedElementAggregateRequirementVisit *parent,
    ASTNode *site, bool *proof_cycle_seen);

#endif
