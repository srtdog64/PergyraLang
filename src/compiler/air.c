#include "air_shared.h"
#include "rir/rir_intent_projection.h"
#include "hir/hir_intent_using.h"

/* Detached AIR may await its RIR only when the complete checked inventory
 * contains no explicit read. Never interpret stripped rows as an empty set. */
static bool
air_may_defer_intent_rir(const HIRProgram *hir, const DIRProgram *dir)
{
    if (!hir || hir->intent_count != dir->intent_count ||
        !hir_intent_using_current(hir, dir->program_root)) return false;
    size_t count = 0;
    const PgyIntentUsingFact *rows = pgy_using_rows(hir->intent_using_snapshot, &count);
    for (size_t i = 0; i < count; ++i)
        if (rows[i].kind == PGY_USING_EXPLICIT_ZONE_READ) return false;
    return true;
}


size_t
air_drift_count(const AIRProgram *air)
{
    return air != NULL ? air->drift_count : 0;
}

const AIRDrift *
air_drift_at(const AIRProgram *air, size_t index)
{
    if (air == NULL || index >= air->drift_count)
        return NULL;
    return &air->drifts[index];
}

AIRProgram *
air_synthesize(const HIRProgram *hir,
               const DIRProgram *dir,
               const RIRProgram *rir,
               const char **code_out,
               char **error_message)
{
    if (code_out != NULL)
        *code_out = NULL;
    if (dir == NULL) {
        air_set_error(error_message, "AIR synthesis requires DIR input");
        return NULL;
    }

    /* A source-backed input must join the original DIR root before any DIR
     * row is projected.  Source-less hand-built fragments retain their
     * existing partial contract, not native provenance authority. */
    bool native_source = dir->source_program_syntax_id != 0 ||
        dir->source_origin != NULL ||
        dir->program_root != NULL ||
        (hir != NULL && (hir->source_program_syntax_id != 0 ||
                         hir->execution_census != NULL)) ||
        (rir != NULL && rir->program_root != NULL);
    if (native_source &&
        (!dir_source_program_current(dir, NULL) ||
         (hir != NULL &&
          !hir_cfg_program_execution_current(hir, dir->program_root)) ||
         (rir != NULL &&
          (rir->program_root == NULL ||
           !dir_source_program_current(dir, rir->program_root))))) {
        air_set_error(error_message,
                      "AIR inputs lack one original source program identity");
        return NULL;
    }

    if (native_source && (dir->intent_count || (hir && hir->intent_count)) &&
        !(rir ? rir_intent_projection_current(rir, hir, dir, NULL)
              : air_may_defer_intent_rir(hir, dir))) {
        air_set_error(error_message, "AIR intent event mismatch");
        return NULL;
    }

    AIRProgram *air = (AIRProgram *)calloc(1, sizeof(AIRProgram));
    if (air == NULL) {
        air_set_error(error_message, "AIR program allocation failed");
        return NULL;
    }
    air->strict_evidence = air_strict_evidence_enabled();
    if (hir != NULL)
        air_mark_hir_input(air);
    if (rir != NULL)
        air_mark_rir_input(air);

    size_t intent_node_count = 0;
    size_t boundary_node_count = 0;
    for (size_t i = 0; i < dir->intent_count; i++) {
        if (!air_count_add(&intent_node_count, dir->intents[i].step_count)) {
            air_destroy(air);
            air_set_error(error_message, "AIR intent count overflow");
            return NULL;
        }
        for (size_t j = 0; j < dir->intents[i].step_count; j++) {
            if (air_step_has_zone_boundary(&dir->intents[i].steps[j])) {
                if (!air_count_add(&boundary_node_count, 1)) {
                    air_destroy(air);
                    air_set_error(error_message, "AIR boundary count overflow");
                    return NULL;
                }
            }
            if (air_step_has_world_boundary(&dir->intents[i].steps[j])) {
                if (!air_count_add(&boundary_node_count, 1)) {
                    air_destroy(air);
                    air_set_error(error_message, "AIR boundary count overflow");
                    return NULL;
                }
            }
            if (!air_count_add(&boundary_node_count,
                               air_count_step_expr_boundaries(&dir->intents[i].steps[j]))) {
                air_destroy(air);
                air_set_error(error_message, "AIR boundary count overflow");
                return NULL;
            }
        }
    }
    if (hir != NULL) {
        for (size_t i = 0; i < hir->function_count; i++) {
            ASTNode *routine = hir->functions[i];
            if (air_routine_boundary_owner_name(routine) == NULL)
                continue;
            if (!air_count_add(&boundary_node_count,
                               air_count_routine_expr_boundaries(routine))) {
                air_destroy(air);
                air_set_error(error_message,
                              "AIR routine boundary count overflow");
                return NULL;
            }
        }
    }

    if (intent_node_count > 0) {
        if (intent_node_count > SIZE_MAX / sizeof(AIRIntentNode)) {
            air_destroy(air);
            air_set_error(error_message, "AIR intent allocation overflow");
            return NULL;
        }
        air->intents = (AIRIntentNode *)calloc(intent_node_count, sizeof(AIRIntentNode));
        if (air->intents == NULL) {
            air_destroy(air);
            air_set_error(error_message, "AIR intent allocation failed");
            return NULL;
        }
    }
    if (boundary_node_count > 0) {
        if (boundary_node_count > SIZE_MAX / sizeof(AIRBoundaryNode)) {
            air_destroy(air);
            air_set_error(error_message, "AIR boundary allocation overflow");
            return NULL;
        }
        air->boundaries = (AIRBoundaryNode *)calloc(boundary_node_count, sizeof(AIRBoundaryNode));
        if (air->boundaries == NULL) {
            air_destroy(air);
            air_set_error(error_message, "AIR boundary allocation failed");
            return NULL;
        }
    }
    air->intent_count = intent_node_count;
    air->boundary_count = boundary_node_count;

    size_t intent_index = 0;
    size_t boundary_index = 0;
    for (size_t i = 0; i < dir->intent_count; i++) {
        const DIRIntentInfo *info = &dir->intents[i];
        const char *owner_source = air_dir_node_name(dir, info->node_id);
        const char *owner = air_program_owned_name(air, owner_source);
        ASTNode *owner_ast = air_dir_node_ast(dir, info->node_id);
        if (owner_source != NULL && owner == NULL) {
            air_destroy(air);
            air_set_error(error_message, "AIR owner name allocation failed");
            return NULL;
        }
        for (size_t j = 0; j < info->step_count; j++) {
            const DIRIntentStep *step = &info->steps[j];
            AIRSyncClass sync_class = air_sync_from_dir_step(step);
            air->intents[intent_index].intent_owner = owner;
            if (!air_assign_owned_name(air, &air->intents[intent_index].step_name, step->name)) {
                air_destroy(air);
                air_set_error(error_message, "AIR intent step name allocation failed");
                return NULL;
            }
            air->intents[intent_index].step_index = step->index;
            air->intents[intent_index].ast =
                air_step_provenance_ast(step, owner_ast);
            air->intents[intent_index].sync_class = sync_class;
            air->intents[intent_index].failure_class = air_failure_from_dir_step(step);
            air->intents[intent_index].who_from_intent_default =
                step->who_inherited_from_intent;
            air->intents[intent_index].who_from_on_receiver =
                step->who_derived_from_on_receiver;
            air->intents[intent_index].who_from_single_participant =
                step->who_derived_from_single_participant;
            air->intents[intent_index].requires_from_action =
                step->requires_inherited_from_action;
            air->intents[intent_index].causes_from_action =
                step->causes_inherited_from_action;

            if (air_step_has_zone_boundary(step)) {
                air->boundaries[boundary_index].kind = AIR_BOUNDARY_ZONE;
                air->boundaries[boundary_index].owner_name = owner;
                if (!air_assign_owned_name(air,
                                           &air->boundaries[boundary_index].source_name,
                                           step->where_type_name)
                    || !air_assign_authority_names(air,
                                                   &air->boundaries[boundary_index],
                                                   step->authorized_by,
                                                   step->authorized_by_count)
                    || !air_assign_required_abilities(air,
                                                   &air->boundaries[boundary_index],
                                                   step->required_abilities,
                                                   step->required_ability_count)) {
                    air_destroy(air);
                    air_set_error(error_message, "AIR zone boundary allocation failed");
                    return NULL;
                }
                air->boundaries[boundary_index].intent_index = intent_index;
                air->boundaries[boundary_index].step_index = step->index;
                air->boundaries[boundary_index].ast =
                    air_step_provenance_ast(step, owner_ast);
                air->boundaries[boundary_index].sync_class = sync_class;
                air->boundaries[boundary_index].authority_required = step->authorized_by_count > 0;
                air->boundaries[boundary_index].source_from_intent_default =
                    step->where_inherited_from_intent;
                air->boundaries[boundary_index].source_from_action =
                    step->where_inherited_from_action;
                air->boundaries[boundary_index].source_from_transfer =
                    step->where_derived_from_transfer;
                air->boundaries[boundary_index].authority_from_zone =
                    step->authorized_by_derived_from_zone;
                air->boundaries[boundary_index].authority_from_action =
                    step->authorized_by_inherited_from_action;
                boundary_index++;
            }
            if (air_step_has_world_boundary(step)) {
                air->boundaries[boundary_index].kind = AIR_BOUNDARY_WORLD;
                air->boundaries[boundary_index].owner_name = owner;
                if (!air_assign_owned_name(air,
                                           &air->boundaries[boundary_index].source_name,
                                           step->transfer_to_alias != NULL
                                               ? step->transfer_to_alias
                                               : step->transfer_from_alias)
                    || !air_assign_authority_names(air,
                                                   &air->boundaries[boundary_index],
                                                   step->authorized_by,
                                                   step->authorized_by_count)
                    || !air_assign_required_abilities(air,
                                                   &air->boundaries[boundary_index],
                                                   step->required_abilities,
                                                   step->required_ability_count)) {
                    air_destroy(air);
                    air_set_error(error_message, "AIR world boundary allocation failed");
                    return NULL;
                }
                air->boundaries[boundary_index].intent_index = intent_index;
                air->boundaries[boundary_index].step_index = step->index;
                air->boundaries[boundary_index].ast =
                    air_step_provenance_ast(step, owner_ast);
                air->boundaries[boundary_index].sync_class = sync_class;
                air->boundaries[boundary_index].authority_required = step->authorized_by_count > 0;
                air->boundaries[boundary_index].source_from_transfer = true;
                air->boundaries[boundary_index].authority_from_zone =
                    step->authorized_by_derived_from_zone;
                air->boundaries[boundary_index].authority_from_action =
                    step->authorized_by_inherited_from_action;
                boundary_index++;
            }
            if (!air_append_step_expr_boundaries(air,
                                                air->boundaries,
                                                &boundary_index,
                                                intent_index,
                                                owner,
                                                owner_ast,
                                                step)) {
                air_destroy(air);
                air_set_error(error_message, "AIR boundary synthesis failed for intent step %s", step->name);
                return NULL;
            }
            intent_index++;
        }
    }
    if (hir != NULL) {
        for (size_t i = 0; i < hir->function_count; i++) {
            ASTNode *routine = hir->functions[i];
            const char *owner_source = air_routine_boundary_owner_name(routine);
            const char *owner;

            if (owner_source == NULL)
                continue;
            owner = air_program_owned_name(air, owner_source);
            if (owner == NULL) {
                air_destroy(air);
                air_set_error(error_message,
                              "AIR routine boundary owner allocation failed");
                return NULL;
            }
            if (!air_append_routine_expr_boundaries(air,
                                                    air->boundaries,
                                                    &boundary_index,
                                                    owner,
                                                    routine)) {
                air_destroy(air);
                air_set_error(error_message,
                              "AIR boundary synthesis failed for routine %s",
                              owner_source);
                return NULL;
            }
        }
    }
    if (intent_index != intent_node_count || boundary_index != boundary_node_count) {
        air_destroy(air);
        air_set_error(error_message,
                      "AIR synthesis count mismatch: intents %zu/%zu boundaries %zu/%zu",
                      intent_index,
                      intent_node_count,
                      boundary_index,
                      boundary_node_count);
        return NULL;
    }
    if (!air_collect_hir_evidence(air, hir, error_message)
        || !air_collect_rir_evidence(air, rir, hir, dir, error_message)
        || !air_collect_observability_schema_evidence(air, error_message)
        || !air_collect_runtime_frontier_policy_evidence(air, error_message)) {
        air_destroy(air);
        return NULL;
    }

    if (native_source) {
        AIRSourceOriginWitness *origin = calloc(1, sizeof(*origin));
        if (origin == NULL) {
            air_destroy(air);
            air_set_error(error_message,
                          "AIR source identity allocation failed");
            return NULL;
        }
        origin->owner = air;
        origin->program = dir->program_root;
        origin->program_id = dir->source_program_syntax_id;
        air->source_program_syntax_id = origin->program_id;
        air->source_origin = origin;
        origin->intent_count = air->intent_count;
        if (hir && hir->intent_count) {
            origin->intent_receipt = rir_intent_receipt_create(rir, hir, dir);
            if (!origin->intent_receipt || !air_source_program_current(air, origin->program)) {
                air_destroy(air);
                air_set_error(error_message, "AIR intent receipt mismatch");
                return NULL;
            }
        }
    }

    if (!air_verify(air, code_out, error_message)) {
        air_destroy(air);
        return NULL;
    }

    /* SEA finalization: every boundary, however it was built, gets its
       ExecutionLane classified through one owner. Later evidence stages call
       the same chokepoint after adding MIR facts, so JSON cannot expose stale
       lane facts. */
    air_refresh_execution_lane_facts(air);

    return air;
}

void
air_destroy(AIRProgram *air)
{
    if (air == NULL)
        return;
    air_clear_drifts(air);
    if (air->source_origin) free(air->source_origin->intent_wire);
    if (air->source_origin) rir_intent_receipt_destroy(air->source_origin->intent_receipt);
    free(air->source_origin);
    for (size_t i = 0; i < air->boundary_count; i++) {
        free((void *)air->boundaries[i].authority_names);
        free((void *)air->boundaries[i].required_abilities);
    }
    for (size_t i = 0; i < air->owned_name_count; i++)
        free(air->owned_names[i]);
    free(air->owned_names);
    free(air->slot_sites);
    free(air->machine_layer_sites);
    free(air->effect_sites);
    free(air->function_param_flow_summaries);
    free(air->lifecycle_state_spaces);
    free(air->intents);
    free(air->boundaries);
    free(air->evidence_nodes);
    free(air->propagation_requirements);
    free(air);
}
