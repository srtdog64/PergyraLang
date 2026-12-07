/*
 * Copyright (c) 2026 Pergyra Language Project
 * Closure-entry worklist of the function parameter flow summaries: which
 * entries a routine read, which changed, what a reader sees of an entry,
 * and the evaluation and publication demand that drive it.
 */

#ifndef PERGYRA_SEMANTIC_FUNCTION_PARAM_FLOW_CLOSURE_WORKLIST_H
#define PERGYRA_SEMANTIC_FUNCTION_PARAM_FLOW_CLOSURE_WORKLIST_H

#include "function_param_flow_summary_internal.h"

/* The routine being evaluated read closure entry `read`; false when the read
 * list cannot grow, after the store failed closed. */
bool function_param_flow_closure_read(FunctionParamFlowSummaryStore *store, size_t read);
/* Closure entry `changed` changed: every evaluated entry of a routine that read
 * it is evaluated again in the next pass. */
void function_param_flow_closure_changed(FunctionParamFlowSummaryStore *store, size_t changed);
/* What a reader of an entry can see. Outputs only grow, so their count
 * stands for the set. */
typedef struct {
    unsigned mask;
    bool storage, elements, buffer, unproved, pending, unsupported, ready, outputs_present;
    bool result_path_ready;
    FunctionParamFlowOutputProducer producer;
    size_t outputs;
    FunctionParamFlowResultPath result_path;
} FunctionParamFlowEntryFacts;
FunctionParamFlowEntryFacts function_param_flow_entry_facts(const FunctionParamFlowSummaryEntry *entry);
bool function_param_flow_entry_facts_equal(FunctionParamFlowEntryFacts a, FunctionParamFlowEntryFacts b);
/* One entry's summary from its body; `function_param_flow_evaluate` runs it as
 * the reader of what it demands. */
unsigned function_param_flow_evaluate_body(FunctionParamFlowSummaryStore *store, size_t index);
unsigned function_param_flow_evaluate(FunctionParamFlowSummaryStore *store, size_t index);
bool function_param_flow_worklist_verified(FunctionParamFlowSummaryStore *store, ASTNode *site);
bool function_param_flow_publication_demand_begin(SemanticContext *ctx, ASTNode *site);
bool function_param_flow_publication_demand_end(SemanticContext *ctx);

#endif
