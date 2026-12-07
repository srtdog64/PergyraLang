/* Declarations shared by collection_ownership_fact_member_transfer.c, collection_ownership_fact_private_push_current.c. */

#ifndef PGY_COLLECTION_OWNERSHIP_FACT_MEMBER_TRANSFER_SHARED_H
#define PGY_COLLECTION_OWNERSHIP_FACT_MEMBER_TRANSFER_SHARED_H

#include "collection_ownership_fact_internal.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "diag_codes.h"
#include "array_storage_deferred_preservation_owner.h"
#include "array_storage_release_owner.h"
#include "symbol_table.h"
#include "type_checker.h"
#include "type_checker/type_checker_internal.h"
#include "builtin_kind.h"
#include "function_param_flow/function_param_publication_internal.h"
#include "function_param_flow/function_param_flow_summary_internal.h"
#include "formal_string_store_landing_owner.h"
#include "indexed_string_borrow_owner.h"
#include "../parser/ast_api.h"

/* Identity of one old-risk owner and one private ArrayPush; neither grants
 * String independence, element ownership, nor deep cleanup authority. */
struct PendingPrivateStringPush {
    const ASTNode *call, *source, *receiver, *caller, *receiver_let, *receiver_init;
    const ASTNode *dependency, *actual, *formal_root;
    uint32_t call_id, source_id, receiver_id, caller_id, receiver_let_id;
    uint32_t receiver_init_id, risk_binding_id, receiver_binding_id;
    uint32_t dependency_id, callee_id, actual_id, formal_root_id, formal_binding_id;
    uint32_t projected_receiver_id, projected_index_id, projected_field_id, projected_decl_id;
    uint32_t risk_origin_id, risk_source_binding_id;
    uint32_t receiver_origin_id, receiver_source_binding_id;
    uint32_t effect_kind, effect_receiver_id, effect_source_id;
    PgyCollectionOrigin risk_origin;
    PgyCollectionOrigin receiver_origin;
    PgyStringArrayOwnership receiver_elements;
    PgyCollectionDisposition receiver_disposition;
    uint32_t caller_formal_id, dependency_formal_id;
    size_t caller_formal, dependency_actual, dependency_formal;
    size_t receiver_mutation_sequence;
    ASTNodeType source_shape;
    bool named, independent_candidate, landed_value_copy, receiver_pending;
    bool prepared, independent;
};

bool
private_push_landed_value_copy(SemanticContext *ctx,
    const ASTNode *call, const ASTNode *source,
    const ASTNode **dependency_out);
const ASTNode *
private_push_independent_dependency(SemanticContext *ctx,
    const ASTNode *call, const ASTNode *source);
bool
private_push_receiver_literal_anchor(
    SemanticContext *ctx, uint32_t caller_id, uint32_t receiver_binding_id,
    const PgyCollectionOwnershipFact *receiver_fact,
    const ASTNode **declaration_out, const ASTNode **literal_out);

#endif
