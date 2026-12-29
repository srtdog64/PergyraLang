#include "../mir.h"
#include "mir_program_fact_validate.h"

#include <string.h>

#include "../../common/string_compat.h"
#include "mir_base_helpers.h"
#include "mir_cfg_contract_validate.h"
#include "mir_fact_validate.h"
#include "mir_machine_layer.h"
#include "mir_domain_topology.h"
#include "mir_domain_runtime.h"
#include "mir_parallel_capture_facts.h"
#include "mir_region_escape_facts.h"
#include "mir_branch_source_facts.h"
#include "mir_generic_method_specialization.h"
#include "mir_intent_execution.h"
#include "mir_intent_events.h"
#include "../rir/rir_intent_projection.h"
#include "../../parser/ast_api.h"
#include "mir_validation.h"
#include "mir_hir_fact_transfer.h"
#include "mir_inout_member_copyout_owner.h"

static bool
mir_explicit_read_matches(const MIRRoutine *r, const MIRInstruction *inst,
                          const PgyIntentUsingFact *expected, size_t ordinal)
{
    const RIROp *op = inst->rir_op;
    const RIRScope *scope = r->rir_scope;
    if (!op || !scope || !expected || r->ast != scope->ast ||
        r->source_syntax_id != expected->intent_id ||
        !pgy_using_same(expected, &op->intent_read) ||
        op->intent_read_ordinal != ordinal ||
        scope->op_count > scope->op_capacity || !scope->ops) return false;
    const RIRFact *zone = rir_explicit_zone_for_read(scope, op);
    if (!inst->name || strcmp(inst->name, rir_op_kind_name(RIR_OP_READ)) ||
        inst->source_node_type != AST_INTENT_STEP) return false;
    if (!zone || inst->kind != MIR_INST_RESOURCE_OP || inst->ast != op->ast ||
        inst->source_stable_id != expected->step_id ||
        inst->binding_syntax_id != expected->participant_decl_id ||
        !inst->has_source_statement_stable_id ||
        inst->source_statement_stable_id != expected->step_id ||
        !inst->arg0 || strcmp(inst->arg0, zone->name) ||
        !inst->slot_anchor || strcmp(inst->slot_anchor, zone->slot_anchor) ||
        !inst->arg1 || !op->arg0 || strcmp(inst->arg1, op->arg0) ||
        !inst->abi_type_name || strcmp(inst->abi_type_name, zone->arg0)) return false;
    for (size_t i = 0; i < scope->op_count; ++i)
        if (op == &scope->ops[i]) return true;
    return false;
}

static bool
mir_read_markers_match(const MIRRoutine *r, const RIROp *op)
{
    size_t aliases = 0, targets = 0, detaches = 0;
    for (size_t j = 0; j < r->block_count; ++j) {
        const MIRBasicBlock *b = &r->blocks[j];
        for (size_t i = 0; i < b->instruction_count; ++i) {
            const MIRInstruction *inst = &b->instructions[i];
            if (inst->source_stable_id != op->intent_read.step_id || !inst->name)
                continue;
            if (inst->kind == MIR_INST_STMT && !strcmp(inst->name, "IntentZoneAlias"))
                ++aliases;
            else if (inst->kind == MIR_INST_STMT && !strcmp(inst->name, "IntentInvalidationTarget"))
                ++targets;
            else if (inst->kind == MIR_INST_CLEANUP_EDGE && inst->binding_syntax_id &&
                     !strcmp(inst->name, "DetachInvalidation"))
                ++detaches;
            else continue;
            bool cleanup = inst->kind == MIR_INST_CLEANUP_EDGE;
            if (j != (cleanup ? r->invalidation_block : r->entry_block) ||
                inst->binding_syntax_id != op->intent_read.participant_decl_id ||
                inst->ast != op->ast || !inst->arg0 || strcmp(inst->arg0, op->subject) ||
                !inst->arg1 || strcmp(inst->arg1, op->arg0) || !inst->slot_anchor ||
                strcmp(inst->slot_anchor, cleanup ? op->slot_anchor : op->arg0)) return false;
        }
    }
    return aliases == 1 && targets == 1 && detaches == 1;
}

/* Statement population may place entry-block carriers in a different order
 * from the CFG. Match each exact event once; ordinal belongs to RIR. */
static bool
mir_intent_projection_matches(const MIRRoutine *r, const PgyIntentUsingFact *rows,
                              size_t count, const ASTNode *source, size_t *matched)
{
    if (!r->rir_scope || r->rir_scope->program_root != source ||
        r->block_count > r->block_capacity || !r->blocks ||
        r->entry_block >= r->block_count) return false;
    size_t actual = 0, ordinal = 0;
    for (size_t j = 0; j < r->block_count; ++j) {
        const MIRBasicBlock *block = &r->blocks[j];
        if (block->instruction_count > block->instruction_capacity ||
            (block->instruction_count && !block->instructions)) return false;
        for (size_t k = 0; k < block->instruction_count; ++k) {
            const RIROp *op = block->instructions[k].rir_op;
            if (op && op->intent_read.kind != PGY_USING_NONE) {
                if (j != r->entry_block) return false;
                ++actual;
            }
        }
    }
    const MIRBasicBlock *entry = &r->blocks[r->entry_block];
    for (size_t i = 0; i < count; ++i) {
        const PgyIntentUsingFact *row = &rows[i];
        if (row->intent_id != r->source_syntax_id ||
            row->kind != PGY_USING_EXPLICIT_ZONE_READ) continue;
        size_t hits = 0;
        for (size_t k = 0; k < entry->instruction_count; ++k) {
            const MIRInstruction *inst = &entry->instructions[k];
            if (!inst->rir_op || inst->rir_op->intent_read.step_id != row->step_id)
                continue;
            if (++hits != 1 || !mir_explicit_read_matches(r, inst, row, ordinal) ||
                !mir_read_markers_match(r, inst->rir_op))
                return false;
        }
        if (hits != 1) return false;
        ++ordinal;
    }
    *matched += ordinal;
    const RIRScope *scope = r->rir_scope;
    if (scope->op_count > scope->op_capacity || (scope->op_count && !scope->ops))
        return false;
    size_t issued = 0;
    for (size_t i = 0; i < scope->op_count; ++i) {
        const RIROp *op = &scope->ops[i];
        if (op->intent_read.kind != PGY_USING_NONE &&
            op->intent_read_ordinal != issued++) return false;
    }
    return ordinal == actual && issued == actual;
}

/* Match the participant cleanup ledger separately from the per-step
 * invalidation markers. Both occupy the same invalidation block. */
static bool
mir_zone_cleanups_match(const MIRRoutine *r, const RIRIntentCleanup *rows,
                        size_t n, size_t *matched)
{
    size_t next = 0;
    while (next < n && rows[next].intent_id != r->source_syntax_id) ++next;
    if (next == n) return true;
    if (!r->has_invalidation_block || r->invalidation_block >= r->block_count)
        return false;
    for (size_t j = 0; j < r->block_count; ++j) {
        const MIRBasicBlock *b = &r->blocks[j];
        for (size_t i = 0; i < b->instruction_count; ++i) {
            const MIRInstruction *inst = &b->instructions[i];
            if (inst->kind != MIR_INST_CLEANUP_EDGE ||
                inst->source_node_type != AST_INTENT_INVOLVES) continue;
            if (j != r->invalidation_block || !b->is_cleanup || next >= n ||
                rows[next].intent_id != r->source_syntax_id) return false;
            const RIRIntentCleanup *target = &rows[next++];
            const char *alias = ast_intent_involves_alias(target->participant);
            if (!target->zone_id || !alias || inst->ast != target->participant ||
                inst->source_stable_id != target->participant_id ||
                inst->binding_syntax_id != target->participant_id ||
                !inst->name || strcmp(inst->name, "DetachInvalidation") ||
                !inst->arg0 || strcmp(inst->arg0, alias) || !inst->slot_anchor ||
                strcmp(inst->slot_anchor, alias) || !inst->arg1 ||
                strcmp(inst->arg1, rir_resource_kind_name(RIR_RESOURCE_ZONE_HANDLE)))
                return false;
            ++*matched;
        }
    }
    return next == n || rows[next].intent_id != r->source_syntax_id;
}

bool
mir_intent_events_current(const MIRProgram *mir)
{
    if (!mir || mir->routine_count > mir->routine_capacity ||
        (mir->routine_count && !mir->routines)) return false;
    const ASTNode *source = mir->collection_effect_source_program;
    const PgyUsingSnapshot *receipt = rir_intent_snapshot(mir->intent_receipt);
    if (receipt && (!source || !pgy_using_current(receipt, source))) return false;
    size_t n = 0, matched = 0, expected = 0;
    size_t cleanups = 0, seen = 0;
    const RIRIntentCleanup *targets = rir_intent_cleanups(mir->intent_receipt, &cleanups);
    const PgyIntentUsingFact *rows = pgy_using_rows(receipt, &n);
    for (size_t i = 0; i < n; ++i)
        if (rows[i].kind == PGY_USING_EXPLICIT_ZONE_READ) ++expected;
    for (size_t i = 0; i < mir->routine_count; ++i) {
        const MIRRoutine *r = &mir->routines[i];
        if (r->kind != MIR_SCOPE_INTENT) continue;
        if (!receipt) {
            if (source) return false;
            continue;
        }
        for (size_t j = 0; j < i; ++j)
            if (mir->routines[j].kind == MIR_SCOPE_INTENT &&
                mir->routines[j].source_syntax_id == r->source_syntax_id) return false;
        if (!mir_intent_projection_matches(r, rows, n, source, &matched)) return false;
        if (!mir_zone_cleanups_match(r, targets, cleanups, &seen)) return false;
    }
    return matched == expected && seen == cleanups;
}

bool
mir_validate_with_receipt(
    const MIRProgram *mir,
    MIRCollectionEffectEvidenceReceipt *receipt_out,
    char **error_message)
{
    MIRRoutineInventory inventory;
    MIRCollectionEffectEvidenceReceipt collection_effect_receipt = {0};
    if (error_message != NULL)
        *error_message = NULL;
    if (receipt_out != NULL)
        memset(receipt_out, 0, sizeof(*receipt_out));
    if (mir == NULL) {
        if (error_message != NULL)
            *error_message = pergyra_strdup("MIR program is null");
        return false;
    }

    if (!mir_validate_decl_header_metadata(mir, error_message))
        return false;
    if ((mir->relation_count != 0 || mir->effect_count != 0
         || mir->zone_count != 0)
        && !mir_domain_topology_validate(mir, error_message)) {
        return false;
    }
    if ((mir->relation_count != 0 || mir->effect_count != 0
         || mir->zone_count != 0)
        && !mir->has_domain_runtime_facts) {
        if (error_message != NULL)
            *error_message = pergyra_strdup(
                "MIR is missing DIR-owned domain runtime assignments");
        return false;
    }
    if (!mir_domain_runtime_validate(mir, error_message))
        return false;
    if (!mir_validate_program_inventory_shape(mir, error_message))
        return false;
    mir_routine_inventory_from_program(mir, &inventory);
    for (size_t i = 0; i < inventory.count; i++)
        if (!mir_validate_non_cfg_fallback_state(
                mir_routine_inventory_get(&inventory, i), error_message))
            return false;
    if (!mir_validate_non_cfg_fallback_inventory(mir, error_message))
        return false;
    if (!mir_validate_receiver_carriage_facts(mir, error_message))
        return false;
    if (!mir_validate_inventory_surface_usage(mir, error_message))
        return false;
    if (!mir_validate_parallel_capture_facts(mir, error_message))
        return false;
    if (!mir_validate_region_escape_facts(mir, error_message))
        return false;
    if (!mir_generic_method_specializations_validate(mir, error_message))
        return false;
    if (!mir_validate_collection_effect_evidence_and_issue(
            mir, &collection_effect_receipt, error_message))
        return false;

    {
        size_t resource_flow_symbol_total = 0;
        size_t function_param_flow_summary_total = 0;
        size_t loop_flow_summary_total = 0;
        size_t collection_ownership_fact_total = 0;
        for (size_t i = 0; i < inventory.count; i++) {
            const MIRRoutine *routine =
                mir_routine_inventory_get(&inventory, i);
            if (routine != NULL) {
                resource_flow_symbol_total +=
                    routine->resource_flow_symbol_count;
                function_param_flow_summary_total +=
                    routine->function_param_flow_summary_count;
                loop_flow_summary_total += routine->loop_flow_summary_count;
                collection_ownership_fact_total +=
                    routine->collection_ownership_fact_count;
            }
        }
        if (mir->has_resource_flow_facts
            != (resource_flow_symbol_total > 0)) {
            if (error_message != NULL)
                *error_message = pergyra_strdup(
                    "MIR ResourceFlowUniverse flag does not match carried rows");
            return false;
        }
        if (mir->has_function_param_flow_facts
            != (function_param_flow_summary_total > 0)) {
            if (error_message != NULL)
                *error_message = pergyra_strdup(
                    "MIR function parameter flow summary flag does not match carried rows");
            return false;
        }
        if (mir->has_loop_flow_facts != (loop_flow_summary_total > 0)) {
            if (error_message != NULL)
                *error_message = pergyra_strdup(
                    "MIR LoopFlowSummary flag does not match carried rows");
            return false;
        }
        if (mir->has_collection_ownership_facts
            != (collection_ownership_fact_total > 0)) {
            if (error_message != NULL)
                *error_message = pergyra_strdup(
                    "MIR collection ownership flag does not match carried rows");
            return false;
        }
    }
    for (size_t i = 0; i < inventory.count; i++) {
        const MIRRoutine *routine = mir_routine_inventory_get(&inventory, i);
        if (routine == NULL) {
            if (error_message != NULL) {
                *error_message = mir_strdup_fmt(
                    "MIR program routine inventory row[%zu] is invalid", i);
            }
            return false;
        }

        if (!mir_validate_resource_flow_symbols(routine, error_message))
            return false;
        if (!mir_validate_function_param_flow_summaries(routine,
                                                        error_message))
            return false;
        if (!mir_validate_loop_flow_facts(routine, error_message))
            return false;
        if (!mir_validate_collection_ownership_facts(
                routine, error_message))
            return false;
        if (!mir_validate_collection_ownership_transitions_with_receipt(
                routine, &collection_effect_receipt, error_message))
            return false;
        if (!mir_validate_inout_member_copyouts(routine, error_message))
            return false;
        if (!mir_validate_intent_execution_plan(routine, error_message))
            return false;
        if (!mir_validate_cfg_contract_state(routine, false, true, true,
                                             error_message)) {
            return false;
        }

        if (routine->block_count > 0 && !routine->has_liveness) {
            if (error_message != NULL) {
                *error_message = mir_strdup_fmt(
                    "MIR routine '%s' is missing liveness information",
                    routine->name != NULL ? routine->name : "(anonymous)");
            }
            return false;
        }
        if (routine->block_count > 0 && !routine->has_use_def_summary) {
            if (error_message != NULL) {
                *error_message = mir_strdup_fmt(
                    "MIR routine '%s' is missing use-def summary",
                    routine->name != NULL ? routine->name : "(anonymous)");
            }
            return false;
        }
        if (routine->block_count > 0 && !routine->has_dce) {
            if (error_message != NULL) {
                *error_message = mir_strdup_fmt(
                    "MIR routine '%s' is missing DCE pass state",
                    routine->name != NULL ? routine->name : "(anonymous)");
            }
            return false;
        }

        for (size_t j = 0; j < routine->value_summary_count; j++) {
            const MIRValueSummary *summary = &routine->value_summaries[j];
            if (summary->slot_anchor == NULL) {
                if (error_message != NULL) {
                    *error_message = mir_strdup_fmt(
                        "MIR routine '%s' value summary '%s' is missing slot anchor",
                        routine->name != NULL ? routine->name : "(anonymous)",
                        summary->name != NULL ? summary->name : "(anonymous)");
                }
                return false;
            }
        }

        if (!mir_validate_routine_emission_facts(routine, error_message))
            return false;

        for (size_t j = 0; j < routine->block_count; j++) {
            const MIRBasicBlock *block = &routine->blocks[j];

            if (j == routine->entry_block && block->predecessor_count > 0) {
                if (error_message != NULL) {
                    *error_message = mir_strdup_fmt(
                        "MIR routine '%s' entry block[%zu] has %zu predecessors (expected 0)",
                        routine->name != NULL ? routine->name : "(anonymous)",
                        j,
                        block->predecessor_count);
                }
                return false;
            }

            if (!mir_validate_block_liveness_sets(routine, block, j,
                                                  error_message)) {
                return false;
            }
            for (size_t k = 0; k < block->instruction_count; k++) {
                const MIRInstruction *inst = &block->instructions[k];
                if (inst->kind == MIR_INST_PHI
                    && inst->phi_incoming_count != block->predecessor_count) {
                    if (error_message != NULL) {
                        *error_message = mir_strdup_fmt(
                            "MIR routine '%s' block[%zu] phi has %zu incoming edges but %zu predecessors",
                            routine->name != NULL ? routine->name : "(anonymous)",
                            j,
                            inst->phi_incoming_count,
                            block->predecessor_count);
                    }
                    return false;
                }
                if (inst->kind == MIR_INST_RESOURCE_OP && inst->rir_op == NULL) {
                    if (error_message != NULL) {
                        *error_message = mir_strdup_fmt(
                            "MIR routine '%s' block[%zu] instruction[%zu] RESOURCE_OP has null rir_op",
                            routine->name != NULL ? routine->name : "(anonymous)",
                            j,
                            k);
                    }
                    return false;
                }
                /* A machine fact belongs to the instruction lowered from a
                 * RIR contact op, and only to it: MIR attaches it from that
                 * op's identity, never to the statement around the call. */
                if ((inst->machine_layer_fact_present
                     || inst->machine_layer_fact_required
                     || rir_machine_contact_kind_is_present(
                            inst->machine_contact_kind))
                    && (inst->rir_op == NULL
                        || !rir_machine_contact_kind_is_present(
                               inst->rir_op->machine_contact_kind))) {
                    if (error_message != NULL) {
                        *error_message = mir_strdup_fmt(
                            "MIR routine '%s' block[%zu] instruction[%zu] carries a machine-layer fact without a machine contact op",
                            routine->name != NULL ? routine->name : "(anonymous)",
                            j,
                            k);
                    }
                    return false;
                }
                if (inst->machine_layer_fact_required
                    || (inst->rir_op != NULL
                        && rir_machine_contact_kind_is_present(
                               inst->rir_op->machine_contact_kind))) {
                    if (!mir_machine_layer_fact_is_valid(inst)
                        || (inst->rir_op != NULL
                            && rir_machine_contact_kind_is_present(
                                   inst->rir_op->machine_contact_kind)
                            && inst->machine_contact_kind
                                   != inst->rir_op->machine_contact_kind)) {
                        if (error_message != NULL) {
                            *error_message = mir_strdup_fmt(
                                "MIR routine '%s' block[%zu] instruction[%zu] is missing valid machine-layer fact",
                                routine->name != NULL ? routine->name : "(anonymous)",
                                j,
                                k);
                        }
                        return false;
                    }
                }
                if ((inst->kind == MIR_INST_RESOURCE_OP
                     || (inst->kind == MIR_INST_CLEANUP_EDGE && inst->rir_op != NULL))
                    && inst->slot_anchor == NULL) {
                    if (error_message != NULL) {
                        *error_message = mir_strdup_fmt(
                            "MIR routine '%s' block[%zu] instruction[%zu] is missing slot anchor",
                            routine->name != NULL ? routine->name : "(anonymous)",
                            j,
                            k);
                    }
                    return false;
                }
                if (inst->rir_op != NULL
                    && inst->slot_anchor != NULL
                    && inst->rir_op->slot_anchor != NULL
                    && strcmp(inst->slot_anchor, inst->rir_op->slot_anchor) != 0) {
                    if (error_message != NULL) {
                        *error_message = mir_strdup_fmt(
                            "MIR routine '%s' block[%zu] instruction[%zu] slot anchor '%s' diverges from RIR '%s'",
                            routine->name != NULL ? routine->name : "(anonymous)",
                            j,
                            k,
                            inst->slot_anchor,
                            inst->rir_op->slot_anchor);
                    }
                    return false;
                }
            }
            if (!mir_validate_instruction_uses(routine, block, j, error_message))
                return false;
        }
    }

    if (!mir_intent_events_current(mir)) {
        if (error_message) *error_message = pergyra_strdup("MIR intent read identity mismatch");
        return false;
    }
    if (!mir_validate_intent_execution_program(mir, error_message))
        return false;

    if (receipt_out != NULL)
        *receipt_out = collection_effect_receipt;
    return true;
}

bool
mir_validate(const MIRProgram *mir, char **error_message)
{
    return mir_validate_with_receipt(mir, NULL, error_message);
}
