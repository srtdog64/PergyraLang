#ifndef PERGYRA_HIR_H
#define PERGYRA_HIR_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "../parser/ast.h"
#include "../common/arena.h"
#include "../semantic/resource_flow_fact.h"
#include "../semantic/intent_using_fact.h"
#include "../semantic/loop_flow_fact.h"
#include "../semantic/function_param_flow/function_param_flow_fact.h"
#include "../semantic/iteration_type_fact.h"
#include "../semantic/destructure_type_fact.h"
#include "../semantic/match_binding_type_fact.h"
#include "../semantic/collection_ownership_fact.h"
#include "../semantic/region_escape_fact.h"
#include "../semantic/domain_runtime_fact.h"

typedef struct HIRProgram HIRProgram;
typedef struct HIRBasicBlock HIRBasicBlock;
typedef struct HIRPhiNode HIRPhiNode;
typedef struct HIRCFGExecutionWitness HIRCFGExecutionWitness;
typedef struct HIRProgramExecutionWitness HIRProgramExecutionWitness;
struct SemanticResult;

typedef enum
{
    HIR_SEMANTIC_PROJECTION_NONE = 0,
    HIR_SEMANTIC_PROJECTION_LOWER,
    HIR_SEMANTIC_PROJECTION_LOOP_FLOW,
    HIR_SEMANTIC_PROJECTION_ITERATION_TYPE,
    HIR_SEMANTIC_PROJECTION_DESTRUCTURE_TYPE,
    HIR_SEMANTIC_PROJECTION_MATCH_BINDING_TYPE,
    HIR_SEMANTIC_PROJECTION_COLLECTION_OWNERSHIP,
    HIR_SEMANTIC_PROJECTION_REGION_ESCAPE,
    HIR_SEMANTIC_PROJECTION_DOMAIN_RUNTIME_FACT,
    HIR_SEMANTIC_PROJECTION_NOMINAL_LAYER_CAPACITY,
    HIR_SEMANTIC_PROJECTION_VALIDATE
} HIRSemanticProjectionFailure;

typedef struct
{
    size_t       stable_index;
    uint32_t     declaration_syntax_id;
    uint32_t     line;
    uint32_t     column;
    uint32_t     symbol_kind;
    bool         is_parameter;
    size_t       parameter_index;
    const char  *name;
} HIRResourceFlowSymbol;

typedef struct
{
    size_t   parameter_index;
    uint32_t mask;
    uint32_t array_preserved;
} HIRFunctionParamFlowSummary;

typedef PgyLoopFlowStateFact HIRLoopFlowStateFact;
typedef PgyLoopFlowSummaryFact HIRLoopFlowSummaryFact;
typedef PgyIterationTypeFact HIRIterationTypeFact;
typedef PgyDestructureTypeFact HIRDestructureTypeFact;
typedef PgyMatchBindingTypeFact HIRMatchBindingTypeFact;
typedef PgyCollectionOwnershipFact HIRCollectionOwnershipFact;

typedef enum
{
    HIR_TOPLEVEL_EXTERN,
    HIR_TOPLEVEL_TYPE,
    HIR_TOPLEVEL_ABILITY,
    HIR_TOPLEVEL_ROLE,
    HIR_TOPLEVEL_PARTY,
    HIR_TOPLEVEL_SYSTEMIC,
    HIR_TOPLEVEL_WORLD,
    HIR_TOPLEVEL_RELATION,
    HIR_TOPLEVEL_EFFECT,
    HIR_TOPLEVEL_ZONE,
    
    HIR_TOPLEVEL_EVENT,
    HIR_TOPLEVEL_INTENT,
    HIR_TOPLEVEL_FUNCTION,
    HIR_TOPLEVEL_EXECUTABLE
} HIRTopLevelKind;

typedef enum
{
    HIR_PHASE_EXTERN,
    HIR_PHASE_TYPE,
    HIR_PHASE_CAPABILITY,
    HIR_PHASE_DOMAIN,
    HIR_PHASE_ROUTINE,
    HIR_PHASE_EXECUTABLE
} HIRPhase;

typedef struct
{
    HIRTopLevelKind kind;
    ASTNode        *ast;
    const char     *name;
} HIRTopLevelItem;

typedef struct
{
    size_t           id;
    uint32_t         source_syntax_id;
    HIRTopLevelKind  kind;
    HIRPhase         phase;
    ASTNode         *ast;
    const char      *name;
} HIRDecl;

typedef struct
{
    uint32_t         routine_id;
    uint32_t         source_syntax_id;
    size_t           decl_id;
    ASTNode         *declaration_ast;
    HIRTopLevelKind  kind;
    const char      *name;
    const char      *owner_name;
    /* HIR-owned callable signature cardinality.  Downstream flow validators
       must not reopen the AST to recover parameter bounds. */
    size_t           parameter_count;
    ASTNodeType      owner_ast_type;
    ASTNode         *ast;
    ASTNode         *body;
    bool             is_hosted;
    bool             is_action_like;
    bool             has_control_flow;
    bool             is_exported;
    bool             is_entry_reachable;
    const char     **signature_type_refs;
    size_t           signature_type_ref_count;
    size_t           signature_type_ref_capacity;
    const char     **direct_calls;
    uint32_t        *direct_call_decl_ids;
    size_t           direct_call_count;
    size_t           direct_call_capacity;
    uint32_t        *callee_routine_ids;
    size_t           callee_routine_count;
    size_t           callee_routine_capacity;
    size_t           reachable_block_count;
    size_t           dead_block_count;
    size_t           return_block_count;
    size_t           normal_exit_block_count;
    size_t           phi_candidate_count;
    size_t           phi_candidate_block_count;
    HIRResourceFlowSymbol *resource_flow_symbols;
    size_t                resource_flow_symbol_count;
    size_t                resource_flow_symbol_capacity;
    HIRFunctionParamFlowSummary *function_param_flow_summaries;
    size_t                        function_param_flow_summary_count;
    size_t                        function_param_flow_summary_capacity;
    HIRLoopFlowSummaryFact       *loop_flow_summaries;
    size_t                        loop_flow_summary_count;
    size_t                        loop_flow_summary_capacity;
    HIRLoopFlowStateFact         *loop_flow_states;
    size_t                        loop_flow_state_count;
    size_t                        loop_flow_state_capacity;
    HIRIterationTypeFact         *iteration_type_facts;
    size_t                        iteration_type_fact_count;
    size_t                        iteration_type_fact_capacity;
    HIRDestructureTypeFact       *destructure_type_facts;
    size_t                        destructure_type_fact_count;
    size_t                        destructure_type_fact_capacity;
    HIRMatchBindingTypeFact      *match_binding_type_facts;
    size_t                        match_binding_type_fact_count;
    size_t                        match_binding_type_fact_capacity;
    HIRCollectionOwnershipFact   *collection_ownership_facts;
    size_t                        collection_ownership_fact_count;
    size_t                        collection_ownership_fact_capacity;
    struct {
        struct HIRBasicBlock *blocks;
        size_t                block_count;
        size_t                block_capacity;
        size_t                entry_block;
    } cfg;
    bool             has_cfg;
    /* Issued once by the CFG finishing owner; borrows the original source AST. */
    HIRCFGExecutionWitness *execution_layout;
    /* Pass-local scratch arena: reused across HIR analysis passes
     * (dominance, natural-loop walk, future CFG transforms).  Lifetime
     * binds to the enclosing HIRRoutine — initialised at construction,
     * destroyed in hir_destroy(). */
    PgyArena         scratch;
    PgyIntentUsingFact *intent_using;
    size_t intent_using_count;
    bool ordinary_intent_checked;
} HIRRoutine;

typedef struct
{
    const HIRRoutine *routines;
    size_t            count;
} HIRRoutineInventory;

typedef struct
{
    HIRRoutine *routines;
    size_t      count;
} HIRMutableRoutineInventory;

typedef enum
{
    HIR_BLOCK_FALLTHROUGH,
    HIR_BLOCK_GOTO,
    HIR_BLOCK_BRANCH,
    HIR_BLOCK_RETURN,
    HIR_BLOCK_UNREACHABLE
} HIRBlockTerminatorKind;

typedef struct
{
    const char *name;
    uint32_t binding_syntax_id;
} HIRLocalBinding;

struct HIRPhiNode
{
    const char *name;
    uint32_t    binding_syntax_id;
    size_t     *incoming_predecessors;
    size_t      incoming_predecessor_count;
};

struct HIRBasicBlock
{
    size_t                  id;
    ASTNode               **statements;
    size_t                  statement_count;
    size_t                  statement_capacity;
    ASTNode               **resource_scope_exits;
    size_t                  resource_scope_exit_count;
    size_t                  resource_scope_exit_capacity;
    bool                    is_pin_region;
    bool                    is_select_case_body;
    bool                    pin_view_is_write;
    const char             *pin_source_name;
    const char             *pin_view_name;
    ASTNode                *pin_block_ast;
    bool                    is_loop_header;
    uint32_t                source_loop_syntax_id;
    size_t                  source_loop_exit;
    bool                    is_reachable;
    size_t                  loop_depth;
    HIRBlockTerminatorKind  terminator_kind;
    ASTNode                *terminator_condition;
    ASTNode                *terminator_value;
    /* Native source CFG: exact direct transaction failure receipt.  Only
     * this block can retire its source AST_FAIL marker into the checked edge. */
    ASTNode                *source_transaction_owner;
    ASTNode                *source_transaction_fail;
    size_t                  source_transaction_rollback_block;
    size_t                  source_transaction_continuation_block;
    size_t                  succ_true;
    size_t                  succ_false;
    bool                    has_succ_true;
    bool                    has_succ_false;
    size_t                 *predecessors;
    size_t                  predecessor_count;
    size_t                  predecessor_capacity;
    size_t                  rpo_index;
    size_t                  immediate_dominator;
    bool                    has_immediate_dominator;
    size_t                 *dom_tree_children;
    size_t                  dom_tree_child_count;
    size_t                  dom_tree_child_capacity;
    HIRLocalBinding        *local_defs;
    size_t                  local_def_count;
    size_t                  local_def_capacity;
    size_t                 *dominance_frontier;
    size_t                  dominance_frontier_count;
    size_t                  dominance_frontier_capacity;
    HIRLocalBinding        *phi_candidates;
    size_t                  phi_candidate_count;
    size_t                  phi_candidate_capacity;
    HIRPhiNode            *phi_nodes;
    size_t                  phi_node_count;
};

typedef enum
{
    HIR_DUMP_SUMMARY,
    HIR_DUMP_CFG,
    HIR_DUMP_DOM,
    HIR_DUMP_SSA
} HIRDumpMode;

typedef struct
{
    bool include_functions;
    bool include_intents;
    bool require_control_flow;
    bool require_action_like;
    bool require_cfg;
    bool require_entry_reachable;
} HIRRoutinePassFilter;

typedef bool (*HIRRoutinePassFn)(const HIRProgram *hir,
                                 const HIRRoutine *routine,
                                 void *userdata,
                                 char **error_message);

typedef struct
{
    const char       *name;
    HIRRoutinePassFilter filter;
    HIRRoutinePassFn  run;
    void             *userdata;
    size_t            routines_visited;
    size_t            routines_matched;
} HIRRoutinePass;

typedef struct
{
    bool include_functions;
    bool include_intents;
    bool require_cfg;
    bool require_entry_reachable;
    bool include_reachable_blocks;
    bool include_dead_blocks;
} HIRBlockPassFilter;

typedef bool (*HIRBlockPassFn)(const HIRProgram *hir,
                               const HIRRoutine *routine,
                               const HIRBasicBlock *block,
                               void *userdata,
                               char **error_message);

typedef struct
{
    const char        *name;
    HIRBlockPassFilter filter;
    HIRBlockPassFn     run;
    void              *userdata;
    size_t             routines_visited;
    size_t             blocks_visited;
    size_t             blocks_matched;
} HIRBlockPass;

struct HIRProgram
{
    HIRProgramExecutionWitness *execution_census;
    PgyUsingSnapshot *intent_using_snapshot;
    const struct PgyNominalLayerSnapshot *nominal_layer_snapshot; /* borrowed semantic owner identity */
    HIRTopLevelItem  *items;
    size_t            item_count;
    size_t            item_capacity;
    HIRDecl          *decls;
    size_t            decl_count;
    size_t            decl_capacity;
    HIRRoutine       *routines;
    size_t            routine_count;
    size_t            routine_capacity;

    ASTNode         **externs;
    size_t            extern_count;
    size_t            extern_capacity;
    ASTNode         **types;
    size_t            type_count;
    size_t            type_capacity;
    ASTNode         **abilities;
    size_t            ability_count;
    size_t            ability_capacity;
    ASTNode         **roles;
    size_t            role_count;
    size_t            role_capacity;
    ASTNode         **parties;
    size_t            party_count;
    size_t            party_capacity;
    ASTNode         **rosters;
    size_t            roster_count;
    size_t            roster_capacity;
    ASTNode         **worlds;
    size_t            world_count;
    size_t            world_capacity;
    ASTNode         **relations;
    size_t            relation_count;
    size_t            relation_capacity;
    ASTNode         **effects;
    size_t            effect_count;
    size_t            effect_capacity;
    ASTNode         **zones;
    size_t            zone_count;
    size_t            zone_capacity;
    ASTNode         **subjects;
    size_t            subject_count;
    size_t            subject_capacity;
    ASTNode         **events;
    size_t            event_count;
    size_t            event_capacity;
    ASTNode         **intents;
    size_t            intent_count;
    size_t            intent_capacity;
    ASTNode         **functions;
    size_t            function_count;
    size_t            function_capacity;
    ASTNode         **executables;
    size_t            executable_count;
    size_t            executable_capacity;
    ASTNode          *synthetic_executable_func;

    bool              has_main_function;
    bool              has_resource_flow_facts;
    bool              has_function_param_flow_facts;
    bool              has_loop_flow_facts;
    bool              has_iteration_type_facts;
    bool              has_destructure_type_facts;
    bool              has_match_binding_type_facts;
    bool              has_collection_ownership_facts;
    /* Semantic-owned bounded region rows retained at the HIR boundary. */
    bool              has_region_escape_facts;
    PgyRegionEscapeFact *region_escape_facts;
    size_t            region_escape_fact_count;
    /* Lossless semantic snapshot for the object/tobject -> layer runtime
     * boundary.  HIR owns every nested string and path-segment allocation. */
    bool              has_domain_runtime_facts;
    PgyDomainParticipantRoleFact *domain_participant_role_facts;
    size_t            domain_participant_role_fact_count;
    PgyDomainProjectionMemberAssignmentFact
                     *domain_projection_member_assignment_facts;
    size_t            domain_projection_member_assignment_fact_count;
    uint32_t          source_program_syntax_id;
};

HIRProgram *hir_lower(ASTNode *annotated_ast, char **error_message);
HIRProgram *hir_lower_with_semantic_facts(
    const struct SemanticResult *semantic,
    HIRSemanticProjectionFailure *failure,
    char **error_message);
bool hir_collection_effect_snapshot_current(
    const struct SemanticResult *semantic, const HIRProgram *hir,
    char **error_message);
HIRProgram *hir_lower_with_resource_flow_facts(
        ASTNode *annotated_ast,
        const PgyResourceFlowFact *facts,
        size_t fact_count,
        char **error_message);
HIRProgram *hir_lower_with_resource_and_param_flow_facts(
        ASTNode *annotated_ast,
        const PgyResourceFlowFact *resource_facts,
        size_t resource_fact_count,
        const PgyFunctionParamFlowFact *param_facts,
        size_t param_fact_count,
        char **error_message);
bool hir_attach_loop_flow_facts(
        HIRProgram *hir,
        const PgyLoopFlowSummaryFact *facts,
        size_t fact_count,
        const PgyLoopFlowStateFact *states,
        size_t state_count,
        char **error_message);
bool hir_attach_iteration_type_facts(
        HIRProgram *hir,
        const PgyIterationTypeFact *facts,
        size_t fact_count,
        char **error_message);
bool hir_attach_destructure_type_facts(
        HIRProgram *hir,
        const PgyDestructureTypeFact *facts,
        size_t fact_count,
        char **error_message);
bool hir_attach_match_binding_type_facts(
        HIRProgram *hir,
        const PgyMatchBindingTypeFact *facts,
        size_t fact_count,
        char **error_message);
bool hir_attach_collection_ownership_facts(
        HIRProgram *hir,
        const PgyCollectionOwnershipFact *facts,
        size_t fact_count,
        char **error_message);
bool hir_attach_region_escape_facts(
        HIRProgram *hir,
        const PgyRegionEscapeFact *facts,
        size_t fact_count,
        char **error_message);
void        hir_destroy(HIRProgram *hir);
bool        hir_validate(const HIRProgram *hir, char **error_message);
void        hir_dump(const HIRProgram *hir, FILE *out);
void        hir_dump_mode(const HIRProgram *hir, FILE *out, HIRDumpMode mode);
const char *hir_top_level_kind_name(HIRTopLevelKind kind);
const char *hir_phase_name(HIRPhase phase);
const HIRDecl *hir_find_decl(const HIRProgram *hir,
                             const char *name,
                             HIRTopLevelKind kind);
const HIRRoutine *hir_find_routine(const HIRProgram *hir,
                                   const char *name,
                                   HIRTopLevelKind kind);
const HIRRoutine *hir_find_routine_by_id(const HIRProgram *hir,
                                         uint32_t routine_id);
size_t hir_resource_flow_symbol_count(const HIRRoutine *routine);
const HIRResourceFlowSymbol *hir_resource_flow_symbol_at(
        const HIRRoutine *routine,
        size_t index);
void hir_routine_inventory_from_program(
        const HIRProgram *hir,
        HIRRoutineInventory *inventory);
const HIRRoutine *hir_routine_inventory_get(
        const HIRRoutineInventory *inventory,
        size_t index);
void hir_mutable_routine_inventory_from_program(
        HIRProgram *hir,
        HIRMutableRoutineInventory *inventory);
HIRRoutine *hir_mutable_routine_inventory_get(
        const HIRMutableRoutineInventory *inventory,
        size_t index);
bool hir_run_routine_pass(HIRProgram *hir,
                          HIRRoutinePass *pass,
                          char **error_message);
bool hir_run_block_pass(HIRProgram *hir,
                        HIRBlockPass *pass,
                        char **error_message);

#endif
