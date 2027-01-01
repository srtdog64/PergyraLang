/*
 * Copyright (c) 2025 Pergyra Language Project
 * All rights reserved.
 *
 * Type Checker: expression type inference and rule validation
 */

#ifndef PERGYRA_TYPE_CHECKER_H
#define PERGYRA_TYPE_CHECKER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "../parser/ast.h"
#include "../parser/ast_try_let_lowering.h"
#include "../common/arena.h"
#include "diagnostic_types.h"
#include "type_system.h"
#include "symbol_table.h"
#include "builtin_kind.h"
#include "boundary_witness.h"
#include "parallel_capture_facts.h"
#include "resource_flow_fact.h"
#include "intent_using_fact.h"
#include "loop_flow_fact.h"
#include "function_param_flow/function_param_flow_fact.h"
#include "iteration_type_fact.h"
#include "destructure_type_fact.h"
#include "match_binding_type_fact.h"
#include "domain_runtime_fact.h"
#include "nominal_layer_capacity_owner.h"
#include "collection_ownership_fact.h"
#include "formal_string_store_landing_owner.h"

#if defined(__GNUC__) || defined(__clang__)
#define PGY_PRINTF_LIKE(fmt_index, first_arg) \
    __attribute__((format(printf, fmt_index, first_arg)))
#else
#define PGY_PRINTF_LIKE(fmt_index, first_arg)
#endif

/* Forward declarations */
typedef struct SemanticContext SemanticContext;
typedef struct TypeResolutionNode TypeResolutionNode;
typedef struct TypeResolutionEdge TypeResolutionEdge;
typedef struct TypeResolutionGraph TypeResolutionGraph;

typedef struct {
    ASTNode *decl, *alias_owner;
    uint32_t id, alias_owner_id;
} SemanticNestedCallable;
typedef struct {
    ASTNode *decl;
    const char *type_name;
    size_t source_order;
} SemanticRoleForTypeDecl;
typedef struct ResourceFlowUniverse ResourceFlowUniverse;
typedef struct LoopFlowSummaryStore LoopFlowSummaryStore;
typedef struct TransactionFlowContext TransactionFlowContext;
typedef struct CallableCapabilityStore CallableCapabilityStore;
typedef struct CallableCapabilityRoutine CallableCapabilityRoutine;
typedef struct FunctionParamFlowSummaryStore FunctionParamFlowSummaryStore;
typedef struct FunctionParamPublicationStore FunctionParamPublicationStore;
typedef struct TypedMapQueryFactStore TypedMapQueryFactStore;
typedef struct CollectionOwnedElementRequirementStore CollectionOwnedElementRequirementStore;
typedef struct ArrayStorageDeferredPreservationStore ArrayStorageDeferredPreservationStore;
typedef struct StringWindowExtentStore StringWindowExtentStore;
typedef struct IndexedStringNamedCallStore IndexedStringNamedCallStore;
typedef struct OwnedStringArrayPushCandidate OwnedStringArrayPushCandidate;

#define SEMANTIC_MAX_LOOP_DEPTH 64

typedef enum
{
    SEMANTIC_SPAWN_HANDLE_UNOWNED = 0,
    SEMANTIC_SPAWN_HANDLE_BINDING,
    SEMANTIC_SPAWN_HANDLE_IMMEDIATE_AWAIT
} SemanticSpawnHandleUse;


typedef enum
{
    TYPE_RES_NODE_TYPE_REF,
    TYPE_RES_NODE_BUILTIN,
    TYPE_RES_NODE_DECL,
    TYPE_RES_NODE_ALIAS,
    TYPE_RES_NODE_GENERIC_PARAM,
    TYPE_RES_NODE_LOCAL_CONTRACT,
    TYPE_RES_NODE_PROJECTION_PATH
} TypeResolutionNodeKind;

struct TypeResolutionNode
{
    TypeResolutionNodeKind kind;
    const ASTNode         *site;
    char                  *label;
};

struct TypeResolutionEdge
{
    size_t from;
    size_t to;
    char  *reason;
};

struct TypeResolutionGraph
{
    TypeResolutionNode *nodes;
    size_t              node_count;
    size_t              node_capacity;
    /* Exact identity projection for (kind, site, label).  Slots hold the
     * stable node ordinal plus one; node order remains the semantic order. */
    size_t             *node_identity_slots;
    size_t              node_identity_capacity;

    TypeResolutionEdge *edges;
    size_t              edge_count;
    size_t              edge_capacity;
    /* Positive projection of exact (source node, reason) edge rows.  Slots
     * hold the first matching edge ordinal plus one. */
    size_t             *edge_reason_slots;
    size_t              edge_reason_capacity;
    const TypeResolutionEdge *edge_reason_edges;
    size_t              edge_reason_edge_count;
    bool                edge_reason_projection_ready;
};

/*
 * Semantic analysis context - passed through all check functions
 */
struct SemanticContext
{
    Scope*       scope;          /* Current scope                  */
    ASTNode*     program_root;   /* Root AST for cross-decl lookup */
    PgyNominalLayerSnapshot *nominal_layer_snapshot; /* mutable checked occurrence recorder */
    uint32_t     synthetic_stable_id_next; /* identities for checker-built nodes; 0 until first use */
    const uint32_t *string_store_landing_plan; /* store calls an earlier analysis selected */
    const PgyStringStoreLandingKind *string_store_landing_plan_kinds;
    size_t       string_store_landing_plan_count;
    uint32_t    *string_store_landing_selected; /* store calls this analysis selects */
    PgyStringStoreLandingKind *string_store_landing_selected_kinds;
    const ASTNode **string_store_landing_selected_nodes; /* exact calls for current-round revalidation */
    uint32_t    *string_store_landing_selected_routines; /* exact routine owner per selected call */
    uint32_t    *string_store_landing_selected_formals; /* nonzero only for a formal String escape */
    size_t       string_store_landing_selected_count, string_store_landing_selected_capacity;
    OwnedStringArrayPushCandidate *owned_string_array_push_candidates;
    size_t       owned_string_array_push_candidate_count;
    size_t       owned_string_array_push_candidate_capacity;
    uint32_t    *loan_copy_landing_selected; /* getter calls whose result a next analysis clones */
    size_t       loan_copy_landing_selected_count, loan_copy_landing_selected_capacity;
    AstTryRow   *try_rows; /* each checked `?` and its exit */
    size_t       try_row_count, try_row_capacity;
    const ASTNode *try_let_initializer; /* the `?` a let is binding */
    bool         loan_copy_landing_has_deferred_error;
    bool         loan_copy_landing_emitting_deferred;
    size_t       loan_copy_landing_tail_diagnostic_revision;
    uint32_t     loan_copy_landing_tail_function_id;
    const char*  current_module_path; /* Origin module under analysis */
    ASTNode*     current_relation; /* Enclosing relation decl       */
    ASTNode*     current_effect;   /* Enclosing effect decl         */
    ASTNode*     current_party;    /* Enclosing party decl when any */
    ASTNode*     current_role_decl; /* Role whose impl bodies are checked;
                                      * their `self` is its `for` target */
    /* docs/206 section 1: parties this function binds and the party
     * identifiers it uses as values, crossed when the function ends
     * (type_checker_bound_party_escape.c). */
    const char** bound_party_names;
    size_t       bound_party_count;
    size_t       bound_party_capacity;
    ASTNode**    party_value_uses;
    size_t       party_value_use_count;
    size_t       party_value_use_capacity;
    ASTNode*     current_roster;   /* Enclosing roster decl when any */
    ASTNode*     current_nominal_decl; /* Enclosing nominal decl      */
    ASTNode*     current_zone;   /* Enclosing zone decl when any   */
    ASTNode*     current_world;  /* Enclosing world decl when any  */
    ASTNode*     current_function_decl; /* Enclosing function/action decl */
    Type*        current_return; /* Expected return type of func   */
    /* Return-type inference: when a func has no `-> Type`, the body's returns
     * are accumulated here and unified into the function's return type. */
    bool         inferring_return;        /* current func has no annotation  */
    Type*        inferred_return;         /* unified return type, NULL = none */
    bool         inferred_return_conflict;/* returns disagree -> loud error  */
    Type*        expected_lambda_type; /* Contextual func type for lambda */
    bool         capture_allowed_let_init; /* lambda is a callable-let initializer:
                                            * Stage A copy-capture is wired only for
                                            * this non-escaping position (docs/135) */
    Type*        expected_collection_type; /* Contextual collection type for a
                                            * literal initializer: drives the
                                            * sequence ctor (Array/List/Queue). */
    ASTNode*     expected_result_constructor; /* Exact Some/Ok/Err expression or
                                               * None at nominal field storage. */
    Type*        expected_result_type; /* Contextual Result or field Option type
                                        * for that exact expression only. */
    uint32_t     current_function_effects; /* Local diagnostic provenance */
    uint32_t     current_function_direct_effects; /* Call equations exclude callee summaries */
    uint32_t     current_function_capabilities; /* Inferred PGY_CAP_* mask */
    uint32_t     program_capabilities; /* Union of every used capability   */
    CallableCapabilityStore *callable_capabilities;
    CallableCapabilityRoutine *current_callable_capability;
    uint32_t     current_function_body_summary; /* Interprocedural body facts */
    bool         tracking_function_effects; /* Only inside function body */
    bool         emit_advisories; /* docs/140: run non-blocking meaning-axis
                                    * advisories. Off by default so batch/CI
                                    * compiles pay zero cost; the LSP turns it on
                                    * (advisories are an editor recognition aid). */
    bool         in_async_func;  /* Inside async func              */
    SemanticSpawnHandleUse spawn_handle_use; /* Direct spawn owner site */
    size_t       future_lifecycle_unreachable_depth;
                                    /* Static flow path excluded from joins */
    bool         in_parallel;    /* Inside parallel block          */
    bool         in_defer_cleanup; /* Deferred writes do not replace current storage. */
    Scope       *indexed_string_defer_scope;
    /* The scope a defer body is written in; outer bindings it reads are
     * checked at every exit (array_storage_defer_release_owner). */
    Scope       *defer_registration_scope;
    ASTNode     *indexed_string_defer_body;
    size_t       indexed_string_defer_sequence, indexed_string_next_defer_sequence;
    bool         indexed_string_nested_defer;
    /* Owned String transfers (owned_string_transfer_owner): releases so
     * far (a loop body that releases is checked once more) and the user-call
     * producers whose ownership is proved after Pass 2. */
    size_t       owned_string_release_count;
    struct OwnedStringPendingProof *owned_string_pending;
    size_t       owned_string_pending_count, owned_string_pending_capacity;
    /* String arguments read from a sibling inout/own argument's binding,
     * judged after Pass 2 (call_argument_move_order_owner). */
    struct CallArgumentSiblingPending *call_argument_sibling_pending;
    size_t       call_argument_sibling_count, call_argument_sibling_capacity;
    struct FormalReleaseRow *formal_release_rows;
    size_t       formal_release_count, formal_release_capacity;
    bool         formal_release_closed;
    /* String loans live across an inout call and their later reads, judged
     * after Pass 2 against the callee's formal release summary
     * (indexed_string_borrow_owner). */
    struct IndexedStringCallReleaseEdge *indexed_string_call_release_edges;
    size_t       indexed_string_call_release_edge_count, indexed_string_call_release_edge_capacity;
    struct IndexedStringCallReleaseRead *indexed_string_call_release_reads;
    size_t       indexed_string_call_release_read_count, indexed_string_call_release_read_capacity;
    /* Locals holding a String read through an aggregate member, and the
     * bindings each routine passes inout, judged after Pass 2
     * (member_element_borrow_carrier_owner). */
    struct MemberBorrowCarrierRow *member_borrow_carriers;
    size_t       member_borrow_carrier_count, member_borrow_carrier_capacity;
    struct MemberBorrowInoutRoot *member_borrow_inout_roots;
    size_t       member_borrow_inout_root_count, member_borrow_inout_root_capacity;
    /* Map storage sources whose String values changed, in check order
     * (map_string_payload_view_owner). */
    uint32_t    *map_payload_view_changes;
    size_t       map_payload_view_change_count, map_payload_view_change_capacity;
    /* Views that became invalid; a loop whose body adds one checks it again,
     * so a use before the change in the body meets the next pass's view. */
    size_t       map_payload_view_invalidation_count;
    bool         in_parallel_join_expr; /* Inside an expression-form
                                    * parallel join body (docs/181 R2):
                                    * the only scope where `give` is
                                    * legal. */
    int          loop_depth;     /* Inside loop nesting            */
    int          transaction_depth; /* Inside transaction nesting (fail scope) */
    TransactionFlowContext *transaction_flow; /* Synchronous failure destination. */
    const char  *loop_labels[SEMANTIC_MAX_LOOP_DEPTH];
    int32_t      next_entangle_pool; /* Compile-time entangle pool counter */

    /* Function-local flow identity and loop summaries.  These owners are
     * reset at each function boundary; snapshots borrow stable symbol indices
     * from the universe instead of treating allocation addresses as identity. */
    ResourceFlowUniverse *resource_flow_universe;
    LoopFlowSummaryStore *loop_flow_summaries;
    FunctionParamFlowSummaryStore *function_param_flow_summaries;
    FunctionParamPublicationStore *function_param_publications;
    TypedMapQueryFactStore *typed_map_query_facts;
    size_t       resource_flow_epoch;
    PgyResourceFlowFact *resource_flow_facts;
    size_t       resource_flow_fact_count;
    size_t       resource_flow_fact_capacity;
    PgyFunctionParamFlowFact *function_param_flow_facts;
    size_t       function_param_flow_fact_count;
    size_t       function_param_flow_fact_capacity;
    PgyLoopFlowSummaryFact *loop_flow_summary_facts;
    size_t       loop_flow_summary_fact_count;
    size_t       loop_flow_summary_fact_capacity;
    PgyLoopFlowStateFact *loop_flow_state_facts;
    size_t       loop_flow_state_fact_count;
    size_t       loop_flow_state_fact_capacity;
    bool         loop_flow_summary_capture_failed;
    PgyIterationTypeFact *iteration_type_facts;
    size_t       iteration_type_fact_count;
    size_t       iteration_type_fact_capacity;
    PgyDestructureTypeFact *destructure_type_facts;
    size_t       destructure_type_fact_count;
    size_t       destructure_type_fact_capacity;
    PgyMatchBindingTypeFact *match_binding_type_facts;
    size_t       match_binding_type_fact_count;
    size_t       match_binding_type_fact_capacity;
    PgyCollectionOwnershipFact *collection_ownership_facts;
    size_t       collection_ownership_fact_count;
    size_t       collection_ownership_fact_capacity;
    /* Ephemeral bootstrap refusal ratchet, consumed once after Pass 2. */
    CollectionOwnedElementRequirementStore *collection_owned_element_requirements;
    /* Pass 2 inout handoffs to user callees, decided once after Pass 2. */
    ArrayStorageDeferredPreservationStore *array_storage_deferred_preservations;
    /* Pass 2 string-window extent records, decided once after Pass 2. */
    StringWindowExtentStore *string_window_extents;
    /* Pass 2 String arguments to declared callees, decided once after Pass 2. */
    IndexedStringNamedCallStore *indexed_string_named_calls;

    /* Semantic-owned domain runtime identities.  Later stages may carry these
     * rows losslessly, but must not reconstruct participant roles or member
     * assignments from declaration order, spelling, or backend layout. */
    PgyDomainParticipantRoleFact *domain_participant_role_facts;
    size_t       domain_participant_role_fact_count;
    size_t       domain_participant_role_fact_capacity;
    PgyDomainProjectionMemberAssignmentFact
                *domain_projection_member_assignment_facts;
    size_t       domain_projection_member_assignment_fact_count;
    size_t       domain_projection_member_assignment_fact_capacity;

    Diagnostic** diagnostics;
    size_t       diagnostic_count;
    size_t       diagnostic_capacity;
    size_t       diagnostic_emission_revision;
    PgyArena     scratch_arena;

    char**       embedded_world_zone_names;
    char**       embedded_world_zone_world_names;
    char**       embedded_world_zone_slot_names;
    size_t       embedded_world_zone_count;
    size_t       embedded_world_zone_capacity;

    char**       stdlib_use_module_names;
    size_t       stdlib_use_module_count;
    size_t       stdlib_use_module_capacity;

    TypeResolutionGraph type_resolution_graph;
    size_t type_resolution_stage_graph_backed_skip_count;
    size_t type_resolution_dag_generic_contract_evidence_count;
    size_t type_resolution_dag_ability_consumer_evidence_count;
    size_t type_resolution_stage_alias_materialized_count;
    size_t type_resolution_stage_alias_diagnostic_unresolved_count;
    size_t type_resolution_stage_alias_diagnostic_cycle_count;
    char** type_resolution_stage_alias_diagnostic_names;
    size_t type_resolution_stage_alias_diagnostic_name_count;
    size_t type_resolution_stage_alias_diagnostic_name_capacity;

    /* Graph-backed staged type metadata (AST type node -> Type*).
     * Populated by the DAG stage after a successful materialization, then
     * reused by Pass 2 owner seams without re-entering recursive materialization. */
    struct {
        void **keys;     /* ASTNode * pointers */
        void **values;   /* Type * pointers */
        bool *owned;     /* true when the metadata cache owns the Type shell */
        void **index_keys;      /* ASTNode * -> entry index + 1 */
        size_t *index_entries;
        size_t count;
        size_t capacity;
        size_t index_capacity;
    } type_resolution_metadata;

    /* Top-level declaration lookup index (non-owning).
     * Built once from the AST program before DAG precollection so host,
     * alias, and domain lookup consumers do not rescan the program root. */
    struct {
        ASTNode **decls;
        const char **names;
        ASTNodeType *types;
        size_t count;
        size_t capacity;
        /* Open-addressing hash over (type, name) -> parallel-array index+1
         * (0 = empty), so semantic_host_index_find_decl_by_name is O(1) rather
         * than a linear scan. Host-decl lookup is called per type reference
         * (once per let, per parameter, per annotation...), so the scan made
         * whole-program semantic analysis O(references x host_decls) -- the
         * super-linear blowup that stalled large self-host inputs. Rebuilt by
         * semantic_build_host_decl_index; hash_capacity 0 means "not built,
         * fall back to the linear scan". */
        size_t *hash;
        size_t hash_capacity;
        /* Extern functions and nominal methods have no top-level name key.
         * Their exact source IDs are indexed once, not rescanned per call. */
        SemanticNestedCallable *nested_callables;
        size_t nested_count, nested_capacity;
        /* Role declarations sorted by their `for` type and then source order.
         * This is a non-owning projection of the same indexed declarations,
         * built once per semantic generation for role/operator consumers. */
        SemanticRoleForTypeDecl *roles_by_type;
        size_t role_count, role_capacity;
        bool roles_by_type_ready;
    } host_decl_index;

    size_t type_resolution_metadata_hits;
    size_t type_resolution_metadata_misses;
    size_t type_resolution_metadata_dead_ends;
    /* Dead-end family counters. These classify explicit DAG metadata dead ends,
     * not live fallback use. */
    size_t type_resolution_metadata_unresolved_named;
    size_t type_resolution_metadata_unresolved_generic_named;
    size_t type_resolution_metadata_unresolved_compound;
    size_t type_resolution_metadata_unresolved_other;
    size_t type_resolution_metadata_unresolved_named_builtin_shell;
    size_t type_resolution_metadata_unresolved_named_generic_class;
    size_t type_resolution_metadata_unresolved_named_alias;
    size_t type_resolution_metadata_unresolved_named_non_class_symbol;
    size_t type_resolution_metadata_unresolved_named_missing_symbol;

    PgyBoundaryWitnessSummary boundary_witness_summary;

    SemanticParallelCaptureBoundaryFact *parallel_capture_boundaries;
    size_t parallel_capture_boundary_count;
    size_t parallel_capture_boundary_capacity;

    bool         has_error;
    PgyIntentUsingFact *intent_using_facts;
    size_t intent_using_count;
    size_t intent_using_capacity;
    PgyIntentParticipant *intent_participants;
    size_t intent_participant_count, intent_participant_capacity;
};

/* -----------------------------------------------------------------
 * Context lifecycle
 * ----------------------------------------------------------------- */

SemanticContext* semantic_context_create(void);
void             semantic_context_destroy(SemanticContext* ctx);
void function_param_flow_summary_store_destroy(SemanticContext *ctx);

/* -----------------------------------------------------------------
 * Error / warning emission
 * ----------------------------------------------------------------- */

void semantic_error(SemanticContext* ctx, const ASTNode* node,
                    const char* fmt, ...) PGY_PRINTF_LIKE(3, 4);

/* Emit an error with a stable diagnostic code for downstream consumers.
 * `code` must be a string literal (e.g. "PGY_SEM_TYPE_MISMATCH") - its
 * lifetime is assumed to be static. Meaning is frozen once shipped. */
void semantic_error_code(SemanticContext* ctx, const char* code,
                         const ASTNode* node, const char* fmt, ...)
    PGY_PRINTF_LIKE(4, 5);

/* Emit an error with the full hint payload: stable code plus the
 * optional `cause_ir` and `fix_source` tags defined on the Diagnostic
 * struct. All three string fields must be static literals (non-owning,
 * lifetime-of-process). Pass NULL to omit a field. */
void semantic_error_with_hints(SemanticContext* ctx,
                               const char* code,
                               const char* cause_ir,
                               const char* fix_source,
                               const ASTNode* node,
                               const char* fmt, ...)
    PGY_PRINTF_LIKE(6, 7);

/* The stdlib `use` vocabulary: one list for the type checker's refusal of an
 * unknown name and for semantic's own stdlib preload. */
bool semantic_is_known_stdlib_use_module(const char* module_name);

/* Records a copy-landing refusal without stopping discovery of the remaining
 * landing identities in this analysis round. The SemanticResult still fails
 * unless a later landed round removes every such refusal. */
void semantic_loan_copy_landing_error_with_hints(SemanticContext* ctx,
                               const char* code,
                               const char* cause_ir,
                               const char* fix_source,
                               const ASTNode* node,
                               const char* fmt, ...)
    PGY_PRINTF_LIKE(6, 7);

void semantic_warning(SemanticContext* ctx, const ASTNode* node,
                      const char* fmt, ...) PGY_PRINTF_LIKE(3, 4);

void semantic_warning_code(SemanticContext* ctx, const char* code,
                           const ASTNode* node, const char* fmt, ...)
    PGY_PRINTF_LIKE(4, 5);

/* Warning variant of semantic_error_with_hints. */
void semantic_warning_with_hints(SemanticContext* ctx,
                                 const char* code,
                                 const char* cause_ir,
                                 const char* fix_source,
                                 const ASTNode* node,
                                 const char* fmt, ...)
    PGY_PRINTF_LIKE(6, 7);

/* Advisory (non-blocking) variant — the "third state" (docs/140). Does not set
 * has_error and is not counted as a warning; carries a meaning-axis squiggle. */
void semantic_advisory_with_hints(SemanticContext* ctx,
                                  const char* code,
                                  const char* cause_ir,
                                  const char* fix_source,
                                  const ASTNode* node,
                                  const char* fmt, ...)
    PGY_PRINTF_LIKE(6, 7);

void semantic_print_diagnostics(SemanticContext* ctx);

/* -----------------------------------------------------------------
 * Top-level check entry points
 * ----------------------------------------------------------------- */

bool type_check_program(ASTNode* program, SemanticContext* ctx);

/* -----------------------------------------------------------------
 * Declaration checkers
 * ----------------------------------------------------------------- */

bool type_check_func_decl(ASTNode* node, SemanticContext* ctx);
bool type_check_type_alias_stmt(ASTNode* node, SemanticContext* ctx);
bool type_check_class_decl(ASTNode* node, SemanticContext* ctx);
bool type_check_enum_decl(ASTNode* node, SemanticContext* ctx);
bool type_check_extern_block(ASTNode* node, SemanticContext* ctx);
bool type_check_let_decl(ASTNode* node, SemanticContext* ctx);
void semantic_bound_party_begin_function(SemanticContext* ctx);
void semantic_bound_party_note_bind(SemanticContext* ctx, const char* party_var);
void semantic_bound_party_note_value_use(SemanticContext* ctx, ASTNode* node);
void semantic_bound_party_end_function(SemanticContext* ctx);
/* docs/206 section 3: report a body binding whose name an enclosing scope
 * of the same function already binds. */
void semantic_local_name_rule_check(SemanticContext* ctx, ASTNode* site,
                                    const char* name);

/* -----------------------------------------------------------------
 * Statement checkers
 * ----------------------------------------------------------------- */

bool type_check_statement(ASTNode* node, SemanticContext* ctx);
bool type_check_block(ASTNode* node, SemanticContext* ctx);
bool type_check_use_decl(ASTNode* node, SemanticContext* ctx);
bool type_check_let_destructure_stmt(ASTNode* node, SemanticContext* ctx);
bool type_check_namespace_decl(ASTNode* node, SemanticContext* ctx);
bool type_check_unsafe_block(ASTNode* node, SemanticContext* ctx);
bool type_check_if_stmt(ASTNode* node, SemanticContext* ctx);
bool type_check_for_loop(ASTNode* node, SemanticContext* ctx);
bool type_check_while_loop(ASTNode* node, SemanticContext* ctx);
bool type_check_match_stmt(ASTNode* node, SemanticContext* ctx);
bool type_check_return_stmt(ASTNode* node, SemanticContext* ctx);
bool type_check_break_stmt(ASTNode* node, SemanticContext* ctx);
bool type_check_continue_stmt(ASTNode* node, SemanticContext* ctx);
bool type_check_defer_stmt(ASTNode* node, SemanticContext* ctx);
bool type_check_ability_decl(ASTNode* node, SemanticContext* ctx);
bool type_check_role_decl(ASTNode* node, SemanticContext* ctx);
bool type_check_party_decl(ASTNode* node, SemanticContext* ctx);
bool type_check_roster_decl(ASTNode* node, SemanticContext* ctx);
bool type_check_world_decl(ASTNode* node, SemanticContext* ctx);
bool type_check_relation_decl(ASTNode* node, SemanticContext* ctx);
bool type_check_effect_decl(ASTNode* node, SemanticContext* ctx);
bool type_check_zone_decl(ASTNode* node, SemanticContext* ctx);

/* Async system checkers */
bool type_check_async_block(ASTNode* node, SemanticContext* ctx);
bool type_check_select_stmt(ASTNode* node, SemanticContext* ctx);
Type* type_check_spawn_expr(ASTNode* expr, SemanticContext* ctx);
Type* type_check_channel_send(ASTNode* expr, SemanticContext* ctx);
Type* type_check_channel_recv(ASTNode* expr, SemanticContext* ctx);

/*
 * with slot<T> as s { ... }
 *
 * Validates that:
 *   - T is a valid type
 *   - s is registered as a Slot<T> in the inner scope
 *   - s is automatically released when the block exits
 */
bool type_check_with_stmt(ASTNode* node, SemanticContext* ctx);

/*
 * parallel { A()  B()  C() }
 *
 * Each task must be an expression statement.
 * Tasks must not write to the same Slot<T> simultaneously.
 * (basic check: no two tasks reference the same slot in write position)
 */
bool type_check_parallel_block(ASTNode* node, SemanticContext* ctx);

/* -----------------------------------------------------------------
 * Expression checkers - return inferred Type* (NULL on error)
 * ----------------------------------------------------------------- */

Type* type_check_expression(ASTNode* expr, SemanticContext* ctx);
Type* type_check_binary(ASTNode* expr, SemanticContext* ctx);
Type* type_check_unary(ASTNode* expr, SemanticContext* ctx);
Type* type_check_call(ASTNode* expr, SemanticContext* ctx);
Type* type_check_member_access(ASTNode* expr, SemanticContext* ctx);
Type* type_check_array_access(ASTNode* expr, SemanticContext* ctx);
Type* type_check_array_literal(ASTNode* expr, SemanticContext* ctx);
Type* type_check_map_literal(ASTNode* expr, SemanticContext* ctx);
Type* type_check_set_literal(ASTNode* expr, SemanticContext* ctx);
Type* type_check_assignment(ASTNode* expr, SemanticContext* ctx);
/* Types expr at a storage site whose type is already fixed; an empty
 * collection literal takes site_type (see type_checker_expr_collections.c). */
Type* type_check_expression_at_typed_site(ASTNode* expr, Type* site_type,
                                          SemanticContext* ctx);
bool semantic_type_mentions_generic_param(const Type* type);
bool semantic_expr_is_empty_collection_literal(const ASTNode* expr);
bool semantic_expr_is_empty_collection_value(const ASTNode* expr);
bool semantic_literal_takes_place_type(const ASTNode* expr);
const char* semantic_empty_collection_constructor_name(const Type* type);
Type* semantic_empty_collection_site_type(ASTNode* expr, SemanticContext* ctx);
/* True only for the copy planner's transparent Clone wrapper around an empty
 * collection literal. A source-spelled Clone is not a contextual type site. */
bool semantic_expr_is_compiler_clone_of_empty_collection(
    const ASTNode* expr);

/* -----------------------------------------------------------------
 * Resource-handle checkers (Pergyra core rules)
 *
 * Today the first concrete anchored resource family is Slot<T>/SecureSlot<T>.
 * Slot is the source-level modular resource boundary: callers observe the
 * Slot contract, not backend pointer/address ownership. Additional resource
 * families can grow on top of the same boundary model.
 * ----------------------------------------------------------------- */

/*
 * ClaimSlot<T>() - validates T is a known type, returns Slot<T>
 * ClaimSecureSlot<T>(level) - returns (SecureSlot<T>, SecurityToken)
 */
Type* type_check_claim_slot(ASTNode* call, SemanticContext* ctx);

/*
 * Write(slot, value)            - plain Slot<T>
 * Write(slot, value, token)     - SecureSlot<T>
 *
 * Rules enforced:
 *   R1: value type must match Slot inner type
 *   R2: SecureSlot requires exactly one token argument
 *   R3: token must be paired with this slot (not another slot's token)
 *   R4: slot must be in CLAIMED state
 */
bool type_check_write_slot(ASTNode* call, SemanticContext* ctx);

/*
 * Read(slot)         - plain Slot<T>, returns T
 * Read(slot, token)  - SecureSlot<T>, returns T
 *
 * Same rules as Write except no value argument.
 */
Type* type_check_read_slot(ASTNode* call, SemanticContext* ctx);

/*
 * Release(slot)         - plain Slot<T>
 * Release(slot, token)  - SecureSlot<T>
 *
 * Marks slot as RELEASED in symbol table.
 * Emits error if slot is already RELEASED.
 */
bool type_check_release_slot(ASTNode* call, SemanticContext* ctx);

/* -----------------------------------------------------------------
 * Built-in function dispatch
 *
 * Called from type_check_call when the callee is an identifier
 * matching a built-in name.
 * ----------------------------------------------------------------- */

Type* type_check_builtin_call(ASTNode* call, BuiltinKind kind,
                               SemanticContext* ctx);

/* -----------------------------------------------------------------
 * Utility
 * ----------------------------------------------------------------- */

/*
 * Check two types are compatible for assignment (from -> to).
 * Emits a semantic_error if not.
 */
bool require_assignable(Type* from, Type* to,
                         const ASTNode* site, SemanticContext* ctx);

/* -----------------------------------------------------------------
 * Semantic termination contract (docs/189 C8)
 *
 * Deterministic fail-closed backstops for the "semantic analysis must
 * terminate on every input" contract: a statement-flow depth cap and a
 * global step budget over statement/expression dispatches. Reset once
 * per semantic_analyze entry; tick returns false (after reporting once)
 * when the budget is exhausted so dispatchers unwind immediately.
 * ----------------------------------------------------------------- */
void semantic_termination_contract_reset(void);
bool semantic_termination_contract_tick(SemanticContext *ctx, ASTNode *site);

#endif /* PERGYRA_TYPE_CHECKER_H */
