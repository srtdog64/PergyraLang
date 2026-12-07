/* Declarations shared by hir_collection_owned_local_transition_adapter.c, hir_collection_source_execution.c. */

#ifndef PGY_HIR_COLLECTION_OWNED_LOCAL_TRANSITION_ADAPTER_SHARED_H
#define PGY_HIR_COLLECTION_OWNED_LOCAL_TRANSITION_ADAPTER_SHARED_H

#include "hir_collection_owned_local_transition_adapter.h"
#include "hir_cfg.h"
#include "hir_lower_cfg.h"
#include "../collection_owned_local_transition_owner.h"
#include "../../common/string_compat.h"
#include "../../semantic/builtin_kind.h"
#include "../../semantic/semantic.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct HIRSourceExpressionVisit {
    const ASTNode *node;
    const struct HIRSourceExpressionVisit *previous;
} HIRSourceExpressionVisit;
typedef struct {
    const HIRRoutine *routine;
    PgyCollectionTransitionOperation *rows;
    size_t count, capacity;
    const PgyCollectionEffectSnapshot *snapshot;
    bool *effect_seen;
    size_t caller, effect_count;
    bool source_only;
    const HIRSourceExpressionVisit *source_active;
    bool track_execution;
    bool *source_occurrences;
    size_t source_occurrence_count;
    const ASTNode *execution_root;
    bool *write_seen;
    size_t write_count;
    const ASTNode *failure_node;
    const char *failure_reason;
    uint32_t failure_binding;
    uint32_t failure_receipt_binding;
    uint32_t failure_receipt_source;
    uint32_t failure_receipt_kind;
    uint32_t *pending_retirements;
    size_t pending_retirement_count, pending_retirement_capacity;
} HIRCollectionOperations;

bool
hir_pending_retirement_append(HIRCollectionOperations *operations,
                              uint32_t binding, bool allow_existing);
bool
hir_source_failure(HIRCollectionOperations *operations,
                   const ASTNode *node,
                   const char *reason);
bool
hir_owned_expression_body(HIRCollectionOperations *operations, ASTNode *node);
bool hir_owned_expression(HIRCollectionOperations *operations, ASTNode *node);

#endif
