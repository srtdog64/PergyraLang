/* Declarations shared by collection_ownership_source_snapshot.c, collection_ownership_source_evaluation.c. */

#ifndef PGY_COLLECTION_OWNERSHIP_SOURCE_SNAPSHOT_SHARED_H
#define PGY_COLLECTION_OWNERSHIP_SOURCE_SNAPSHOT_SHARED_H

#include "collection_ownership_effect_snapshot_internal.h"
#include "../parser/ast_api.h"
#include <stdint.h>

bool collection_independent_role(const PgyCollectionEffectSnapshot *s,
    uint32_t caller, const ASTNode *parent, const ASTNode *value, size_t ordinal,
    ASTNodeType expected_parent, bool *matched);
bool collection_independent_return_current(const PgyCollectionEffectSnapshot *s,
    uint32_t caller_id, const ASTNode *statement, const ASTNode *value);
bool collection_source_place_binding(const ASTNode *place, uint32_t *binding);

#endif
