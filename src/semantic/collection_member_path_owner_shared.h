/* Declarations shared by collection_member_path_owner.c, collection_member_move_path_owner.c. */

#ifndef PGY_COLLECTION_MEMBER_PATH_OWNER_SHARED_H
#define PGY_COLLECTION_MEMBER_PATH_OWNER_SHARED_H

/* Stable root-to-leaf identities for collection fields moved out of nominal
 * values. This owner is shared by semantic transfer checks and MIR carriage;
 * it never grants ownership from a matching field name alone. */
#include "collection_ownership_fact_internal.h"

#include <string.h>
#include "array_storage_deferred_preservation_owner.h"
#include "array_storage_release_owner.h"
#include "default_aggregate_move_rule.h"
#include "function_param_flow/function_param_publication_internal.h"
#include "symbol_table.h"
#include "type_checker/type_checker_internal.h"
#include "../parser/ast_api.h"

bool
collection_member_move_path_identity(const ASTNode *member_access,
                                     SemanticContext *ctx,
                                     PgyCollectionMemberPath *out);
Symbol *
collection_member_binding_by_id(SemanticContext *ctx, uint32_t binding_id);
bool
collection_pending_value_current(SemanticContext *ctx, ASTNode *function,
                                 const ASTNode *value,
                                 PublishedNode **row_out);
bool
collection_pending_member_path_current(SemanticContext *ctx,
                                       ASTNode *function,
                                       const ASTNode *value,
                                       PgyCollectionMemberPath *out);

#endif
