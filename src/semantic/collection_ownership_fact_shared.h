/* Declarations shared by collection_ownership_fact.c, collection_ownership_fact_admission.c. */

#ifndef PGY_COLLECTION_OWNERSHIP_FACT_SHARED_H
#define PGY_COLLECTION_OWNERSHIP_FACT_SHARED_H

#include "collection_ownership_fact_internal.h"
#include "indexed_string_borrow_owner.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "diag_codes.h"
#include "owned_string_transfer_owner.h"
#include "call_argument_move_order_owner.h"
#include "symbol_table.h"
#include "type_checker.h"
#include "type_checker/type_checker_internal.h"
#include "array_storage_deferred_preservation_owner.h"
#include "array_storage_defer_release_owner.h"
#include "array_storage_release_owner.h"
#include "array_storage_element_lifetime_owner.h"
#include "function_param_flow/function_param_publication_owner.h"
#include "../parser/ast_api.h"

bool
collection_array_string_type(const Type *type);
uint32_t
current_function_syntax_id(const SemanticContext *ctx);
const PgyCollectionOwnershipFact *
semantic_collection_ownership_fact_find(const SemanticContext *ctx,
                                        uint32_t function_syntax_id,
                                        uint32_t binding_syntax_id);
PgyCollectionOwnershipFact *
collection_ownership_fact_find_mutable(SemanticContext *ctx,
                                       uint32_t function_syntax_id,
                                       uint32_t binding_syntax_id);
uint32_t
receiver_binding_syntax_id(ASTNode *receiver, const Symbol *binding);
PgyCollectionOwnershipFact *
receiver_collection_fact(ASTNode *receiver, SemanticContext *ctx,
                         Symbol **binding_out);

#endif
