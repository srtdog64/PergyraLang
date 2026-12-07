/* Declarations shared by function_param_flow_program_point_index_owner.c, function_param_flow_program_point_build.c, function_param_flow_no_store_graph.c. */

#ifndef PGY_FUNCTION_PARAM_FLOW_PROGRAM_POINT_INDEX_OWNER_SHARED_H
#define PGY_FUNCTION_PARAM_FLOW_PROGRAM_POINT_INDEX_OWNER_SHARED_H

#include "function_param_flow_summary_internal.h"
#include "../../parser/ast_analysis.h"
#include "function_param_publication_owner.h"
#include "../indexed_string_borrow_owner.h"
#include "../typed_map_query_fact_owner.h"
#include "../type_checker/type_checker_resolution_internal.h"
#include "../type_checker/type_checker_internal.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>


typedef struct {
    ASTNode *decl;
    /* This routine is reached only through a call whose every inout actual is
     * an independent local Array literal in its caller.  The permission is an
     * edge fact: it never makes the callee globally no-output. */
    bool private_outputs;
} FunctionParamFlowNoStoreWork;

bool function_param_flow_private_output_call(
    SemanticContext *ctx, const FunctionParamFlowProgramPointIndex *index,
    ASTNode *call, bool require_current, bool allow_forwarded,
    bool *uses_local, bool *uses_forwarded);
bool function_param_flow_contextual_array_output_current(
    SemanticContext *ctx, const FunctionParamFlowProgramPointIndex *index,
    ASTNode *call);
bool function_param_flow_index_roots_current(const FunctionParamFlowProgramPointIndex *index);
bool function_param_flow_program_point_index_read_sealed(
    FunctionParamFlowSummaryStore *store, ASTNode *function_decl,
    FunctionParamFlowProgramPointIndex **index_out);
bool
function_param_flow_has_identifier_ref(const ASTNode *node, const char *name);
void function_param_flow_program_point_hash_disable(
    FunctionParamFlowSummaryStore *store);
void function_param_flow_program_point_hash_append(
    FunctionParamFlowSummaryStore *store, size_t ordinal);
size_t
function_param_flow_program_point_index_find(
    const FunctionParamFlowSummaryStore *store,
    uint32_t function_id);
bool
function_param_flow_program_point_index_build(
    FunctionParamFlowSummaryStore *store,
    ASTNode *function_decl,
    FunctionParamFlowProgramPointIndex **index_out);
bool function_param_flow_no_store_call_append(SemanticContext *ctx,
    FunctionParamFlowProgramPointIndex *index, ASTNode *call);
bool function_param_flow_no_store_graph_replay(FunctionParamFlowSummaryStore *store,
    ASTNode *decl,
    FunctionParamFlowInputCapture capture, void *user);
bool function_param_flow_locals_record(FunctionParamFlowProgramPointIndex *index, ASTNode *node);
bool function_param_flow_mutable_output_required(SemanticContext *ctx, ASTNode *decl, FunctionParamFlowProgramPointIndex *index, ASTNode *node);

#endif
