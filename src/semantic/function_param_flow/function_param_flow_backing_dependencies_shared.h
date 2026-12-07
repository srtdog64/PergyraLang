/* Declarations shared by function_param_flow_backing_dependencies.c, function_param_flow_backing_origin.c, function_param_flow_backing_consumers.c. */

#ifndef PGY_FUNCTION_PARAM_FLOW_BACKING_DEPENDENCIES_SHARED_H
#define PGY_FUNCTION_PARAM_FLOW_BACKING_DEPENDENCIES_SHARED_H

#include "function_param_flow_summary_internal.h"
#include "../../parser/ast_analysis.h"
#include "function_param_publication_owner.h"
#include "function_param_publication_internal.h"
#include "../typed_map_query_fact_owner.h"
#include "../type_checker/type_checker_internal.h"
#include "../type_checker/type_checker_ownership_internal.h"
#include "../array_storage_release_owner.h"
#include "../collection_ownership_fact.h"
#include "../formal_string_store_landing_owner.h"
#include "../loan_copy_landing_owner.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

bool function_param_flow_receiver_independent(ReturnedBacking *state, ASTNode *call);
size_t backing_receiver_summary(ReturnedBacking *state, ASTNode *call, ASTNode *receiver);
FunctionParamFlowBackingBinding *backing_identifier_row(ReturnedBacking *state, ASTNode *value);
bool backing_storage_free_enum(ReturnedBacking *state, SemanticPublishedValue value);
bool backing_unit_variant(ReturnedBacking *state, SemanticPublishedValue value, uint32_t binding);
bool backing_path_merge(ReturnedBacking *state,
    FunctionParamFlowBackingBinding *binding,
    const FunctionParamFlowResultPath *path);
FunctionParamFlowBackingBinding *backing_iteration_binding_row(
    ReturnedBacking *state, uint32_t binding);
bool backing_member_origin_path(ReturnedBacking *state, ASTNode *member,
    FunctionParamFlowResultPath *path, bool *current, bool *carries);
bool backing_value_origin_path(ReturnedBacking *state, ASTNode *value,
    FunctionParamFlowResultPath *path);
bool backing_node_origin_path_publish(ReturnedBacking *state, size_t at,
    const FunctionParamFlowResultPath *path);
void backing_store(ReturnedBacking *state, ASTNode *target, const uint64_t *origins, bool replacement,
    ASTNode *carrier);
const uint64_t *backing_origin(ReturnedBacking *state, ASTNode *node);
bool backing_value_contains_dependent_clone(ReturnedBacking *state,
    ASTNode *value, size_t depth);
void backing_match_bindings(ReturnedBacking *state, ASTNode *pattern, ASTNode *subject, const uint64_t *bits);

#endif
