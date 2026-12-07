/*
 * Copyright (c) 2026 Pergyra Language Project
 * Result path of one backing origin inside a routine result, and the
 * algebra the frame producer and completed-frame projections share.
 */

#ifndef PERGYRA_SEMANTIC_FUNCTION_PARAM_FLOW_RESULT_PATH_H
#define PERGYRA_SEMANTIC_FUNCTION_PARAM_FLOW_RESULT_PATH_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define FUNCTION_PARAM_FLOW_RESULT_PATH_LIMIT 64u
#define FUNCTION_PARAM_FLOW_RESULT_BRANCH_LIMIT 16u

/* A current result projection known to contain one backing origin. `fields`
 * is the shared prefix. With no branches it denotes that whole prefix (an
 * empty present prefix is the whole result). With branches it denotes the
 * union of the immediate child subtrees named in `branch_fields`. Keeping
 * sibling children prevents an origin in fields A and C from tainting the
 * disjoint field B; exceeding the bounded branch set collapses conservatively
 * to the whole prefix. Field identities come from the typed nominal result
 * publication; spelling alone is never a path fact. */
typedef struct {
    uint32_t fields[FUNCTION_PARAM_FLOW_RESULT_PATH_LIMIT];
    size_t count;
    uint32_t branch_fields[FUNCTION_PARAM_FLOW_RESULT_BRANCH_LIMIT];
    size_t branch_count;
    bool present;
} FunctionParamFlowResultPath;

/* Result-path algebra shared by the frame producer and its completed-frame
 * projections. Join retains sibling subtrees below the common prefix;
 * select returns the projection relative to a selected member and reports
 * disjoint fields. */
void function_param_flow_result_path_clear(FunctionParamFlowResultPath *path);
bool function_param_flow_result_path_valid(
    const FunctionParamFlowResultPath *path);
bool function_param_flow_result_path_equal(const FunctionParamFlowResultPath *left,
    const FunctionParamFlowResultPath *right);
bool function_param_flow_result_path_join(FunctionParamFlowResultPath *into,
    const FunctionParamFlowResultPath *from);
bool function_param_flow_result_path_prepend(uint32_t field,
    const FunctionParamFlowResultPath *inside,
    FunctionParamFlowResultPath *result);
bool function_param_flow_result_path_select(
    const FunctionParamFlowResultPath *carrier,
    const FunctionParamFlowResultPath *selected,
    FunctionParamFlowResultPath *result, bool *carries);

#endif
