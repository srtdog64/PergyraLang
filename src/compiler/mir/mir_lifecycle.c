#include "../mir.h"
#include "../rir/rir_intent_projection.h"
#include "mir_base_helpers.h"
#include "mir_decl_headers.h"
#include "mir_decl_header_authority.h"
#include "mir_decl_header_fields.h"
#include "mir_decl_header_refresh.h"
#include "mir_decl_header_zone_state.h"
#include "mir_decl_header_world_directive.h"
#include "mir_decl_header_world_state.h"
#include "mir_ability_ref.h"
#include "mir_signature_metadata.h"
#include "mir_source_local_types.h"
#include "mir_storage_type.h"
#include "mir_parallel_capture_facts.h"
#include "mir_region_escape_facts.h"
#include "mir_generic_method_specialization.h"
#include "mir_destructure_type_facts.h"
#include "mir_domain_topology.h"
#include "mir_domain_runtime.h"
#include "mir_branch_source_facts.h"
#include "mir_hir_fact_transfer.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../common/arena.h"
#include "../../parser/ast_api.h"
/* Keep independently retained, immutable semantic site facts alive with MIR.
 * A single block owns both the header and its exact uint32_t site array. */
bool
mir_capture_string_lifetime(MIRProgram *mir, const PgyStringLifetime *facts)
{
    if (mir == NULL || facts == NULL || mir->string_lifetime != NULL ||
        (facts->count != 0 && facts->sites == NULL) ||
        facts->count > (SIZE_MAX - sizeof(PgyStringLifetime)) / sizeof(uint32_t))
        return false;
    size_t bytes = facts->count * sizeof(uint32_t);
    PgyStringLifetime *copy = malloc(sizeof(*copy) + bytes);
    if (copy == NULL)
        return false;
    copy->count = facts->count;
    copy->sites = bytes != 0 ? (uint32_t *)(copy + 1) : NULL;
    if (bytes != 0)
        memcpy(copy->sites, facts->sites, bytes);
    mir->string_lifetime = copy;
    return true;
}

void
mir_destroy(MIRProgram *mir)
{
    bool decl_header_layout_matches;

    if (mir == NULL)
        return;
    rir_intent_receipt_destroy(mir->intent_receipt);
    decl_header_layout_matches =
        MIR_DECL_HEADER_STORAGE_LAYOUT_MATCHES_LOCAL();
    if (mir->routines != NULL) {
        for (size_t i = 0; i < mir->routine_count; i++) {
            MIRRoutine *routine = &mir->routines[i];
            if (routine->blocks != NULL) {
                for (size_t j = 0; j < routine->block_count; j++) {
                    free(routine->blocks[j].predecessors);
                    free(routine->blocks[j].source_statement_inventory.items);
                    free((void *)routine->blocks[j].source_local_defs);
                    free(routine->blocks[j].source_dom_tree_children);
                    if (routine->blocks[j].source_phi_nodes != NULL) {
                        for (size_t m = 0; m < routine->blocks[j].source_phi_node_count; m++)
                            free(routine->blocks[j].source_phi_nodes[m].incoming_predecessors);
                    }
                    free(routine->blocks[j].source_phi_nodes);
                    if (routine->blocks[j].instructions != NULL) {
                        for (size_t k = 0; k < routine->blocks[j].instruction_count; k++) {
                            free((void *)routine->blocks[j].instructions[k].result_name);
                            for (size_t m = 0; m < routine->blocks[j].instructions[k].use_count; m++)
                                free((void *)routine->blocks[j].instructions[k].uses[m]);
                            free((void *)routine->blocks[j].instructions[k].uses);
                            if (routine->blocks[j].instructions[k].phi_incomings != NULL) {
                                for (size_t m = 0; m < routine->blocks[j].instructions[k].phi_incoming_count; m++)
                                    free((void *)routine->blocks[j].instructions[k].phi_incomings[m].value_name);
                            }
                            free(routine->blocks[j].instructions[k].phi_incomings);
                            free((void *)routine->blocks[j].instructions[k]
                                     .destructure_binding_names);
                            free((void *)routine->blocks[j].instructions[k]
                                     .match_binding_type_names);
                            free(routine->blocks[j].instructions[k]
                                     .source_inline_text);
                            free(routine->blocks[j].instructions[k]
                                     .lifecycle_receiver_name);
                            free(routine->blocks[j].instructions[k]
                                     .lifecycle_op);
                            free(routine->blocks[j].instructions[k]
                                     .lifecycle_subject);
                        }
                    }
                    for (size_t k = 0; k < routine->blocks[j].renamed_local_count; k++)
                        free((void *)routine->blocks[j].renamed_locals[k]);
                    free((void *)routine->blocks[j].renamed_locals);
                    for (size_t k = 0; k < routine->blocks[j].ssa_entry_value_count; k++)
                        free((void *)routine->blocks[j].ssa_entry_values[k]);
                    free((void *)routine->blocks[j].ssa_entry_values);
                    for (size_t k = 0; k < routine->blocks[j].ssa_exit_value_count; k++)
                        free((void *)routine->blocks[j].ssa_exit_values[k]);
                    free((void *)routine->blocks[j].ssa_exit_values);
                    free((void *)routine->blocks[j].use_names);
                    free((void *)routine->blocks[j].def_names);
                    free((void *)routine->blocks[j].live_in_names);
                    free((void *)routine->blocks[j].live_out_names);
                    free(routine->blocks[j].ssa_entry_versions);
                    free(routine->blocks[j].ssa_exit_versions);
                    free(routine->blocks[j].instructions);
                }
            }
            if (routine->value_summaries != NULL) {
                for (size_t j = 0; j < routine->value_summary_count; j++)
                    free((void *)routine->value_summaries[j].name);
            }
            free(routine->value_summaries);
            if (routine->resource_flow_symbols != NULL) {
                for (size_t j = 0;
                     j < routine->resource_flow_symbol_count; j++)
                    free(routine->resource_flow_symbols[j].name);
            }
            free(routine->resource_flow_symbols);
            free(routine->function_param_flow_summaries);
            if (routine->intent_step_transitions != NULL) {
                for (size_t j = 0;
                     j < routine->intent_step_transition_count; j++) {
                    free(routine->intent_step_transitions[j].compensations);
                }
            }
            free(routine->intent_step_transitions);
            free(routine->intent_terminal_transitions);
            free(routine->loop_flow_summaries);
            free(routine->loop_flow_states);
            for (size_t k = 0; k < routine->iteration_type_fact_count; k++) {
                free(routine->iteration_type_facts[k].binding_type_name);
                free(routine->iteration_type_facts[k].iterable_type_name);
            }
            free(routine->iteration_type_facts);
            mir_free_destructure_type_facts(routine);
            mir_free_match_binding_type_facts(routine);
            mir_free_collection_ownership_facts(routine);
            mir_routine_signature_metadata_clear(routine);
            mir_routine_source_local_type_names_clear(routine);
            free(routine->blocks);
            pgy_arena_destroy(&routine->scratch);
        }
    }
    free(mir->externs);
    if (mir->decl_headers != NULL && decl_header_layout_matches) {
        for (size_t i = 0; i < mir->decl_header_count; i++) {
            if (mir->decl_headers[i].method_metadata != NULL) {
                for (size_t j = 0;
                     j < mir->decl_headers[i].method_metadata_count;
                     j++) {
                    MIRDeclMethod *method =
                        &mir->decl_headers[i].method_metadata[j];
                    mir_decl_method_metadata_clear(method);
                }
            }
            free(mir->decl_headers[i].type_alias_target_type_name);
            free(mir->decl_headers[i].role_subject_type_name);
            free(mir->decl_headers[i].option_abi_type_name);
            if (mir->decl_headers[i].event_param_names != NULL) {
                for (size_t j = 0;
                     j < mir->decl_headers[i].event_param_count; j++)
                    free(mir->decl_headers[i].event_param_names[j]);
            }
            if (mir->decl_headers[i].event_param_type_names != NULL) {
                for (size_t j = 0;
                     j < mir->decl_headers[i].event_param_count; j++)
                    free(mir->decl_headers[i].event_param_type_names[j]);
            }
            free(mir->decl_headers[i].event_param_names);
            free(mir->decl_headers[i].event_param_type_names);
            if (mir->decl_headers[i].generic_metadata != NULL) {
                for (size_t j = 0;
                     j < mir->decl_headers[i].generic_metadata_count;
                     j++) {
                    free(mir->decl_headers[i]
                             .generic_metadata[j]
                             .bound_type_name);
                    free(mir->decl_headers[i]
                             .generic_metadata[j]
                             .default_arg_type_name);
                }
            }
            free(mir->decl_headers[i].generic_metadata);
            free(mir->decl_headers[i].method_metadata);
            if (mir->decl_headers[i].role_impl_metadata != NULL) {
                for (size_t j = 0;
                     j < mir->decl_headers[i].role_impl_metadata_count;
                     j++) {
                    mir_ability_ref_clear(
                        &mir->decl_headers[i]
                             .role_impl_metadata[j]
                             .ability_ref);
                }
            }
            free(mir->decl_headers[i].role_impl_metadata);
            free(mir->decl_headers[i].role_include_metadata);
            mir_decl_header_free_fields(&mir->decl_headers[i]);
            mir_decl_header_free_authorities(&mir->decl_headers[i]);
            mir_decl_header_free_refreshes(&mir->decl_headers[i]);
            mir_decl_header_free_zone_states(&mir->decl_headers[i]);
            mir_decl_header_free_world_states(&mir->decl_headers[i]);
            mir_decl_header_free_world_directives(&mir->decl_headers[i]);
            for (size_t v = 0;
                 v < mir->decl_headers[i].variant_metadata_count; v++) {
                const MIRDeclEnumVariant *variant =
                    &mir->decl_headers[i].variant_metadata[v];
                if (variant->param_type_names != NULL) {
                    for (size_t p = 0; p < variant->param_count; p++)
                        free((void *)variant->param_type_names[p]);
                }
                free((void *)variant->param_type_names);
            }
            free(mir->decl_headers[i].variant_metadata);
        }
    }
    free(mir->decl_headers);
    mir_domain_topology_clear(mir);
    mir_domain_runtime_clear(mir);
    mir_parallel_capture_facts_clear(mir);
    mir_clear_region_escape_facts(mir);
    mir_generic_method_specializations_clear(mir);
    free(mir->types);
    free(mir->abilities);
    free(mir->roles);
    free(mir->parties);
    free(mir->rosters);
    free(mir->worlds);
    free(mir->relations);
    free(mir->effects);
    free(mir->zones);
    free(mir->events);
    free(mir->intents);
    free(mir->functions);
    free(mir->routines);
    mir_free_collection_effect_evidence(mir);
    free((void *)mir->string_lifetime);
    mir_storage_index_free(mir);
    free(mir);
}

void
mir_dump(const MIRProgram *mir, FILE *out)
{
    if (out == NULL)
        out = stdout;
    if (mir == NULL) {
        fprintf(out, "MIR: (null)\n");
        return;
    }

    fprintf(out,
            "MIR Program\n  routines: %zu\n  noncfg-fallbacks: total=%zu routines=%zu recorded=%s\n",
            mir->routine_count,
            mir->non_cfg_body_fallback_total,
            mir->non_cfg_body_fallback_routine_count,
            mir->has_non_cfg_body_fallback_inventory ? "yes" : "no");
    if (mir->routine_count > 0 && mir->routines == NULL) {
        fprintf(out, "  invalid: routine count without routine inventory\n");
        return;
    }
    for (size_t i = 0; i < mir->routine_count; i++) {
        const MIRRoutine *routine = &mir->routines[i];
    fprintf(out,
                "  routine[%02zu] %-8s %s blocks=%zu instructions=%zu cleanup-block=%s rollback-block=%s invalidation-block=%s phi=%zu renamed=%zu cleanup-edges=%zu uses=%zu live=%zu dce=%zu noncfg=%zu param-flow=%zu\n",
                i,
                mir_scope_kind_name(routine->kind),
                routine->name != NULL ? routine->name : "(anonymous)",
                routine->block_count,
                routine->instruction_count,
                routine->has_cleanup_block ? "yes" : "no",
                routine->has_rollback_block ? "yes" : "no",
                routine->has_invalidation_block ? "yes" : "no",
                routine->phi_inserted_count,
                routine->renamed_value_count,
                routine->cleanup_edge_count,
                routine->use_edge_count,
                routine->live_value_count,
                routine->dce_removed_count,
                routine->non_cfg_body_fallback_count,
                routine->function_param_flow_summary_count);
        if (routine->has_use_def_summary) {
            fprintf(out, "    values=%zu\n", routine->value_summary_count);
            if (routine->value_summary_count > 0
                && routine->value_summaries == NULL) {
                fprintf(out, "      invalid: value-summary count without value-summary inventory\n");
            } else {
                for (size_t j = 0; j < routine->value_summary_count; j++) {
                    const MIRValueSummary *summary = &routine->value_summaries[j];
                    fprintf(out,
                            "      value[%02zu] %s slot=%s def=b%zu:i%zu uses=%zu liveIn=%zu liveOut=%zu writes=%zu rewrite=%s xblock=%s phi=%s cleanup=%s\n",
                            j,
                            summary->name != NULL ? summary->name : "(anonymous)",
                            summary->slot_anchor != NULL ? summary->slot_anchor : "-",
                            summary->def_block,
                            summary->def_inst,
                            summary->use_count,
                            summary->live_in_block_count,
                            summary->live_out_block_count,
                            summary->ast_write_count,
                            summary->has_ast_reassignment ? "yes" : "no",
                            summary->crosses_block_boundary ? "yes" : "no",
                            summary->used_by_phi ? "yes" : "no",
                            summary->reaches_cleanup ? "yes" : "no");
                    if (summary->first_use_block != SIZE_MAX || summary->last_use_block != SIZE_MAX) {
                        fprintf(out,
                                "        use-range=%s%zu..%s%zu\n",
                                summary->first_use_block == SIZE_MAX ? "-" : "b",
                                summary->first_use_block == SIZE_MAX ? 0 : summary->first_use_block,
                                summary->last_use_block == SIZE_MAX ? "-" : "b",
                                summary->last_use_block == SIZE_MAX ? 0 : summary->last_use_block);
                    }
                }
            }
        }
        if (routine->block_count > 0 && routine->blocks == NULL) {
            fprintf(out, "    invalid: block count without block inventory\n");
            continue;
        }
        for (size_t j = 0; j < routine->block_count; j++) {
            const MIRBasicBlock *block = &routine->blocks[j];
            char *label = mir_strdup_fmt("_pgy_mir_bb_%s_%zu",
                                         routine->name != NULL ? routine->name : "(anonymous)",
                                         j);
            char *source_loc = NULL;
            char *source_id = NULL;
            if (label == NULL) {
                fprintf(out, "    invalid: block label allocation failed\n");
                continue;
            }
            if (mir_block_has_source_location(block)) {
                source_loc = mir_strdup_fmt("line %u:%u",
                                                mir_block_source_line(block),
                                                mir_block_source_column(block));
                source_id = mir_strdup_fmt("line-%u-col-%u",
                                               mir_block_source_line(block),
                                               mir_block_source_column(block));
                if (source_loc == NULL || source_id == NULL) {
                    fprintf(out, "    invalid: block source-location allocation failed\n");
                    free(source_loc);
                    free(source_id);
                    free(label);
                    continue;
                }
            }
            fprintf(out,
                    "    block[%02zu] label=%s reachable=%s cleanup=%s "
                    "source-hir=%zu source-ast=%s source-ast-id=%s preds=%zu succT=%s succF=%s cleanupSucc=%s instructions=%zu defs=%zu uses=%zu liveIn=%zu liveOut=%zu\n",
                    j,
                    label,
                    block->is_reachable ? "yes" : "no",
                    block->is_cleanup ? "yes" : "no",
                    (size_t)(block->source_hir_block_id),
                    source_loc != NULL ? source_loc : "<none>",
                    source_id != NULL ? source_id : "<none>",
                    block->predecessor_count,
                    block->has_succ_true ? "yes" : "no",
                    block->has_succ_false ? "yes" : "no",
                    block->has_cleanup_succ ? "yes" : "no",
                    block->instruction_count,
                    block->def_name_count,
                    block->use_name_count,
                    block->live_in_name_count,
                    block->live_out_name_count);
            if (block->has_rollback_succ || block->has_invalidation_succ) {
                fprintf(out,
                        "      exceptional rollback=%s invalidation=%s\n",
                        block->has_rollback_succ ? "yes" : "no",
                        block->has_invalidation_succ ? "yes" : "no");
            }
            if (block->ssa_entry_value_count > 0) {
                fprintf(out, "      entry:");
                for (size_t k = 0; k < block->ssa_entry_value_count; k++)
                    fprintf(out, " %s", block->ssa_entry_values[k]);
                fprintf(out, "\n");
            }
            if (block->renamed_local_count > 0) {
                fprintf(out, "      renamed:");
                for (size_t k = 0; k < block->renamed_local_count; k++)
                    fprintf(out, " %s", block->renamed_locals[k]);
                fprintf(out, "\n");
            }
            if (block->ssa_exit_value_count > 0) {
                fprintf(out, "      exit:");
                for (size_t k = 0; k < block->ssa_exit_value_count; k++)
                    fprintf(out, " %s", block->ssa_exit_values[k]);
                fprintf(out, "\n");
            }
            if (block->def_name_count > 0) {
                fprintf(out, "      defs:");
                for (size_t k = 0; k < block->def_name_count; k++)
                    fprintf(out, " %s", block->def_names[k]);
                fprintf(out, "\n");
            }
            if (block->use_name_count > 0) {
                fprintf(out, "      uses:");
                for (size_t k = 0; k < block->use_name_count; k++)
                    fprintf(out, " %s", block->use_names[k]);
                fprintf(out, "\n");
            }
            if (block->live_in_name_count > 0) {
                fprintf(out, "      live-in:");
                for (size_t k = 0; k < block->live_in_name_count; k++)
                    fprintf(out, " %s", block->live_in_names[k]);
                fprintf(out, "\n");
            }
            if (block->live_out_name_count > 0) {
                fprintf(out, "      live-out:");
                for (size_t k = 0; k < block->live_out_name_count; k++)
                    fprintf(out, " %s", block->live_out_names[k]);
                fprintf(out, "\n");
            }
            if (block->instruction_count > 0 && block->instructions == NULL) {
                fprintf(out, "      invalid: instruction count without instruction inventory\n");
                free(source_loc);
                free(source_id);
                free(label);
                continue;
            }
            for (size_t k = 0; k < block->instruction_count; k++) {
                const MIRInstruction *inst = &block->instructions[k];
                fprintf(out,
                        "      inst[%02zu] %-12s slot=%s name=%s result=%s arg0=%s arg1=%s",
                        k,
                        mir_inst_kind_name(inst->kind),
                        inst->slot_anchor != NULL ? inst->slot_anchor : "-",
                        inst->name != NULL ? inst->name : "-",
                        inst->result_name != NULL ? inst->result_name : "-",
                        inst->arg0 != NULL ? inst->arg0 : "-",
                        inst->arg1 != NULL ? inst->arg1 : "-");
                if (inst->phi_incoming_count > 0) {
                    fprintf(out, " incoming=");
                    for (size_t m = 0; m < inst->phi_incoming_count; m++) {
                        fprintf(out,
                                "%s%zu:%s",
                                m == 0 ? "" : ",",
                                inst->phi_incomings[m].predecessor_block,
                                inst->phi_incomings[m].value_name != NULL
                                    ? inst->phi_incomings[m].value_name
                                    : "-");
                    }
                }
                if (inst->use_count > 0) {
                    fprintf(out, " uses=");
                    for (size_t m = 0; m < inst->use_count; m++)
                        fprintf(out, "%s%s", m == 0 ? "" : ",", inst->uses[m]);
                }
                if (mir_instruction_has_source_location(inst)) {
                    ASTNodeType ast_type = (ASTNodeType)
                        mir_instruction_source_node_type_or(inst, AST_PROGRAM);
                    const char *inline_text =
                        mir_instruction_source_inline_text(inst);
                    fprintf(out, " ast=%s ast-type=%d line=%u",
                            mir_source_node_type_name(ast_type),
                            (int)ast_type,
                            mir_instruction_source_line(inst));
                    if (inline_text != NULL && inline_text[0] != '\0')
                        fprintf(out, " source=\"%s\"", inline_text);
                }
                if (inst->kind == MIR_INST_BRANCH)
                    fprintf(out, " branch-shape=%s",
                            mir_branch_shape_name(inst->branch_shape));
                if (inst->requires_source_branch_emit)
                    fprintf(out, " source-branch-emit");
                if (inst->requires_source_statement_emit)
                    fprintf(out, " source-stmt-emit");
                if (inst->requires_source_local_decl_emit)
                    fprintf(out, " source-local-decl-emit");
                if (inst->requires_channel_receive_statement_emit)
                    fprintf(out, " channel-recv-stmt-emit");
                if (inst->requires_select_receive_statement_emit)
                    fprintf(out, " select-recv-stmt-emit");
                if (inst->has_speculation_safety_fact) {
                    fprintf(out, " speculation=pure:%s,non-trapping:%s",
                        inst->speculation_is_pure ? "yes" : "no",
                        inst->speculation_is_non_trapping ? "yes" : "no");
                }
                fprintf(out, "\n");
            }
            free(source_loc);
            free(source_id);
            free(label);
        }
    }
}
