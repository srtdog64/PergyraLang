#include "air_shared.h"
#include "rir/rir_intent_projection.h"
#include "mir/mir_intent_events.h"
#include "../semantic/collection_ownership_fact.h"
#include <string.h>

static bool
air_intent_steps_current(const AIRProgram *air, const AIRSourceOriginWitness *w)
{
    if (w->intent_count != air->intent_count || (air->intent_count && !air->intents))
        return false;
    const PgyUsingSnapshot *snapshot = rir_intent_snapshot(w->intent_receipt);
    if (!snapshot) return !air->intent_count;
    if (!pgy_using_current(snapshot, w->program)) return false;
    size_t count = 0, next = 0;
    const PgyIntentUsingFact *rows = pgy_using_rows(snapshot, &count);
    for (size_t i = 0; i < ast_program_statement_count(w->program); ++i) {
        ASTNode *intent = ast_program_statement(w->program, i);
        if (!intent || intent->type != AST_INTENT_DECL) continue;
        size_t n = 0;
        ASTNode **steps = ast_intent_decl_steps(intent, &n);
        for (size_t j = 0; j < n; ++j) {
            if (next >= air->intent_count || !steps || !steps[j]) return false;
            const AIRIntentNode *node = &air->intents[next++];
            if (node->ast != steps[j] || node->step_index != j) return false;
            if (ast_intent_decl_has_typed_result(intent)) continue;
            if (!count || rows->step_id != ast_node_stable_id(node->ast) ||
                rows->intent_id != ast_node_stable_id(intent) ||
                !node->step_name || !ast_intent_step_name(node->ast) ||
                strcmp(node->step_name, ast_intent_step_name(node->ast)) ||
                !node->intent_owner || !ast_intent_decl_name(intent) ||
                strcmp(node->intent_owner, ast_intent_decl_name(intent))) return false;
            ++rows;
            --count;
        }
    }
    return !count && next == air->intent_count;
}


bool
air_source_program_current(const AIRProgram *air,
                           const ASTNode *expected_program)
{
    const AIRSourceOriginWitness *w = air == NULL ? NULL : air->source_origin;
    return w != NULL && w->owner == air && w->program != NULL &&
        w->program->type == AST_PROGRAM && w->program_id != 0 &&
        air->source_program_syntax_id == w->program_id &&
        ast_node_stable_id(w->program) == w->program_id &&
        air_intent_steps_current(air, w) &&
        (expected_program == NULL || (expected_program == w->program &&
            ast_node_stable_id(expected_program) == w->program_id));
}

bool
air_mir_source_current(const AIRProgram *air, const MIRProgram *mir)
{
    if (air == NULL || mir == NULL)
        return false;

    bool native_source = air->source_program_syntax_id != 0 ||
        air->source_origin != NULL ||
        mir->collection_effect_source_program != NULL ||
        mir->collection_effect_snapshot != NULL;
    if (!native_source)
        return true;

    const ASTNode *source = mir->collection_effect_source_program;
    return source != NULL && mir->collection_effect_snapshot != NULL &&
        air_source_program_current(air, source) &&
        rir_intent_receipts_match(air->source_origin->intent_receipt,
                                  mir->intent_receipt, source) &&
        mir_intent_events_current(mir) &&
        semantic_collection_effect_snapshot_current(
            mir->collection_effect_snapshot, source, NULL);
}

const char *
air_routine_boundary_owner_name(const ASTNode *routine)
{
    if (routine == NULL || routine->type != AST_FUNC_DECL)
        return NULL;
    return ast_declaration_name(routine);
}

bool
air_count_add(size_t *count, size_t addend)
{
    if (count == NULL || *count > SIZE_MAX - addend)
        return false;
    *count += addend;
    return true;
}

bool
air_assign_authority_names(AIRProgram *air,
                           AIRBoundaryNode *boundary,
                           const char **names,
                           size_t name_count)
{
    if (boundary == NULL)
        return false;
    boundary->authority_names = NULL;
    boundary->authority_name_count = 0;
    if (name_count == 0)
        return true;
    if (name_count > SIZE_MAX / sizeof(char *))
        return false;

    boundary->authority_names = (const char **)calloc(name_count, sizeof(char *));
    if (boundary->authority_names == NULL)
        return false;

    for (size_t i = 0; i < name_count; i++) {
        const char *copy = air_program_owned_name(air, names != NULL ? names[i] : NULL);
        if (copy == NULL)
            return false;
        boundary->authority_names[i] = copy;
    }
    boundary->authority_name_count = name_count;
    return true;
}

/* The `requires` contracts the boundary's authority must hold (Pergyra authority
   is contract-based). Mirrors air_assign_authority_names; strings are pooled. */
bool
air_assign_required_abilities(AIRProgram *air,
                              AIRBoundaryNode *boundary,
                              const char **names,
                              size_t name_count)
{
    if (boundary == NULL)
        return false;
    boundary->required_abilities = NULL;
    boundary->required_ability_count = 0;
    if (name_count == 0)
        return true;
    if (name_count > SIZE_MAX / sizeof(char *))
        return false;

    boundary->required_abilities =
        (const char **)calloc(name_count, sizeof(char *));
    if (boundary->required_abilities == NULL)
        return false;

    for (size_t i = 0; i < name_count; i++) {
        const char *copy = air_program_owned_name(air,
            names != NULL ? names[i] : NULL);
        if (copy == NULL)
            return false;
        boundary->required_abilities[i] = copy;
    }
    boundary->required_ability_count = name_count;
    return true;
}

const char *
air_dir_node_name(const DIRProgram *dir, size_t node_id)
{
    if (dir == NULL)
        return NULL;
    for (size_t i = 0; i < dir->node_count; i++) {
        if (dir->nodes[i].id == node_id)
            return dir->nodes[i].name;
    }
    return NULL;
}

ASTNode *
air_dir_node_ast(const DIRProgram *dir, size_t node_id)
{
    if (dir == NULL)
        return NULL;
    for (size_t i = 0; i < dir->node_count; i++) {
        if (dir->nodes[i].id == node_id)
            return dir->nodes[i].ast;
    }
    return NULL;
}

ASTNode *
air_step_provenance_ast(const DIRIntentStep *step, ASTNode *owner_ast)
{
    return step != NULL && step->ast != NULL ? step->ast : owner_ast;
}

AIRSyncClass
air_sync_from_dir_step(const DIRIntentStep *step)
{
    if (step == NULL)
        return AIR_SYNC_UNKNOWN;
    if (step->transfer_from_alias != NULL || step->transfer_to_alias != NULL)
        return AIR_SYNC_ASYNC;
    return AIR_SYNC_SYNC;
}

AIRFailureClass
air_failure_from_dir_step(const DIRIntentStep *step)
{
    if (step == NULL)
        return AIR_FAILURE_UNKNOWN;
    if (step->causes_effect_name != NULL)
        return AIR_FAILURE_COMPENSABLE;
    return AIR_FAILURE_RECOVERABLE;
}

bool
air_strict_evidence_enabled(void)
{
    const char *value = getenv("PGY_AIR_STRICT_EVIDENCE");
    if (value == NULL || value[0] == '\0')
        return true;
    if (pgy_env_value_is_false(value))
        return false;
    return true;
}

bool
air_intent_storage_valid(const AIRProgram *air)
{
    return air != NULL && (air->intent_count == 0 || air->intents != NULL);
}

bool
air_boundary_storage_valid(const AIRProgram *air)
{
    return air != NULL
        && (air->boundary_count == 0 || air->boundaries != NULL);
}

bool
air_drift_storage_valid(const AIRProgram *air)
{
    return air != NULL && (air->drift_count == 0 || air->drifts != NULL);
}

bool
air_has_hir_input(const AIRProgram *air)
{
    return air != NULL && air->has_hir_input;
}

bool
air_has_rir_input(const AIRProgram *air)
{
    return air != NULL && air->has_rir_input;
}

bool
air_has_mir_input(const AIRProgram *air)
{
    return air != NULL && air->has_mir_input;
}

size_t
air_unproven_retain_count(const AIRProgram *air)
{
    return air != NULL ? air->unproven_retain_count : 0;
}

size_t
air_inherent_concurrency_count(const AIRProgram *air)
{
    return air != NULL ? air->inherent_concurrency_count : 0;
}

size_t
air_slot_capability_retain_count(const AIRProgram *air)
{
    return air != NULL ? air->slot_capability_retain_count : 0;
}

uint32_t
air_program_capabilities(const AIRProgram *air)
{
    return air != NULL ? air->program_capabilities : 0u;
}

size_t
air_slot_site_count(const AIRProgram *air)
{
    return air != NULL ? air->slot_site_count : 0;
}

const AIRSlotSite *
air_slot_site_at(const AIRProgram *air, size_t index)
{
    if (air == NULL || index >= air->slot_site_count)
        return NULL;
    return &air->slot_sites[index];
}

size_t
air_machine_layer_site_count(const AIRProgram *air)
{
    return air != NULL ? air->machine_layer_site_count : 0;
}

const AIRMachineLayerSite *
air_machine_layer_site_at(const AIRProgram *air, size_t index)
{
    if (air == NULL || index >= air->machine_layer_site_count)
        return NULL;
    return &air->machine_layer_sites[index];
}

size_t
air_effect_site_count(const AIRProgram *air)
{
    return air != NULL ? air->effect_site_count : 0;
}

const AIREffectSite *
air_effect_site_at(const AIRProgram *air, size_t index)
{
    if (air == NULL || index >= air->effect_site_count)
        return NULL;
    return &air->effect_sites[index];
}

size_t
air_function_param_flow_summary_count(const AIRProgram *air)
{
    return air != NULL ? air->function_param_flow_summary_count : 0;
}

const AIRFunctionParamFlowSummary *
air_function_param_flow_summary_at(const AIRProgram *air, size_t index)
{
    if (air == NULL || index >= air->function_param_flow_summary_count)
        return NULL;
    return &air->function_param_flow_summaries[index];
}

size_t
air_lifecycle_state_space_count(const AIRProgram *air)
{
    return air != NULL ? air->lifecycle_state_space_count : 0;
}

const AIRLifecycleStateSpace *
air_lifecycle_state_space_at(const AIRProgram *air, size_t index)
{
    if (air == NULL || index >= air->lifecycle_state_space_count)
        return NULL;
    return &air->lifecycle_state_spaces[index];
}

bool
air_requires_strict_evidence(const AIRProgram *air)
{
    return air != NULL && air->strict_evidence;
}

void
air_mark_hir_input(AIRProgram *air)
{
    if (air != NULL)
        air->has_hir_input = true;
}

void
air_mark_rir_input(AIRProgram *air)
{
    if (air != NULL)
        air->has_rir_input = true;
}

void
air_mark_mir_input(AIRProgram *air)
{
    if (air != NULL)
        air->has_mir_input = true;
}

size_t
air_intent_node_count(const AIRProgram *air)
{
    return air != NULL ? air->intent_count : 0;
}

const AIRIntentNode *
air_intent_node_at(const AIRProgram *air, size_t index)
{
    if (air == NULL || index >= air->intent_count)
        return NULL;
    return &air->intents[index];
}

size_t
air_boundary_node_count(const AIRProgram *air)
{
    return air != NULL ? air->boundary_count : 0;
}

const AIRBoundaryNode *
air_boundary_node_at(const AIRProgram *air, size_t index)
{
    if (air == NULL || index >= air->boundary_count)
        return NULL;
    return &air->boundaries[index];
}

AIRBoundaryNode *
air_boundary_node_mut_at(AIRProgram *air, size_t index)
{
    if (air == NULL || index >= air->boundary_count)
        return NULL;
    return &air->boundaries[index];
}

void
air_refresh_execution_lane_facts(AIRProgram *air)
{
    if (air == NULL)
        return;
    for (size_t i = 0; i < air->boundary_count; i++) {
        air->boundaries[i].boundary_capture =
            air_boundary_capture_fact(&air->boundaries[i]);
        air->boundaries[i].execution_lane =
            pgy_classify_execution_lane(&air->boundaries[i].boundary_capture);
    }
}
