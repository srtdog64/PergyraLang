/* Declarations shared by collection_owned_element_requirement_owner.c, collection_owned_element_requirement_record.c, collection_owned_element_requirement_argument.c, collection_owned_element_requirement_finalize.c. */

#ifndef PGY_COLLECTION_OWNED_ELEMENT_REQUIREMENT_OWNER_SHARED_H
#define PGY_COLLECTION_OWNED_ELEMENT_REQUIREMENT_OWNER_SHARED_H

/* Exact owned String-element entry obligations for the native bootstrap.
 * Typed operations record seeds, forwarding edges and caller snapshots once.
 * Finalization after Pass 2 makes source order irrelevant without rescanning
 * callee bodies or turning unknown provenance into ownership permission. */
#include "array_storage_deferred_preservation_owner.h"
#include "array_storage_release_owner.h"
#include "array_storage_element_lifetime_owner.h"
#include "indexed_string_borrow_owner.h"
#include "collection_owned_element_requirement_owner.h"
#include "collection_owned_element_requirement_internal.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "collection_ownership_fact.h"
#include "collection_ownership_fact_internal.h"
#include "default_aggregate_move_rule.h"
#include "diag_codes.h"
#include "formal_string_store_landing_owner.h"
#include "function_param_flow/function_param_publication_owner.h"
#include "function_param_flow/function_param_publication_internal.h"
#include "function_param_flow/function_param_flow_loan_order.h"
#include "function_param_flow/function_param_flow_summary_internal.h"
#include "loan_copy_landing_owner.h"
#include "type_checker/type_checker_internal.h"
#include "type_checker/type_checker_resolution_metadata_internal.h"
#include "../parser/ast_api.h"

bool
collection_owned_requirement_failure(
    SemanticContext *ctx, ASTNode *site, const char *detail);
bool
collection_owned_is_string_array(const Type *type);
void *
collection_owned_requirement_rows_reserve(
    void *rows, size_t *capacity, size_t needed, size_t row_size);
bool
collection_owned_requirement_parameter_row(
    CollectionOwnedElementRequirementStore *store,
    uint32_t function_id, uint32_t parameter_id, size_t *row_out);
bool
collection_owned_requirement_bind_parameter_identity(
    CollectionOwnedElementRequirementStore *store, size_t row,
    ASTNode *function, FuncParam *parameter, size_t formal_ordinal);
FuncParam *
formal_for_binding(ASTNode *function, uint32_t binding_id, ParamMode mode);
bool
semantic_collection_owned_element_parameter_carrier_current(
    ASTNode *value, ASTNode *function_decl, SemanticContext *ctx,
    size_t *formal_index_out, ParamMode *formal_mode_out,
    bool *parameter_carrier_out);
FuncParam *
own_formal_for_binding(ASTNode *function, uint32_t binding_id);
void
semantic_collection_owned_element_requirements_destroy(
    CollectionOwnedElementRequirementStore *store);
bool
collection_owned_require_prior_member_reads(
    CollectionOwnedElementRequirementStore *store,
    uint32_t source_function_id, uint32_t source_formal_id,
    const ASTNode *member_source, uint32_t member_source_id,
    uint32_t root_binding_id, uint32_t leaf_field_id,
    uint64_t source_birth_serial, const uint32_t *field_ids,
    size_t field_count);
bool
semantic_collection_owned_parameter_releases_storage(
    SemanticContext *ctx, ASTNode *function_decl, size_t formal_index);
bool
collection_owned_inout_element_premise_current(
    SemanticContext *ctx, const OwnedElementActualSnapshot *actual);

#endif
