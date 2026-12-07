/* Declarations shared by type_checker_ownership_param_summary.c, type_checker_ownership_param_escapes.c, type_checker_ownership_loan_admission.c. */

#ifndef PGY_TYPE_CHECKER_OWNERSHIP_PARAM_SUMMARY_SHARED_H
#define PGY_TYPE_CHECKER_OWNERSHIP_PARAM_SUMMARY_SHARED_H

/*
 * Copyright (c) 2025 Pergyra Language Project
 * All rights reserved.
 *
 * Function parameter ownership escape summary checks.
 */

#include "type_checker_internal.h"
#include "type_checker_builtins_internal.h"
#include "type_checker_ownership_consumers_internal.h"
#include "type_checker_ownership_internal.h"
#include "../function_param_flow/function_param_publication_owner.h"
#include "../function_param_flow/function_param_publication_internal.h"
#include "../slot_analyzer_internal.h"
#include "../function_param_flow/function_param_flow_loan_order.h"
#include "../typed_map_query_fact_owner.h"
#include "../loan_copy_landing_owner.h"
#include "../formal_string_store_landing_owner.h"
#include "../indexed_string_named_call_owner.h"
#include "../indexed_string_borrow_owner.h"
#include "../array_storage_deferred_preservation_owner.h"
#include "../default_aggregate_move_rule.h"
#include "../builtin_kind.h"
#include "../diag_codes.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The bindings a loan's backing reached. */
typedef struct {
    uint32_t *ids;
    FunctionParamFlowResultPath *paths;
    size_t count;
    const ASTNode **preserving_assignments;
    size_t preserving_assignment_count;
} LoanCarriers;

void loan_carriers_release(LoanCarriers *carriers);
bool loan_assignment_restores_owner_path(SemanticContext *ctx,
    ASTNode *caller, const ASTNode *assignment, uint32_t owner,
    const FunctionParamFlowResultPath *owner_path);
bool escaped_loan_copy_boundary_repairable(SemanticContext *ctx,
    const SemanticParamPublicationView *view, const ASTNode *escape,
    const ASTNode *source, ASTNode *caller, const ASTNode *loan_site);
void
semantic_check_param_summary_escapes(ASTNode *node,
                                     size_t param_count,
                                     Type **param_types,
                                     Type *function_type,
                                     SemanticContext *ctx,
                                     bool normal_exit_closed);
bool formal_escape_effects_fail_closed(
    FunctionParamFlowSummaryStore *store, ASTNode *decl, size_t formal,
    unsigned *effects);
bool returned_loan_sources_admitted(FunctionParamFlowSummaryStore *store,
    FunctionParamFlowProgramPointIndex *index, const SemanticParamPublicationView *view,
    const PendingRefCall *loan, unsigned outward_effects,
    bool *independent_source);
bool function_param_flow_return_loan_admitted(SemanticContext *ctx,
    const SemanticParamPublicationView *view, const PendingRefCall *row, ASTNode **escape_site);
bool function_param_flow_read_payload_no_escape(SemanticContext *ctx,
    const SemanticParamPublicationView *view, const PendingReadPayloadLoan *row, ASTNode **escape_site);

#endif
