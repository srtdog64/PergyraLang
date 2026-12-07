/*
 * Copyright (c) 2026 Pergyra Language Project
 * Memo of each routine's last passed rows check
 * (function_param_flow_rows_check_memo.c) and its verify-mode comparison.
 */

#ifndef PERGYRA_SEMANTIC_FUNCTION_PARAM_FLOW_ROWS_CHECK_MEMO_H
#define PERGYRA_SEMANTIC_FUNCTION_PARAM_FLOW_ROWS_CHECK_MEMO_H

#include "function_param_flow_summary_internal.h"

/* Rows check memo (function_param_flow_rows_check_memo.c). `current`: the
 * last passed check of index `ordinal` still holds, its shape unchanged and
 * its repeated checks passing. `record` keeps a check in place of the last
 * one, when it passed on a settled shape, and in a solve only without
 * pending relations; it takes the lists of `reached` either way. `note` adds a node to a list once. */
bool function_param_flow_rows_memo_current(FunctionParamFlowSummaryStore *store, size_t ordinal);
void function_param_flow_rows_memo_record(FunctionParamFlowSummaryStore *store, size_t ordinal,
    FunctionParamFlowRowsMemo *reached, bool passed);
bool function_param_flow_rows_memo_note(ASTNode ***list, size_t *count, ASTNode *node);
/* The verify mode's comparison: a full check reached what the memo holds. */
bool function_param_flow_rows_memo_matches(const FunctionParamFlowSummaryStore *store, size_t ordinal,
    const FunctionParamFlowRowsMemo *reached);
void function_param_flow_rows_memo_destroy(FunctionParamFlowProgramPointIndex *index);

#endif
