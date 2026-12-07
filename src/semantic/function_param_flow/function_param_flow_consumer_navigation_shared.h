/* Declarations shared by function_param_flow_consumer_navigation.c, function_param_flow_result_paths.c, function_param_flow_backing_effects.c. */

#ifndef PGY_FUNCTION_PARAM_FLOW_CONSUMER_NAVIGATION_SHARED_H
#define PGY_FUNCTION_PARAM_FLOW_CONSUMER_NAVIGATION_SHARED_H

#include "function_param_flow_summary_internal.h"
#include "../../parser/ast_analysis.h"
#include "function_param_publication_owner.h"
#include "function_param_publication_internal.h"
#include "function_param_flow_loan_order.h"
#include "../type_checker/type_checker_builtins_stdlib_collections_internal.h"
#include "../type_checker/type_checker_ownership_internal.h"
#include "../type_checker/type_checker_resolution_internal.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* Frame creation and fixed-point execution share the control-root owner. */

typedef struct FunctionParamNonlocalRead {
    ASTNode *routine;
    size_t ordinal;
    bool direct_only;
    bool saw_private_array_push;
    const struct FunctionParamNonlocalRead *previous;
} FunctionParamNonlocalRead;

bool function_param_flow_place_path_current(SemanticContext *ctx,
    ASTNode *routine, const ASTNode *place, uint32_t binding,
    FunctionParamFlowResultPath *path);
void function_param_flow_result_path_clear(FunctionParamFlowResultPath *path);
bool function_param_flow_result_path_valid(
    const FunctionParamFlowResultPath *path);
bool function_param_flow_result_path_equal(const FunctionParamFlowResultPath *left,
    const FunctionParamFlowResultPath *right);
bool result_path_contributes_whole_prefix(
    const FunctionParamFlowResultPath *path, size_t prefix_count);
bool result_path_add_below_prefix(FunctionParamFlowResultPath *result,
    const FunctionParamFlowResultPath *source, size_t prefix_count);
bool function_param_flow_result_path_join(FunctionParamFlowResultPath *into,
    const FunctionParamFlowResultPath *from);
bool backing_fact_value_has_origin(FunctionParamFlowSummaryStore *store,
    const FunctionParamFlowBackingFact *fact, const ASTNode *value, bool *has);
bool backing_value_result_path(FunctionParamFlowSummaryStore *store,
    ASTNode *decl, const FunctionParamFlowBackingFact *fact, const ASTNode *value,
    const ASTNode *seed, const FunctionParamFlowResultPath *seed_path,
    size_t depth, FunctionParamFlowResultPath *path);
bool function_param_flow_backing_binding_path_current(FunctionParamFlowSummaryStore *store,
    ASTNode *decl, FunctionParamFlowBackingFact *fact, uint32_t binding,
    const ASTNode *seed, const FunctionParamFlowResultPath *seed_path,
    FunctionParamFlowResultPath *path);
bool function_param_flow_index_claims_current(SemanticContext *ctx,
    const FunctionParamFlowProgramPointIndex *index);

#endif
