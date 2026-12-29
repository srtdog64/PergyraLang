#include "air_evidence_certificate.h"

#include "air_internal.h"
#include "../air_shared.h"

#include <stddef.h>

/* FNV-1a is used only as a deterministic in-process certificate fingerprint.
 * It is an identity/mutation guard, not a cryptographic attestation.  The
 * proof-carrying artifact layer remains responsible for SHA-256 payload
 * digests when a certificate crosses a process or cache boundary. */
#define PGY_AIR_CERTIFICATE_FNV_OFFSET UINT64_C(1469598103934665603)
#define PGY_AIR_CERTIFICATE_FNV_PRIME  UINT64_C(1099511628211)

static void
mix_byte(uint64_t *hash, unsigned char value)
{
    *hash ^= (uint64_t)value;
    *hash *= PGY_AIR_CERTIFICATE_FNV_PRIME;
}

static void
mix_u64(uint64_t *hash, uint64_t value)
{
    for (size_t i = 0; i < sizeof(value); i++) {
        mix_byte(hash, (unsigned char)(value & UINT64_C(0xff)));
        value >>= 8;
    }
}

static void
mix_bool(uint64_t *hash, bool value)
{
    mix_byte(hash, value ? 1u : 0u);
}

static void
mix_text(uint64_t *hash, const char *text)
{
    if (text == NULL) {
        mix_byte(hash, 0u);
        return;
    }
    mix_byte(hash, 1u);
    while (*text != '\0')
        mix_byte(hash, (unsigned char)*text++);
    mix_byte(hash, 0u);
}

static void
mix_capture(uint64_t *hash, const BoundaryCaptureFact *capture)
{
    if (capture == NULL) {
        mix_byte(hash, 0u);
        return;
    }
    mix_byte(hash, 1u);
    mix_bool(hash, capture->captures_raw_slot);
    mix_bool(hash, capture->captures_live_view);
    mix_bool(hash, capture->captures_raw_channel);
    mix_bool(hash, capture->captures_pin);
    mix_bool(hash, capture->captures_value_only);
    mix_bool(hash, capture->requires_movability);
    mix_bool(hash, capture->is_deterministic_fork_join);
    mix_bool(hash, capture->is_await_heavy_local);
    mix_bool(hash, capture->has_io_or_ffi_effect);
    mix_bool(hash, capture->is_concurrent_site);
    mix_bool(hash, capture->crosses_authority_boundary);
}

uint64_t
pgy_air_evidence_certificate_fingerprint(const AIRProgram *air)
{
    uint64_t hash = PGY_AIR_CERTIFICATE_FNV_OFFSET;
    size_t intent_count;
    size_t boundary_count;
    size_t drift_count;
    size_t evidence_count;
    size_t propagation_requirement_count;
    size_t machine_layer_site_count;

    if (air == NULL
        || !air_intent_storage_valid(air)
        || !air_boundary_storage_valid(air)
        || !air_drift_storage_valid(air)
        || !air_evidence_inventory_storage_valid(air)
        || ((air->source_program_syntax_id != 0
             || air->source_origin != NULL)
            && !air_source_program_current(air, NULL))
        || air->function_param_flow_summary_count > air->function_param_flow_summary_capacity
        || (air->function_param_flow_summary_count > 0 && air->function_param_flow_summaries == NULL)
        || air->has_function_param_flow_facts != (air->function_param_flow_summary_count > 0)) {
        return 0;
    }
    intent_count = air_intent_node_count(air);
    boundary_count = air_boundary_node_count(air);
    drift_count = air_drift_count(air);
    evidence_count = air_evidence_node_count(air);
    propagation_requirement_count = air_propagation_requirement_count(air);
    machine_layer_site_count = air_machine_layer_site_count(air);

    mix_text(&hash, PGY_AIR_EVIDENCE_CERTIFICATE_SCHEMA);
    mix_u64(&hash, air->source_program_syntax_id);
    mix_bool(&hash, air_requires_strict_evidence(air));
    mix_bool(&hash, air_has_hir_input(air));
    mix_bool(&hash, air_has_rir_input(air));
    mix_bool(&hash, air_has_mir_input(air));
    mix_bool(&hash, air->mir_evidence_collection_started);
    mix_bool(&hash, air->mir_evidence_bound);
    mix_u64(&hash, air->mir_evidence_binding_fingerprint);
    if (air->source_origin && air->source_origin->intent_wire) {
        const AIRSourceOriginWitness *w = air->source_origin;
        mix_text(&hash, "pgy.air.ordinary.explicit.v1");
        mix_u64(&hash, w->intent_wire_size);
        for (size_t i = 0; i < w->intent_wire_size; ++i)
            mix_byte(&hash, w->intent_wire[i]);
    }
    mix_u64(&hash, intent_count);
    mix_u64(&hash, boundary_count);
    mix_u64(&hash, drift_count);
    mix_u64(&hash, evidence_count);
    mix_u64(&hash, propagation_requirement_count);
    mix_u64(&hash, air->hir_routine_evidence_count);
    mix_u64(&hash, air->hir_cfg_evidence_count);
    mix_u64(&hash, air->rir_boundary_evidence_count);
    mix_u64(&hash, air->rir_authority_evidence_count);
    mix_u64(&hash, air->mir_cleanup_evidence_count);
    mix_u64(&hash, air->mir_pin_cleanup_evidence_count);
    mix_u64(&hash, air->mir_terminator_evidence_count);
    mix_u64(&hash, air->mir_select_receive_evidence_count);
    mix_u64(&hash, air->dag_metadata_evidence_count);
    mix_u64(&hash, air->dag_generic_evidence_count);
    mix_u64(&hash, air->dag_ability_evidence_count);
    mix_u64(&hash, air->rir_effect_propagation_required_count);
    mix_u64(&hash, air->rir_effect_propagation_evidence_count);
    mix_u64(&hash, air->rir_relation_propagation_required_count);
    mix_u64(&hash, air->rir_relation_propagation_evidence_count);
    mix_u64(&hash, air->observability_schema_evidence_count);
    mix_u64(&hash, air->runtime_frontier_policy_evidence_count);
    mix_u64(&hash, air->unproven_retain_count);
    mix_u64(&hash, air->inherent_concurrency_count);
    mix_u64(&hash, air->slot_capability_retain_count);
    mix_u64(&hash, air->program_capabilities);
    mix_u64(&hash, air->slot_site_count);
    mix_u64(&hash, machine_layer_site_count);
    mix_u64(&hash, air->effect_site_count);
    mix_u64(&hash, air->function_param_flow_summary_count);
    mix_bool(&hash, air->has_function_param_flow_facts);
    mix_u64(&hash, air->lifecycle_state_space_count);

    /* Seal the copied rows in the MIR collector's inventory order, not only
     * the source binding token and count. Reordering also changes the seal. */
    for (size_t i = 0; i < air->function_param_flow_summary_count; i++) {
        const AIRFunctionParamFlowSummary *row = air_function_param_flow_summary_at(air, i);
        if (row == NULL) return 0;
        mix_u64(&hash, row->source_syntax_id);
        mix_text(&hash, row->routine);
        mix_u64(&hash, row->parameter_index);
        mix_u64(&hash, row->parameter_count);
        mix_u64(&hash, row->mask);
        mix_u64(&hash, row->array_preserved);
    }

    for (size_t i = 0; i < intent_count; i++) {
        const AIRIntentNode *intent = air_intent_node_at(air, i);
        if (intent == NULL)
            return 0;
        mix_text(&hash, intent->intent_owner);
        mix_text(&hash, intent->step_name);
        mix_u64(&hash, intent->step_index);
        mix_u64(&hash, intent->sync_class);
        mix_u64(&hash, intent->failure_class);
        mix_text(&hash, intent->compensation_hook);
        mix_bool(&hash, intent->who_from_intent_default);
        mix_bool(&hash, intent->who_from_on_receiver);
        mix_bool(&hash, intent->who_from_single_participant);
        mix_bool(&hash, intent->requires_from_action);
        mix_bool(&hash, intent->causes_from_action);
    }

    for (size_t i = 0; i < boundary_count; i++) {
        const AIRBoundaryNode *boundary = air_boundary_node_at(air, i);
        if (boundary == NULL)
            return 0;
        mix_u64(&hash, boundary->kind);
        mix_text(&hash, boundary->owner_name);
        mix_text(&hash, boundary->source_name);
        mix_u64(&hash, boundary->intent_index);
        mix_u64(&hash, boundary->step_index);
        mix_u64(&hash, boundary->source_stable_id);
        mix_u64(&hash, boundary->sync_class);
        mix_bool(&hash, boundary->authority_required);
        mix_bool(&hash, boundary->source_from_intent_default);
        mix_bool(&hash, boundary->source_from_action);
        mix_bool(&hash, boundary->source_from_transfer);
        mix_bool(&hash, boundary->authority_from_zone);
        mix_bool(&hash, boundary->authority_from_action);
        mix_u64(&hash, boundary->authority_name_count);
        for (size_t j = 0; j < boundary->authority_name_count; j++)
            mix_text(&hash, boundary->authority_names[j]);
        mix_u64(&hash, boundary->required_ability_count);
        for (size_t j = 0; j < boundary->required_ability_count; j++)
            mix_text(&hash, boundary->required_abilities[j]);
        mix_bool(&hash, boundary->has_hir_routine_evidence);
        mix_bool(&hash, boundary->has_hir_cfg_evidence);
        mix_bool(&hash, boundary->has_rir_boundary_evidence);
        mix_bool(&hash, boundary->has_rir_authority_evidence);
        mix_bool(&hash, boundary->has_mir_pin_cleanup_evidence);
        mix_bool(&hash, boundary->has_rir_await_local_evidence);
        mix_bool(&hash, boundary->has_rir_movability_requirement_evidence);
        mix_bool(&hash, boundary->has_rir_deterministic_fork_join_evidence);
        mix_bool(&hash, boundary->has_rir_zone_pin_evidence);
        mix_bool(&hash, boundary->has_rir_live_view_capture_evidence);
        mix_bool(&hash, boundary->has_rir_raw_slot_capture_evidence);
        mix_bool(&hash, boundary->has_rir_raw_channel_capture_evidence);
        mix_bool(&hash, boundary->has_mir_value_capture_evidence);
        mix_text(&hash, boundary->hir_routine_evidence_name);
        mix_text(&hash, boundary->rir_boundary_evidence_scope);
        mix_text(&hash, boundary->rir_authority_evidence_name);
        mix_capture(&hash, &boundary->boundary_capture);
        mix_u64(&hash, boundary->execution_lane);
    }

    for (size_t i = 0; i < evidence_count; i++) {
        const AIREvidenceNode *evidence = air_evidence_node_at(air, i);
        if (evidence == NULL)
            return 0;
        mix_u64(&hash, air_evidence_node_kind(evidence));
        mix_u64(&hash, air_evidence_node_provider_kind(evidence));
        mix_u64(&hash, air_evidence_node_subject_kind(evidence));
        mix_u64(&hash, air_evidence_node_boundary_index_or(evidence, SIZE_MAX));
        mix_text(&hash, air_evidence_node_provider_name_or(evidence, NULL));
        mix_text(&hash, air_evidence_node_subject_name_or(evidence, NULL));
        mix_bool(&hash, air_evidence_node_has_boundary_shape(evidence));
        mix_u64(&hash,
                air_evidence_node_boundary_kind_or(evidence,
                                                   AIR_BOUNDARY_UNKNOWN));
        mix_text(&hash,
                 air_evidence_node_boundary_owner_name_or(evidence, NULL));
        mix_text(&hash,
                 air_evidence_node_boundary_source_name_or(evidence, NULL));
        mix_u64(&hash, air_evidence_node_fact_count(evidence));
        mix_u64(&hash, air_evidence_node_fallback_count(evidence));
    }

    for (size_t i = 0; i < propagation_requirement_count; i++) {
        const AIRPropagationRequirement *requirement =
            air_propagation_requirement_at(air, i);
        if (requirement == NULL)
            return 0;
        mix_u64(&hash, requirement->kind);
        mix_text(&hash, requirement->provider_name);
        mix_text(&hash, requirement->subject_name);
    }

    for (size_t i = 0; i < machine_layer_site_count; i++) {
        const AIRMachineLayerSite *site = air_machine_layer_site_at(air, i);
        if (site == NULL)
            return 0;
        mix_text(&hash, site->slot);
        mix_text(&hash, site->operation);
        mix_text(&hash, site->manifest_id);
        mix_text(&hash, site->physical_grant_id);
        mix_u64(&hash, site->physical_base);
        mix_u64(&hash, site->physical_size);
        mix_text(&hash, site->physical_mode);
        mix_text(&hash, site->runtime_operation);
        mix_text(&hash, site->routine);
        mix_bool(&hash, site->hardware_adequate);
        mix_bool(&hash, site->authority_required);
        mix_bool(&hash, site->live_lease_required);
    }

    return hash != 0 ? hash : UINT64_C(1);
}

bool
pgy_air_evidence_certificate_issue(AIRProgram *air, const char **error_out)
{
    uint64_t fingerprint;

    if (error_out != NULL)
        *error_out = NULL;
    if (air == NULL) {
        if (error_out != NULL)
            *error_out = "AIR evidence certificate: missing AIR program";
        return false;
    }
    air->verification_certificate_valid = false;
    air->verification_certificate_fingerprint = 0;
    if (!air_has_mir_input(air)
        || (air->mir_evidence_collection_started
            && (!air->mir_evidence_bound
                || air->mir_evidence_binding_fingerprint == 0))) {
        if (error_out != NULL)
            *error_out = "AIR evidence certificate: MIR evidence is missing";
        return false;
    }
    if (air_drift_count(air) != 0) {
        if (error_out != NULL)
            *error_out = "AIR evidence certificate: AIR drift is not discharged";
        return false;
    }
    fingerprint = pgy_air_evidence_certificate_fingerprint(air);
    if (fingerprint == 0) {
        if (error_out != NULL)
            *error_out = "AIR evidence certificate: evidence storage is incomplete";
        return false;
    }
    air->verification_certificate_fingerprint = fingerprint;
    air->verification_certificate_valid = true;
    return true;
}

bool
pgy_air_evidence_certificate_ready(const AIRProgram *air, const char **error_out)
{
    uint64_t current;

    if (error_out != NULL)
        *error_out = NULL;
    if (air == NULL) {
        if (error_out != NULL)
            *error_out = "AIR evidence certificate: missing AIR program";
        return false;
    }
    if (!air->verification_certificate_valid || !air_has_mir_input(air)
        || (air->mir_evidence_collection_started
            && (!air->mir_evidence_bound
                || air->mir_evidence_binding_fingerprint == 0))) {
        if (error_out != NULL)
            *error_out = "AIR evidence certificate: verified MIR evidence is missing";
        return false;
    }
    current = pgy_air_evidence_certificate_fingerprint(air);
    if (current == 0 || current != air->verification_certificate_fingerprint) {
        if (error_out != NULL)
            *error_out = "AIR evidence certificate: owner facts changed after verification";
        return false;
    }
    return true;
}
