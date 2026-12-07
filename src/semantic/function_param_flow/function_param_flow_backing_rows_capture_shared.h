/* Declarations shared by function_param_flow_backing_rows_capture.c, function_param_flow_backing_rows_capture_target.c, function_param_flow_backing_rows_capture_entry.c. */

#ifndef PGY_FUNCTION_PARAM_FLOW_BACKING_ROWS_CAPTURE_SHARED_H
#define PGY_FUNCTION_PARAM_FLOW_BACKING_ROWS_CAPTURE_SHARED_H

/* Currency of a routine's backing rows: the routines its frames read and
 * the facts each row was built from, walked once per demand. */
#include "function_param_flow_summary_internal.h"

#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "function_param_publication_owner.h"
#include "../../parser/ast_analysis.h"
#include "../../common/string_compat.h"
#include "../typed_map_query_fact_owner.h"
#include "../../common/match_variant_policy.h"
#include "../indexed_string_borrow_owner.h"

/* Indexes one rows capture already found current. Positions survive index
 * growth; each index's typed claims own its checked-call projection. `slots`
 * finds a declaration's entry (entry + 1, 0 empty) so that a capture over a
 * large callee closure does not scan every entry for each lookup. */
typedef struct {
    ASTNode **decls;
    size_t *positions;
    size_t count, capacity;
    size_t *slots;
    size_t slot_capacity;
    bool verify;
} RowsCaptureIndexes;

/* One rows-capture target reads the routine's formal identities and modes
 * once.  Facts still prove that every formal has exactly one binding; this
 * projection only replaces the former parameter-by-binding nested scans. */
typedef struct {
    uint32_t *ids;
    ParamMode *modes;
    size_t *slots;
    unsigned char *seen;
    size_t count, capacity;
    bool prepared;
} RowsCaptureFormals;

typedef enum {
    ROWS_CAPTURE_ALL,
    ROWS_CAPTURE_FORMAL,
    ROWS_CAPTURE_DECLARED_RESULT
} RowsCaptureTargetKind;

/* A currency edge names the exact backing fact it consumed.  Keeping this
 * identity in the work queue prevents one formal's replay from requiring
 * unrelated formals (or an unrelated declared result) of every reached
 * routine.  ROWS_CAPTURE_ALL preserves the existing routine-wide audit. */
typedef struct {
    ASTNode *decl;
    RowsCaptureTargetKind kind;
    size_t formal;
} RowsCaptureTarget;

/* The (node, id) pairs of one backing frame's node rows. Each slot holds a
 * row ordinal + 1, so a probe compares against the rows themselves. */
typedef struct {
    size_t *slots;
    size_t mask;
} RowsCaptureNodeRows;

/* The validation work queue, in first-reached order, with a set of the
 * targets already in it (`slots`: position + 1, 0 empty, at most half full)
 * so that reaching a target again costs one lookup, not a queue scan. */
typedef struct {
    RowsCaptureTarget *items;
    size_t count, capacity;
    size_t *slots;
    size_t slot_capacity;
} RowsCaptureQueue;

bool rows_capture_call_argument_claim(
    FunctionParamFlowSummaryStore *store,
    const FunctionParamFlowProgramPointIndex *index,
    size_t claim_ordinal, ASTNode *call, size_t argument_ordinal,
    ASTNode **callee, size_t *formal, bool *physical, bool verify);
bool rows_capture_relation_header_ready(FunctionParamFlowSummaryStore *store,
    FunctionParamFlowProgramPointIndex *index, ASTNode *decl, bool verify);
bool rows_capture_node_rows_build(RowsCaptureNodeRows *rows,
    const FunctionParamFlowBackingFact *fact);
bool rows_capture_node_rows_has(const RowsCaptureNodeRows *rows,
    const FunctionParamFlowBackingFact *fact, const ASTNode *node, uint32_t id);
bool rows_capture_index(FunctionParamFlowSummaryStore *store, RowsCaptureIndexes *seen,
    ASTNode *decl, FunctionParamFlowProgramPointIndex **index);
bool rows_capture_enqueue(FunctionParamFlowSummaryStore *store,
    ASTNode *current, RowsCaptureQueue *queue, RowsCaptureTarget target);
bool rows_capture_declarations_build(
    FunctionParamFlowSummaryStore *store, ASTNode *current,
    FunctionParamFlowIndexClaims *claims);
bool rows_capture_declaration_current(
    FunctionParamFlowSummaryStore *store, ASTNode *current,
    const FunctionParamFlowIndexClaims *claims,
    uint32_t binding, bool verify);
void rows_capture_formals_destroy(RowsCaptureFormals *formals);
bool rows_capture_formals_build(FunctionParamFlowSummaryStore *store,
    ASTNode *current, size_t parameter_count, RowsCaptureFormals *formals);
size_t rows_capture_formal_find(const RowsCaptureFormals *formals,
    uint32_t binding);
bool rows_capture_closed_receiver_summary_ready(
    FunctionParamFlowSummaryStore *store, ASTNode *callee);
bool function_param_flow_backing_rows_capture_target(
    FunctionParamFlowSummaryStore *store, ASTNode *decl,
    RowsCaptureTargetKind root_kind, size_t root_formal,
    FunctionParamFlowInputCapture capture, void *user);

#endif
