#include "mir.h"

#include <stddef.h>
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

#include "../common/string_compat.h"
#include "../common/arena.h"
#include "../runtime/pgy_abi_spec.h"
#include "../parser/ast_api.h"
#include "../semantic/semantic.h"
#include "hir/hir_nominal_layer_capacity.h"
#include "mir/mir_hir_block_projection.h"
#include "mir/mir_lower_population.h"
#include "mir/mir_lower_declaration_inventory.h"
#include "mir/mir_loop_collection_cleanup.h"
#include "mir/mir_value_release.h"
#include "mir/mir_inout_member_copyout_owner.h"
#include "mir/mir_program_fact_validate.h"
#include "mir/mir_resource_runtime_population.h"
#include "mir/mir_parallel_capture_facts.h"
#include "mir/mir_region_escape_facts.h"
#include "mir/mir_string_result.h"
#include "mir/mir_generic_method_specialization.h"
#include "mir/mir_public_surface.h"
#include "mir/mir_signature_metadata.h"
#include "dir.h"
#include "mir/mir_source_local_types.h"
#include "mir/mir_destructure_type_facts.h"
#include "mir/mir_domain_topology.h"
#include "mir/mir_domain_runtime.h"
#include "mir/mir_branch_source_facts.h"
#include "mir/mir_speculation_facts.h"

#include "mir/mir_base_helpers.h"
#include "mir/mir_cleanup.h"
#include "mir/mir_intent.h"
#include "rir/rir_intent_projection.h"
#include "mir/mir_hir_fact_transfer.h"
#include "mir/mir_surface_usage.h"
#include "mir/mir_stmt_population.h"
#include "mir/mir_timing.h"
#include "mir/mir_validation.h"

#include "mir/mir_ssa_rename.h"

#include "mir/mir_liveness_dce.h"
#include "mir/mir_dce.h"

#include "mir/mir_fact_validate.h"

#include "mir/mir_decl_headers.h"
#include "mir/mir_cfg_contract_validate.h"
#include "mir/mir_abi_layout.h"
#include "mir/mir_nominal_abi_layout.h"

static bool
mir_routine_known(const MIRProgram *mir, uint32_t function_syntax_id)
{
    for (size_t r = 0; r < mir->routine_count; r++)
        if (mir->routines[r].source_syntax_id == function_syntax_id)
            return true;
    return false;
}

/* MIR JSON publishes the call hand-off ledger per routine, so a row whose
 * routine MIR does not hold would be dropped unseen: fail closed instead. */
static bool
mir_call_handoff_ledger_routines_known(const MIRProgram *mir,
    char **error_message)
{
    const PgyCallHandoffLedger *ledger = mir->call_handoff_ledger;
    bool known = ledger != NULL;
    for (size_t i = 0; known && i < ledger->class_count; i++)
        known = mir_routine_known(mir, ledger->classes[i].function_syntax_id);
    for (size_t i = 0; known && i < ledger->action_count; i++)
        known = mir_routine_known(mir, ledger->actions[i].function_syntax_id);
    for (size_t i = 0; known && i < ledger->clone_count; i++)
        known = mir_routine_known(mir, ledger->clones[i].function_syntax_id);
    for (size_t i = 0; known && i < ledger->incomplete_count; i++)
        known = mir_routine_known(mir,
            ledger->incomplete_function_syntax_ids[i]);
    if (!known && error_message != NULL && *error_message == NULL)
        *error_message = pergyra_strdup(
            "Call hand-off ledger row references an unknown MIR routine");
    return known;
}

MIRProgram *
mir_lower(const MIRLowerRequest *request, char **error_message)
{
    const char *debug_mir_lower;
    const HIRProgram *hir;
    const DIRProgram *dir;
    const RIRProgram *rir;
    const SemanticResult *semantic;
    MIRProgram *mir;
    if (error_message != NULL)
        *error_message = NULL;
    if (request == NULL
        || request->protocol_id == NULL
        || strcmp(request->protocol_id, PGY_MIR_LOWER_PROTOCOL_ID) != 0
        || request->protocol_version != PGY_MIR_LOWER_PROTOCOL_VERSION) {
        if (error_message != NULL)
            *error_message = pergyra_strdup(
                "MIR lowering request has an unsupported protocol id/version");
        return NULL;
    }
    if (!MIR_DECL_HEADER_STORAGE_LAYOUT_MATCHES_LOCAL()) {
        if (error_message != NULL)
            *error_message = pergyra_strdup(
                "MIR declaration header storage layout mismatch");
        return NULL;
    }
    hir = request->hir;
    dir = request->dir;
    rir = request->rir;
    semantic = request->semantic;
    if (hir == NULL || semantic == NULL) {
        if (error_message != NULL)
            *error_message = pergyra_strdup(
                "MIR lowering requires HIR and semantic facts");
        return NULL;
    }
    /* HIR owns the CFG consumed below.  Revalidate that owner at the MIR
     * boundary so a detached block store fails closed before projection. */
    if (!hir_validate(hir, error_message))
        return NULL;
    if (!hir_nominal_layer_capacity_current(hir, semantic, error_message))
        return NULL;
    if (!hir_collection_effect_snapshot_current(semantic, hir, error_message))
        return NULL;
    if (!mir_validate_function_flow_hir_projection(hir, semantic, error_message))
        return NULL;
    if (!semantic_callable_occurrence_snapshot_current(semantic)) {
        if (error_message != NULL)
            *error_message=pergyra_strdup("missing or invalid callable occurrence snapshot");
        return NULL;
    }
    if ((hir->relation_count != 0 || hir->effect_count != 0
         || hir->zone_count != 0)
        && dir == NULL) {
        if (error_message != NULL)
            *error_message = pergyra_strdup(
                "MIR domain lowering requires DIR-owned topology facts");
        return NULL;
    }
    if (dir != NULL
        && !dir_source_program_current(dir, semantic->annotated_ast)) {
        if (error_message != NULL)
            *error_message = pergyra_strdup(
                "MIR lowering received DIR facts from a different source program");
        return NULL;
    }
    if (rir != NULL && (rir->program_root == NULL ||
                       rir->program_root != semantic->annotated_ast)) {
        if (error_message != NULL)
            *error_message = pergyra_strdup(
                "MIR lowering received RIR facts from a different source program");
        return NULL;
    }

    if (!rir_intent_projection_current(rir, hir, dir, semantic)) {
        if (error_message) *error_message = pergyra_strdup("MIR intent event mismatch");
        return NULL;
    }

    debug_mir_lower = getenv("PGY_DEBUG_MIR_LOWER");

    mir_abi_table_init();

    mir = calloc(1, sizeof(MIRProgram));
    if (mir == NULL) {
        if (error_message != NULL)
            *error_message = pergyra_strdup("out of memory");
        return NULL;
    }
    if (hir->intent_count) {
        mir->intent_receipt = rir_intent_receipt_create(rir, hir, dir);
        if (!mir->intent_receipt) {
            if (error_message) *error_message = pergyra_strdup("MIR intent receipt missing");
            mir_destroy(mir);
            return NULL;
        }
    }
    mir->has_function_param_flow_facts = hir->has_function_param_flow_facts;
    mir->has_resource_flow_facts = hir->has_resource_flow_facts;
    mir->has_collection_ownership_facts =
        hir->has_collection_ownership_facts;
    mir->has_loop_flow_facts = hir->has_loop_flow_facts;
    if (!mir_capture_collection_effect_evidence(mir, semantic, error_message)) {
        mir_destroy(mir);
        return NULL;
    }
    if (!mir_import_parallel_capture_facts(mir, semantic, error_message)) {
        mir_destroy(mir);
        return NULL;
    }
    mir->call_handoff_ledger = &semantic->call_handoff_ledger;
    if (!mir_capture_string_lifetime(mir, &semantic->string_lifetime)) {
        if (error_message != NULL)
            *error_message = pergyra_strdup("MIR could not retain String lifetime facts");
        mir_destroy(mir);
        return NULL;
    }

    if (!mir_lower_declaration_inventory(mir, hir, dir, error_message)) {
        mir_destroy(mir);
        return NULL;
    }

    HIRRoutineInventory hir_inventory;
    hir_routine_inventory_from_program(hir, &hir_inventory);
    for (size_t i = 0; i < hir_inventory.count; i++) {
        const HIRRoutine *hir_routine =
            hir_routine_inventory_get(&hir_inventory, i);
        MIRRoutine routine;
        const HIRBasicBlock *cfg_blocks_before = NULL;
        size_t cfg_block_count_before = 0;
        if (hir_routine == NULL) {
            if (error_message != NULL)
                *error_message =
                    pergyra_strdup("invalid HIR routine inventory");
            mir_destroy(mir);
            return NULL;
        }
        memset(&routine, 0, sizeof(routine));
        pgy_arena_init_named(&routine.scratch, 0, "mir-routine-scratch");
        routine.program = mir;
        routine.id = mir->routine_count;
        routine.kind = mir_scope_kind_from_hir(hir_routine);
        routine.name = hir_routine->name;
        routine.ast = hir_routine->ast;
        routine.is_action_like = hir_routine->is_action_like;
        routine.hir_routine = hir_routine;
        routine.source_syntax_id = hir_routine->source_syntax_id;
        {
            double t0 = mir_timing_now();
            routine.rir_scope = rir_scope_for_hir_routine(rir, hir_routine);
            mir_timing_add(MIR_TIMING_RIR_MATCH, mir_timing_now() - t0);
        }
        if (rir != NULL && routine.rir_scope == NULL) {
            if (error_message != NULL)
                *error_message = pergyra_strdup(
                    "MIR lowering has no unique original RIR scope for HIR routine");
            pgy_arena_destroy(&routine.scratch);
            mir_destroy(mir);
            return NULL;
        }
        routine.owner_name = hir_routine->owner_name;
        routine.owner_ast_type = hir_routine->owner_ast_type;
        if (!mir_routine_receiver_carriage_capture(mir, &routine, error_message)) {
            pgy_arena_destroy(&routine.scratch);
            mir_destroy(mir);
            return NULL;
        }
        if (routine.ast != NULL && routine.ast->type == AST_FUNC_DECL) {
            routine.generic_param_count = ast_generic_param_count(
                ast_declaration_generic_params(routine.ast));
            routine.params =
                ast_func_params(routine.ast, &routine.param_count);
            routine.return_type = ast_func_return_type(routine.ast);
            routine.within_zone = ast_func_within_zone(routine.ast);
            routine.has_signature = true;
            double t_sig = mir_timing_now();
            bool sig_ok = mir_routine_signature_metadata_capture(mir, &routine);
            mir_timing_add(MIR_TIMING_SIGNATURE, mir_timing_now() - t_sig);
            if (!sig_ok) {
                mir_routine_signature_metadata_clear(&routine);
                pgy_arena_destroy(&routine.scratch);
                if (error_message != NULL)
                    *error_message = pergyra_strdup(
                        "source-local type fact capture failed");
                mir_destroy(mir);
                return NULL;
            }
            if (!mir_copy_iteration_type_facts(&routine, hir_routine,
                                               error_message)) {
                mir_routine_signature_metadata_clear(&routine);
                mir_free_iteration_type_facts(&routine);
                pgy_arena_destroy(&routine.scratch);
                mir_destroy(mir);
                return NULL;
            }
            if (!mir_copy_destructure_type_facts(&routine, hir_routine,
                                                 error_message)) {
                mir_routine_signature_metadata_clear(&routine);
                mir_free_iteration_type_facts(&routine);
                pgy_arena_destroy(&routine.scratch);
                mir_destroy(mir);
                return NULL;
            }
            if (!mir_copy_match_binding_type_facts(
                    &routine, hir_routine, error_message)) {
                mir_routine_signature_metadata_clear(&routine);
                mir_free_iteration_type_facts(&routine);
                mir_free_destructure_type_facts(&routine);
                pgy_arena_destroy(&routine.scratch);
                mir_destroy(mir);
                return NULL;
            }
            /* Source-local call receipts consume the sealed collection fact;
             * copy that owner before deriving local initializer metadata. */
            if (!mir_copy_collection_ownership_facts(
                    &routine, hir_routine, error_message)) {
                mir_routine_source_local_type_names_clear(&routine);
                mir_routine_signature_metadata_clear(&routine);
                mir_free_iteration_type_facts(&routine);
                mir_free_destructure_type_facts(&routine);
                mir_free_match_binding_type_facts(&routine);
                mir_free_collection_ownership_facts(&routine);
                pgy_arena_destroy(&routine.scratch);
                mir_destroy(mir);
                return NULL;
            }
            double t_loc = mir_timing_now();
            bool loc_ok = mir_routine_source_local_type_names_capture_with_receipts(mir, &routine, semantic);
            mir_timing_add(MIR_TIMING_SOURCE_LOCAL_TYPES,
                           mir_timing_now() - t_loc);
            if (!loc_ok) {
                mir_routine_source_local_type_names_clear(&routine);
                mir_free_iteration_type_facts(&routine);
                mir_free_destructure_type_facts(&routine);
                mir_free_match_binding_type_facts(&routine);
                mir_free_collection_ownership_facts(&routine);
                mir_routine_signature_metadata_clear(&routine);
                pgy_arena_destroy(&routine.scratch);
                if (error_message != NULL)
                    *error_message = pergyra_strdup(
                        "missing or invalid source-local type fact");
                mir_destroy(mir);
                return NULL;
            }
        } else if (hir_routine->destructure_type_fact_count != 0) {
            if (error_message != NULL)
                *error_message = pergyra_strdup(
                    "MIR destructure facts require a function or method body");
            pgy_arena_destroy(&routine.scratch);
            mir_destroy(mir);
            return NULL;
        } else if (routine.kind == MIR_SCOPE_INTENT) {
            if (!mir_intent_capture_signature(&routine, dir, error_message)) {
                mir_routine_signature_metadata_clear(&routine);
                pgy_arena_destroy(&routine.scratch);
                mir_destroy(mir);
                return NULL;
            }
        }
        if (!mir_copy_resource_flow_symbols(
                &routine, hir_routine, error_message)) {
            mir_routine_signature_metadata_clear(&routine);
            mir_routine_source_local_type_names_clear(&routine);
            mir_free_iteration_type_facts(&routine);
            mir_free_destructure_type_facts(&routine);
            mir_free_match_binding_type_facts(&routine);
            mir_free_collection_ownership_facts(&routine);
            pgy_arena_destroy(&routine.scratch);
            mir_free_resource_flow_symbols(&routine);
            mir_destroy(mir);
            return NULL;
        }
        if (!mir_copy_function_param_flow_summaries(
                &routine, hir_routine, error_message)) {
            mir_routine_signature_metadata_clear(&routine);
            mir_routine_source_local_type_names_clear(&routine);
            mir_free_iteration_type_facts(&routine);
            mir_free_destructure_type_facts(&routine);
            mir_free_match_binding_type_facts(&routine);
            mir_free_collection_ownership_facts(&routine);
            pgy_arena_destroy(&routine.scratch);
            mir_free_resource_flow_symbols(&routine);
            mir_destroy(mir);
            return NULL;
        }
        if (!mir_copy_loop_flow_facts(&routine, hir_routine, error_message)) {
            free(routine.function_param_flow_summaries);
            mir_routine_signature_metadata_clear(&routine);
            mir_routine_source_local_type_names_clear(&routine);
            mir_free_iteration_type_facts(&routine);
            mir_free_destructure_type_facts(&routine);
            mir_free_match_binding_type_facts(&routine);
            mir_free_collection_ownership_facts(&routine);
            pgy_arena_destroy(&routine.scratch);
            mir_free_resource_flow_symbols(&routine);
            mir_destroy(mir);
            return NULL;
        }
        cfg_blocks_before =
            hir_routine->has_cfg ? hir_routine->cfg.blocks : NULL;
        cfg_block_count_before =
            hir_routine->has_cfg ? hir_routine->cfg.block_count : 0;

        bool routine_ok = true;
        double t_step;
#define MIR_TIMED_STEP(slot, call) \
        do { \
            if (routine_ok) { \
                t_step = mir_timing_now(); \
                routine_ok = (call); \
                mir_timing_add((slot), mir_timing_now() - t_step); \
            } \
        } while (0)
        MIR_TIMED_STEP(MIR_TIMING_BUILD_BLOCKS,
                       mir_build_blocks_from_hir(&routine, hir_routine));
        MIR_TIMED_STEP(MIR_TIMING_CLEANUP_BLOCK,
                       mir_append_cleanup_block(&routine, routine.rir_scope));
        MIR_TIMED_STEP(MIR_TIMING_POPULATE_INSTS,
                       mir_populate_instructions(&routine, dir));
        MIR_TIMED_STEP(MIR_TIMING_SSA_RENAME,
                       mir_apply_ssa_rename(&routine));
        MIR_TIMED_STEP(MIR_TIMING_STMT_INSTS,
                       mir_populate_stmt_instructions(&routine));
        MIR_TIMED_STEP(MIR_TIMING_STMT_INSTS,
                       mir_link_resource_runtime_facts(&routine));
        MIR_TIMED_STEP(MIR_TIMING_USE_EDGES,
                       mir_populate_use_edges(&routine, error_message));
        MIR_TIMED_STEP(MIR_TIMING_CLEANUP_EDGES,
                       mir_materialize_cleanup_edges(&routine));
        MIR_TIMED_STEP(MIR_TIMING_RECOMPUTE,
                       mir_recompute_analysis(&routine));
#undef MIR_TIMED_STEP
        if (getenv("PGY_DEBUG_MIR_TIMING") != NULL) {
            double routine_total = mir_timing_total();
            static double prev_total;
            if (routine_total - prev_total > 0.05) {
                fprintf(stderr,
                    "[mir timing]   routine '%s': +%.3fs (blocks=%zu)\n",
                    routine.name != NULL ? routine.name : "(anonymous)",
                    routine_total - prev_total, routine.block_count);
            }
            prev_total = routine_total;
        }
        if (!routine_ok || !append_routine(mir, routine)) {
            free(routine.function_param_flow_summaries);
            free(routine.loop_flow_summaries);
            free(routine.loop_flow_states);
            mir_free_iteration_type_facts(&routine);
            mir_free_destructure_type_facts(&routine);
            mir_free_match_binding_type_facts(&routine);
            mir_free_collection_ownership_facts(&routine);
            mir_free_resource_flow_symbols(&routine);
            mir_routine_signature_metadata_clear(&routine);
            pgy_arena_destroy(&routine.scratch);
            if (error_message != NULL && *error_message == NULL)
                *error_message = pergyra_strdup("out of memory");
            mir_destroy(mir);
            return NULL;
        }

        if (hir_routine->has_cfg
            && (hir_routine->cfg.blocks != cfg_blocks_before
                || hir_routine->cfg.block_count != cfg_block_count_before)) {
            if (error_message != NULL) {
                *error_message = mir_strdup_fmt(
                    "HIR CFG storage changed during MIR lowering for routine '%s' (before_count=%zu after_count=%zu)",
                    routine.name != NULL ? routine.name : "(anonymous)",
                    cfg_block_count_before,
                    hir_routine->cfg.block_count);
            }
            mir_destroy(mir);
            return NULL;
        }

        if (debug_mir_lower != NULL && debug_mir_lower[0] != '\0' && routine.kind == MIR_SCOPE_INTENT) {
            fprintf(stdout,
                "[MIR LOWER] Intent '%s' after build: has_cleanup=%d, blocks=%zu\n",
                routine.name ? routine.name : "(null)",
                routine.has_cleanup_block, routine.block_count);
            for (size_t b = 0; b < routine.block_count; b++) {
                fprintf(stdout,
                    "  block[%zu] has_cleanup_succ=%d has_rollback_succ=%d has_invalidation_succ=%d\n",
                    b, routine.blocks[b].has_cleanup_succ,
                    routine.blocks[b].has_rollback_succ,
                    routine.blocks[b].has_invalidation_succ);
            }
        }
    }

    if (!mir_import_region_escape_facts(mir, hir, error_message)) {
        mir_destroy(mir);
        return NULL;
    }

    /* Declared-call cleanup consumes settled callee rows. Every routine must
     * exist before this join, including callees declared after their caller. */
    for (size_t r = 0; r < mir->routine_count; r++) {
        MIRRoutine *routine = &mir->routines[r];
        size_t before = routine->instruction_count;
        if (!mir_synthesize_loop_collection_cleanup(routine, error_message) ||
            !mir_synthesize_inout_member_copyouts(routine, error_message) ||
            (routine->instruction_count != before && !mir_recompute_analysis(routine))) {
            if (error_message != NULL && *error_message == NULL)
                *error_message = pergyra_strdup("MIR loop cleanup analysis could not be finalized");
            mir_destroy(mir);
            return NULL;
        }
    }

    mir_link_decl_method_routines(mir);
    if (!mir_generic_method_specializations_capture(mir, error_message)) {
        mir_destroy(mir);
        return NULL;
    }

    /* This is the last MIR expression-fact producer.  Inout member copyout
     * synthesis and generic specialization can materialize instructions after
     * ordinary routine lowering, so capturing earlier leaves those expressions
     * without the lowering-owned speculation contract. */
    {
        double t0 = mir_timing_now();
        for (size_t r = 0; r < mir->routine_count; r++) {
            if (!mir_capture_speculation_facts(&mir->routines[r])) {
                if (error_message != NULL && *error_message == NULL)
                    *error_message = pergyra_strdup(
                        "MIR speculation facts could not be captured after expression synthesis");
                mir_destroy(mir);
                return NULL;
            }
        }
        mir_timing_add(MIR_TIMING_SPECULATION, mir_timing_now() - t0);
    }

    {
        double t0 = mir_timing_now();
        bool dce_ok = mir_run_dce_pass(mir, error_message);
        mir_timing_add(MIR_TIMING_DCE, mir_timing_now() - t0);
        if (!dce_ok) {
            mir_destroy(mir);
            return NULL;
        }
    }
    mir_refresh_non_cfg_body_fallback_inventory(mir);
    if (!mir_plan_value_releases(mir, error_message)) {
        mir_destroy(mir);
        return NULL;
    }
    if (!mir_plan_string_result_releases(mir)) {
        if (error_message && !*error_message)
            *error_message = pergyra_strdup("Cannot allocate MIR String release plan");
        mir_destroy(mir);
        return NULL;
    }
    if (!mir_call_handoff_ledger_routines_known(mir, error_message)) {
        mir_destroy(mir);
        return NULL;
    }

    if (getenv("PGY_DEBUG_MIR_TIMING") != NULL)
        mir_timing_report();

    return mir;
}
