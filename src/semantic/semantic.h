/*
 * Copyright (c) 2025 Pergyra Language Project
 * All rights reserved.
 *
 * Semantic analyzer unified interface.
 * Runs semantic passes and returns an annotated AST plus source-of-truth
 * counters consumed by later compiler stages.
 */

#ifndef PERGYRA_SEMANTIC_H
#define PERGYRA_SEMANTIC_H

#include <stdbool.h>
#include <stddef.h>
#include "../parser/ast.h"
#include "../parser/ast_try_let_lowering.h"
#include "diagnostic_types.h"
#include "boundary_witness.h"
#include "lifecycle_state.h"
#include "parallel_capture_facts.h"
#include "resource_flow_fact.h"
#include "intent_using_fact.h"
#include "loop_flow_fact.h"
#include "function_param_flow/function_param_flow_fact.h"
#include "iteration_type_fact.h"
#include "destructure_type_fact.h"
#include "match_binding_type_fact.h"
#include "collection_ownership_fact.h"
#include "call_handoff_ledger.h"
#include "region_escape_fact.h"
#include "string_lifetime.h"
#include "domain_runtime_fact.h"
#include "nominal_layer_capacity_owner.h"
#include "type_system.h"
#include "callable_occurrence_receipt.h"
#include "formal_string_store_landing_owner.h"

/*
 * Result of semantic analysis
 */
typedef struct SemanticResult
{
    bool         success;
    ASTNode*     annotated_ast;     /* Same AST, with Type* attached */
    PgyCallableOccurrenceSnapshot *callable_occurrences;
    PgyNominalLayerSnapshot *nominal_layer_snapshot; /* immutable checked layer occurrences */
    Diagnostic** diagnostics;
    size_t       diagnostic_count;
    size_t       error_count;
    size_t       warning_count;
    size_t       advisory_count;   /* DIAG_ADVISORY — non-blocking, docs/140 */
    size_t       type_resolution_metadata_entries;
    size_t       type_resolution_metadata_hits;
    size_t       type_resolution_metadata_dead_ends;
    size_t       type_resolution_dag_generic_contract_evidence_count;
    size_t       type_resolution_dag_ability_consumer_evidence_count;
    PgyBoundaryWitnessSummary boundary_witness_summary;
    /* Sound, interprocedurally-inferred capability manifest: the union of every
     * PGY_CAP_* the program can exercise (the `--capability-manifest` artifact).
     * Best-effort lower bound w.r.t. dynamic dispatch; the runtime gate backstops. */
    uint32_t     program_capabilities;
    /* Snapshot of semantic lifecycle state-space facts. This is the source of
     * truth for AIR state-space exploration/fuzz manifests: downstream stages
     * must consume these facts instead of rebuilding lifecycle transitions from
     * AST source text. */
    LcSpec      *lifecycle_state_spaces;
    size_t       lifecycle_state_space_count;
    /* Stable boundary-ID concurrency facts. Backends consume the MIR
     * projection of this table, never checker annotations on AST nodes. */
    SemanticParallelCaptureBoundaryFact *parallel_capture_boundaries;
    size_t       parallel_capture_boundary_count;
    size_t       parallel_capture_boundary_capacity;
    /* Function-local ResourceFlowUniverse rows copied before semantic scope
     * teardown. HIR consumes these stable identities instead of rebuilding
     * them from Symbol pointers. */
    PgyResourceFlowFact *resource_flow_facts;
    size_t       resource_flow_fact_count;
    /* Immutable whole-loop transfer rows.  State ranges are keyed by the
     * function-local ResourceFlowUniverse stable index. */
    PgyLoopFlowSummaryFact *loop_flow_summary_facts;
    size_t                  loop_flow_summary_fact_count;
    PgyLoopFlowStateFact *loop_flow_state_facts;
    size_t                 loop_flow_state_fact_count;
    /* Immutable snapshot of demanded interprocedural parameter summaries. */
    PgyFunctionParamFlowFact *function_param_flow_facts;
    size_t       function_param_flow_fact_count;
    /* Semantic-owned for-loop header facts. MIR source-local capture consumes
     * these rows; it must not infer a binding type from AST expressions. */
    PgyIterationTypeFact *iteration_type_facts;
    size_t       iteration_type_fact_count;
    /* Positional destructure binding types keyed by stable syntax identity. */
    PgyDestructureTypeFact *destructure_type_facts;
    size_t       destructure_type_fact_count;
    /* Positional match-pattern binding types keyed by stable case identity. */
    PgyMatchBindingTypeFact *match_binding_type_facts;
    size_t       match_binding_type_fact_count;
    /* Stable Array<String> element-ownership rows.  Later stages consume
     * these identities instead of retaining or recreating Symbol state. */
    PgyCollectionOwnershipFact *collection_ownership_facts;
    size_t       collection_ownership_fact_count;
    PgyCollectionEffectSnapshot *collection_effect_snapshot;
    /* The call hand-off owner's class, action and copy rows (slice S2).
     * MIR borrows them for its JSON; nothing reads them for a verdict. */
    PgyStringLifetime string_lifetime;
    PgyCallHandoffLedger call_handoff_ledger;
    /* Semantic-owned bounded region escape facts. The driver converts these
     * stable rows into the verified plan; it must not rescan the AST. */
    PgyRegionEscapeFact *region_escape_facts;
    size_t               region_escape_fact_count;
    /* Exact semantic domain runtime facts.  The capacities are transferred
     * with the owning arrays so teardown remains symmetric even for a failed
     * analysis that produced only a prefix before reporting an error. */
    PgyDomainParticipantRoleFact *domain_participant_role_facts;
    size_t       domain_participant_role_fact_count;
    size_t       domain_participant_role_fact_capacity;
    PgyDomainProjectionMemberAssignmentFact
                *domain_projection_member_assignment_facts;
    size_t       domain_projection_member_assignment_fact_count;
    size_t       domain_projection_member_assignment_fact_capacity;
    /* Owns every Type this analysis allocated (WO-SEC-2). Borrowed Type*
     * held by symbols, IRs, or the backend stay valid until this result is
     * destroyed, which the driver does last. */
    TypeRegistry *owned_types;
    /* Store calls this analysis selects for an owned String landing; a
     * second analysis applies them (formal_string_store_landing_owner.h). */
    uint32_t     *string_store_landings;
    PgyStringStoreLandingKind *string_store_landing_kinds;
    size_t       string_store_landing_count;
    /* Getter calls whose loan failed only by an owner change; a second
     * analysis takes each as `Clone(call)` (default_aggregate_move_owner.h). */
    uint32_t     *loan_copy_landings;
    size_t       loan_copy_landing_count;
    /* Every checked `?` with the exit its operand and function decide; the
     * landing owner rewrites the lets that hold one. */
    AstTryRow    *try_rows;
    size_t       try_row_count;
    PgyIntentUsingFact *intent_using_facts;
    size_t intent_using_count;
    PgyUsingSnapshot *intent_using_snapshot;
} SemanticResult;

/* -----------------------------------------------------------------
 * Entry point
 *
 * Usage:
 *   ASTNode* ast = parser_parse(source);
 *   SemanticResult* result = semantic_analyze(ast);
 *
 *   if (!result->success) {
 *       semantic_result_print(result);
 *       return 1;
 *   }
 *
 *   codegen_generate(result->annotated_ast);
 *   semantic_result_destroy(result);
 * ----------------------------------------------------------------- */

SemanticResult* semantic_analyze(ASTNode* ast);
/* Like semantic_analyze, but with non-blocking meaning-axis advisories (docs/140)
 * enabled. Off by default (semantic_analyze) so batch/CI compiles pay nothing;
 * the LSP/editor path passes true. */
SemanticResult* semantic_analyze_ex(ASTNode* ast, bool emit_advisories);
/* An analysis that lands what earlier analyses selected: the String stores
 * by store call identity, and the loan copies by the identity of the
 * expression each wraps in Clone. Identities are the ones semantic analysis
 * assigns, which the same sources get again on every load. */
SemanticResult* semantic_analyze_with_landings(ASTNode* ast,
    const uint32_t* landings, const PgyStringStoreLandingKind* landing_kinds,
    size_t landing_count,
    const uint32_t* copies, size_t copy_count);
void            semantic_result_destroy(SemanticResult* result);
void            semantic_result_print(const SemanticResult* result);
size_t          semantic_result_type_resolution_metadata_entries(
                    const SemanticResult* result);
size_t          semantic_result_type_resolution_metadata_hits(
                    const SemanticResult* result);
size_t          semantic_result_type_resolution_metadata_dead_ends(
                    const SemanticResult* result);
size_t          semantic_result_dag_generic_contract_evidence_count(
                    const SemanticResult* result);
size_t          semantic_result_dag_ability_consumer_evidence_count(
                    const SemanticResult* result);
size_t          semantic_result_lifecycle_state_space_count(
                    const SemanticResult* result);
const LcSpec*   semantic_result_lifecycle_state_space_at(
                    const SemanticResult* result,
                    size_t index);
size_t          semantic_result_parallel_capture_boundary_count(
                    const SemanticResult *result);
const SemanticParallelCaptureBoundaryFact *
                semantic_result_parallel_capture_boundary_at(
                    const SemanticResult *result,
                    size_t index);

/*
 * Emit diagnostics as a JSON array to stderr.
 * Each entry: {
 *   "severity": "error" | "warning",
 *   "stage": "semantic",
 *   "layer": "type" | "resource" | "concurrency" | "domain" | ...,
 *   "code": "PGY_..."?,
 *   "cause_ir": "<stage>:<subsystem>:<condition>"?,
 *   "fix_source": "<stable-fix-token>"?,
 *   "location": {"line": N, "column": M},
 *   "message": "..."
 * }
 * Trailing newline appended. Produces an empty array ("[]") if there are
 * no diagnostics. Parseable with any standard JSON library.
 */
void            semantic_result_print_json(const SemanticResult* result);

#endif /* PERGYRA_SEMANTIC_H */
