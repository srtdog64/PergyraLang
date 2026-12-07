/* Declarations shared by function_param_flow_summary.c, function_param_flow_evaluate_body.c, function_param_flow_summary_demand.c. */

#ifndef PGY_FUNCTION_PARAM_FLOW_SUMMARY_SHARED_H
#define PGY_FUNCTION_PARAM_FLOW_SUMMARY_SHARED_H

/*
 * Copyright (c) 2025 Pergyra Language Project
 * All rights reserved.
 *
 * Demanded function-parameter resource/escape summary owner.
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "../../parser/ast_analysis.h"
#include "../slot_analyzer_internal.h"
#include "function_param_flow_summary_internal.h"
#include "../type_checker/type_checker_internal.h"
#include "function_param_publication_owner.h"
#include "../typed_map_query_fact_owner.h"
#include "function_param_flow_closure_worklist.h"

void
function_param_flow_fail(FunctionParamFlowSummaryStore *store,
                         ASTNode *site,
                         const char *reason);
bool
function_param_flow_advance_demand_epoch(FunctionParamFlowSummaryStore *store,
                                         ASTNode *site);
bool function_param_flow_output_current(FunctionParamFlowSummaryStore *store, size_t entry_index, bool pending_proof);
unsigned
function_param_flow_demand_index(FunctionParamFlowSummaryStore *store,
                                 ASTNode *function_decl,
                                 size_t param_index);

#endif
