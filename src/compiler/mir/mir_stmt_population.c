#include "mir_stmt_population.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "mir_call_fact.h"
#include "../hir/hir_lower_cfg.h"
#include "../hir/hir_cfg.h"
#include "mir_stmt_population_internal.h"
#include "mir_type_helpers.h"
#include "../../parser/ast_api.h"

/* ---------------------------------------------------------------------------
 * mir_populate_stmt_instructions
 *
 * After SSA rename has placed DEF instructions, this pass walks each HIR
 * block's statement list and rebuilds the MIR block instruction array so local
 * dataflow statements stay on typed MIR instructions. Local definitions remain
 * MIR_INST_DEF when SSA produced a matching definition; assignment and
 * destructuring residuals use MIR_INST_ASSIGN / MIR_INST_DESTRUCTURE; only the
 * remaining side-effect statement surface is allowed to stay MIR_INST_STMT.
 * These instructions are interleaved with the existing PHI/BRANCH/RETURN facts
 * in source order.
 * -------------------------------------------------------------------------*/
bool
mir_stmt_population_append(MIRInstruction *new_insts,
                           size_t new_cap,
                           size_t *new_count,
                           MIRInstruction inst)
{
    if (new_insts == NULL || new_count == NULL || *new_count >= new_cap)
        return false;
    new_insts[(*new_count)++] = inst;
    return true;
}

static bool
mir_append_matching_def_for_stmt(MIRRoutine *routine,
                                 MIRInstruction *new_insts,
                                 size_t new_cap,
                                 size_t *new_count,
                                 MIRInstruction *old_insts,
                                 size_t old_count,
                                 bool *copied_flags,
                                 const MIRBasicBlock *block,
                                 ASTNode *stmt,
                                 size_t source_statement_index,
                                 bool *handled_out)
{
    uint32_t binding_syntax_id = mir_stmt_binding_syntax_id(stmt);

    if (handled_out != NULL)
        *handled_out = false;
    if (routine == NULL || new_insts == NULL || new_count == NULL
        || old_insts == NULL
        || copied_flags == NULL || binding_syntax_id == 0) {
        return true;
    }

    for (size_t i = 0; i < old_count; i++) {
        MIRInstruction def_inst;

        if (copied_flags[i] || old_insts[i].kind != MIR_INST_DEF)
            continue;
        if (old_insts[i].binding_syntax_id != binding_syntax_id)
            continue;

        def_inst = old_insts[i];
        if (def_inst.ast == NULL) {
            def_inst.ast = stmt;
            mir_instruction_capture_source_provenance(&def_inst, stmt);
        }
        mir_attach_def_initializer_call_fact(routine, &def_inst, stmt);
        mir_set_inst_source_statement_fact(&def_inst, stmt,
                                           source_statement_index);
        mir_mark_select_receive_statement_emit(block, &def_inst);
        if (!mir_stmt_population_append(new_insts, new_cap, new_count,
                                        def_inst)) {
            return false;
        }
        copied_flags[i] = true;
        if (handled_out != NULL)
            *handled_out = true;
        return true;
    }

    return true;
}

/* Check if a statement is control flow that the HIR has already lowered into
 * separate CFG blocks (and therefore should NOT be emitted as a STMT
 * instruction, because the CFG blocks handle it).
 *
 * Only skip statements whose control flow was actually expanded by the HIR
 * builder. The HIR builder expands CFG-owned control containers into separate
 * CFG blocks when the target MIR block has successor edges. `for` preheader
 * initialization is represented as MIR_INST_LOOP_INIT rather than fallback
 * STMT; its condition and backedge are CFG-owned.
 *
 * AST_RETURN is always skipped because MIR already has MIR_INST_RETURN. */
bool
mir_stmt_is_control_flow(const ASTNode *stmt, const MIRBasicBlock *mir_block)
{
    if (stmt == NULL)
        return true;
    if (mir_block == NULL)
        return hir_stmt_ast_is_cfg_owned_control(stmt);
    if (hir_stmt_ast_is_unconditional_cfg_owned_control(stmt))
        return true;
    /* A block nothing reaches may have lost its edges. */
    if (mir_block->has_succ_true || mir_block->has_succ_false || !mir_block->is_reachable) {
        if (hir_stmt_ast_is_cfg_owned_control(stmt))
            return true;
    }
    return false;
}

/* A fail is CFG-owned only under the exact HIR transaction receipt and
 * actual projected MIR rollback/continuation and handler inventory. A plain
 * AST_FAIL marker must still fail the retired source-payload path. */
bool
mir_stmt_is_owned_transaction_failure(const MIRRoutine *routine,
                                      const MIRBasicBlock *block,
                                      const ASTNode *stmt)
{
    if (routine == NULL || routine->hir_routine == NULL || block == NULL
        || stmt == NULL || stmt->type != AST_FAIL_STMT
        || !hir_cfg_execution_current(routine->hir_routine)
        || !hir_cfg_transaction_failure_ready(routine->hir_routine,
                                             block->source_hir_block_id, stmt))
        return false;
    const HIRBasicBlock *source =
        &routine->hir_routine->cfg.blocks[block->source_hir_block_id];
    size_t rb = source->source_transaction_rollback_block;
    size_t cont = source->source_transaction_continuation_block;
    if (routine->blocks == NULL || routine->block_count > routine->block_capacity
        || rb >= routine->block_count || cont >= routine->block_count
        || block->id != block->source_hir_block_id
        || !block->has_succ_true || block->has_succ_false || block->succ_true != rb
        || block->source_statement_inventory.count != source->statement_count
        || block->source_statement_inventory.items == NULL)
        return false;
    for (size_t i = 0; i < source->statement_count; i++)
        if (block->source_statement_inventory.items[i] != source->statements[i])
            return false;
    const MIRBasicBlock *rollback = &routine->blocks[rb];
    const HIRBasicBlock *source_rollback = &routine->hir_routine->cfg.blocks[rb];
    const MIRBasicBlock *continuation = &routine->blocks[cont];
    if (rollback->source_hir_block_id != rb
        || continuation->source_hir_block_id != cont
        || rollback->predecessor_count != 1 || rollback->predecessors == NULL
        || rollback->predecessors[0] != block->id
        || continuation->predecessor_count != 1 || continuation->predecessors == NULL
        || continuation->predecessors[0] != rb
        || source_rollback->predecessor_count != 1 || source_rollback->predecessors == NULL
        || source_rollback->predecessors[0] != block->source_hir_block_id
        || !rollback->has_succ_true || rollback->has_succ_false
        || rollback->succ_true != cont
        || rollback->source_statement_inventory.count != source_rollback->statement_count
        || (source_rollback->statement_count != 0
            && rollback->source_statement_inventory.items == NULL))
        return false;
    for (size_t i = 0; i < source_rollback->statement_count; i++)
        if (rollback->source_statement_inventory.items[i] != source_rollback->statements[i])
            return false;
    return true;
}


bool
mir_populate_stmt_instructions(MIRRoutine *routine)
{
    bool has_stmt_inst = false;
    if (routine == NULL)
        return true;
    if (routine->hir_routine == NULL || !routine->hir_routine->has_cfg)
        return true;

    for (size_t block_id = 0; block_id < routine->block_count; block_id++) {
        MIRBasicBlock *block = &routine->blocks[block_id];
        size_t inventory_count = mir_block_source_inventory_count(block);
        bool has_resource_ops = false;
        if (block->is_cleanup)
            continue;
        if (inventory_count == 0)
            continue;

        /* Separate existing instructions into categories */
        MIRInstruction *old_insts = block->instructions;
        size_t old_count = block->instruction_count;
        bool *copied_flags = old_count > 0
            ? calloc(old_count, sizeof(bool))
            : NULL;
        if (old_count > 0 && copied_flags == NULL)
            return false;
        for (size_t i = 0; i < old_count; i++) {
            if (old_insts[i].kind == MIR_INST_RESOURCE_OP) {
                has_resource_ops = true;
                break;
            }
        }
        mir_assign_resource_op_source_statement_indices(
            old_insts,
            old_count,
            mir_block_source_inventory_items(block),
            inventory_count);

        /* Count max possible inserted instructions (worst case: all
         * non-control-flow statements, including let/assignment records that
         * might not have matching DEFs). */
        size_t stmt_count = 0;
        for (size_t s = 0; s < inventory_count; s++) {
            ASTNode *stmt = mir_block_source_inventory_at(block, s);
            if (mir_stmt_is_for_loop_init_payload(stmt, block)) {
                stmt_count++;
                continue;
            }
            if (mir_stmt_is_control_flow(stmt, block)
                || mir_stmt_is_owned_transaction_failure(routine, block, stmt)) {
                if (mir_stmt_is_inline_cfg_wrapper(stmt))
                    continue;
                if (block->has_succ_true || block->has_succ_false)
                    break;
                continue;
            }
            /* A defer body of n statements takes n rows (docs/205 F5). */
            stmt_count += mir_source_stmt_instruction_count(stmt);
        }
        if (stmt_count == 0) {
            free(copied_flags);
            continue;
        }

        /* Allocate new instruction array */
        if (old_count > SIZE_MAX - stmt_count) {
            free(copied_flags);
            return false;
        }
        size_t new_cap = old_count + stmt_count;
        if (new_cap > SIZE_MAX / sizeof(MIRInstruction)) {
            free(copied_flags);
            return false;
        }
        MIRInstruction *new_insts = calloc(new_cap, sizeof(MIRInstruction));
        if (new_insts == NULL) {
            free(copied_flags);
            return false;
        }
        size_t new_count = 0;

        /* Phase 1: copy PHI instructions */
        size_t old_cursor = 0;
        while (old_cursor < old_count && old_insts[old_cursor].kind == MIR_INST_PHI) {
            if (!mir_stmt_population_append(new_insts,
                                            new_cap,
                                            &new_count,
                                            old_insts[old_cursor])) {
                free(copied_flags);
                free(new_insts);
                return false;
            }
            copied_flags[old_cursor++] = true;
        }

        /* Phase 2: interleave DEFs and STMTs based on HIR statement order */
        size_t def_cursor = old_cursor;
        /* Find the first DEF in remaining old instructions */
        while (def_cursor < old_count
               && old_insts[def_cursor].kind != MIR_INST_DEF)
            def_cursor++;

        /* Copy any RESOURCE_OP between PHIs and DEFs */
        for (size_t r = old_cursor; r < def_cursor; r++) {
            if (old_insts[r].kind == MIR_INST_RESOURCE_OP
                || old_insts[r].kind == MIR_INST_CLEANUP_EDGE) {
                if (old_insts[r].kind == MIR_INST_RESOURCE_OP
                    && (mir_instruction_has_source_statement_order(&old_insts[r])
                        || (old_insts[r].name != NULL
                            && strcmp(old_insts[r].name, "Release") == 0
                            && old_insts[r].ast != NULL
                            && old_insts[r].ast->type == AST_WITH_STMT))) {
                    continue;
                }
                if (!mir_stmt_population_append(new_insts,
                                                new_cap,
                                                &new_count,
                                                old_insts[r])) {
                    free(copied_flags);
                    free(new_insts);
                    return false;
                }
                copied_flags[r] = true;
            }
        }

        for (size_t s = 0; s < inventory_count; s++) {
            ASTNode *stmt = mir_block_source_inventory_at(block, s);
            if (mir_stmt_is_for_loop_init_payload(stmt, block)) {
                MIRInstruction inst =
                    mir_make_loop_init_instruction(routine, stmt, s);
                if (!mir_stmt_population_append(new_insts,
                                                new_cap,
                                                &new_count,
                                                inst)) {
                    free(copied_flags);
                    free(new_insts);
                    return false;
                }
                continue;
            }
            if (mir_stmt_is_control_flow(stmt, block)
                || mir_stmt_is_owned_transaction_failure(routine, block, stmt)) {
                if (mir_stmt_is_inline_cfg_wrapper(stmt)) {
                    if (has_resource_ops
                        && !mir_copy_resource_ops_for_stmt(new_insts, new_cap,
                                                        &new_count,
                                                        old_insts, old_count,
                                                        copied_flags, stmt, s)) {
                        free(copied_flags);
                        free(new_insts);
                        return false;
                    }
                    continue;
                }
                if (block->has_succ_true || block->has_succ_false)
                    break;
                continue;
            }
            if (has_resource_ops
                && !mir_copy_resource_ops_for_stmt(new_insts, new_cap,
                                                &new_count,
                                                old_insts, old_count,
                                                copied_flags, stmt, s)) {
                free(copied_flags);
                free(new_insts);
                return false;
            }
            if (mir_assignment_requires_stmt_preservation(routine, stmt)) {
                mir_consume_matching_def_instruction(old_insts,
                                                     old_count,
                                                     &def_cursor,
                                                     copied_flags,
                                                     mir_stmt_binding_syntax_id(stmt));
                MIRInstruction inst =
                    mir_make_assignment_instruction(routine, stmt, s);
                if (!mir_stmt_population_append(new_insts,
                                                new_cap,
                                                &new_count,
                                                inst)) {
                    free(copied_flags);
                    free(new_insts);
                    return false;
                }
                continue;
            }
            if (mir_stmt_is_def_source(stmt)) {
                uint32_t binding_syntax_id = mir_stmt_binding_syntax_id(stmt);
                /* Find the matching DEF from old instructions */
                size_t saved_cursor = def_cursor;
                size_t match_cursor = def_cursor;
                bool found = false;
                while (match_cursor < old_count) {
                    if (old_insts[match_cursor].kind == MIR_INST_DEF) {
                        if (!copied_flags[match_cursor] && binding_syntax_id != 0
                            && old_insts[match_cursor].binding_syntax_id == binding_syntax_id) {
                            found = true;
                            break;
                        }
                    }
                    match_cursor++;
                }
                if (found) {
                    def_cursor = match_cursor;
                    MIRInstruction def_inst = old_insts[def_cursor];
                    /* Attach the full statement AST so LLVM emitter can
                     * extract both the type annotation and the initializer. */
                    if (def_inst.ast == NULL) {
                        def_inst.ast = stmt;
                        mir_instruction_capture_source_provenance(&def_inst,
                                                                  stmt);
                    }
                    mir_attach_def_initializer_call_fact(routine, &def_inst,
                                                         stmt);
                    mir_set_inst_source_statement_fact(&def_inst, stmt, s);
                    mir_mark_select_receive_statement_emit(block, &def_inst);
                    if (!mir_stmt_population_append(new_insts,
                                                    new_cap,
                                                    &new_count,
                                                    def_inst)) {
                        free(copied_flags);
                        free(new_insts);
                        return false;
                    }
                    copied_flags[def_cursor] = true;
                    def_cursor++;
                } else {
                    def_cursor = saved_cursor;
                    bool owned_by_later_def =
                        binding_syntax_id != 0
                        && stmt != NULL
                        && stmt->type == AST_LET_DECL
                        && mir_routine_has_def_for_binding(routine, binding_syntax_id);

                    if (mir_stmt_requires_source_local_preservation(stmt)) {
                        bool handled = false;
                        if (!mir_append_matching_def_for_stmt(
                                routine, new_insts, new_cap, &new_count,
                                old_insts, old_count, copied_flags,
                                block, stmt, s, &handled)) {
                            free(copied_flags);
                            free(new_insts);
                            return false;
                        }
                        if (!handled) {
                            size_t parts =
                                mir_source_stmt_instruction_count(stmt);
                            for (size_t part = 0; part < parts; part++) {
                                MIRInstruction inst =
                                    mir_make_source_stmt_instruction(
                                        routine, stmt, s);
                                mir_apply_defer_part_fact(routine, &inst,
                                                          stmt, part);
                                if (!mir_stmt_population_append(new_insts,
                                                                new_cap,
                                                                &new_count,
                                                                inst)) {
                                    free(copied_flags);
                                    free(new_insts);
                                    return false;
                                }
                            }
                        }
                        continue;
                    }
                    if (owned_by_later_def) {
                        /* The CFG/SSA path already materializes this
                         * binding in another block. Do not resurrect the
                         * original source let/assignment as a fallback
                         * STMT here, or C/LLVM backends will emit the
                         * declaration twice (plain AST stmt + SSA DEF). */
                        continue;
                    }
                    size_t parts = mir_source_stmt_instruction_count(stmt);
                    for (size_t part = 0; part < parts; part++) {
                        MIRInstruction inst =
                            stmt != NULL && stmt->type == AST_ASSIGNMENT
                                ? mir_make_assignment_instruction(routine, stmt, s)
                                : (stmt != NULL && stmt->type == AST_LET_DESTRUCTURE
                                    ? mir_make_destructure_instruction(routine, stmt, s)
                                    : mir_make_source_stmt_instruction(routine, stmt, s));
                        mir_apply_defer_part_fact(routine, &inst, stmt, part);
                        if (!mir_stmt_population_append(new_insts,
                                                        new_cap,
                                                        &new_count,
                                                        inst)) {
                            free(copied_flags);
                            free(new_insts);
                            return false;
                        }
                    }
                }
            } else {
                /* Create the residual instruction owned by this source shape. */
                size_t parts = mir_source_stmt_instruction_count(stmt);
                for (size_t part = 0; part < parts; part++) {
                    MIRInstruction inst =
                        stmt != NULL && stmt->type == AST_ASSIGNMENT
                            ? mir_make_assignment_instruction(routine, stmt, s)
                            : (stmt != NULL && stmt->type == AST_LET_DESTRUCTURE
                                ? mir_make_destructure_instruction(routine, stmt, s)
                                : mir_make_source_stmt_instruction(routine, stmt, s));
                    mir_apply_defer_part_fact(routine, &inst, stmt, part);
                    if (!mir_stmt_population_append(new_insts,
                                                    new_cap,
                                                    &new_count,
                                                    inst)) {
                        free(copied_flags);
                        free(new_insts);
                        return false;
                    }
                }
            }
        }

        /* Copy remaining semantic-carrier / RESOURCE_OP / CLEANUP_EDGE after DEFs
         * (preserve order). Intent metadata is MIR semantic inventory, not AST
         * fallback body emission, so CFG-backed routines must retain it. */
        for (size_t r = 0; r < old_count; r++) {
            if ((old_insts[r].kind == MIR_INST_STMT
                    && mir_stmt_population_is_semantic_carrier(&old_insts[r]))
                || old_insts[r].kind == MIR_INST_RESOURCE_OP
                || old_insts[r].kind == MIR_INST_CLEANUP_EDGE) {
                if (copied_flags[r])
                    continue;
                if (!mir_stmt_population_append(new_insts,
                                                new_cap,
                                                &new_count,
                                                old_insts[r])) {
                    free(copied_flags);
                    free(new_insts);
                    return false;
                }
                copied_flags[r] = true;
            }
        }

        /* Phase 3: copy terminators */
        for (size_t t = 0; t < old_count; t++) {
            if (old_insts[t].kind == MIR_INST_BRANCH
                || old_insts[t].kind == MIR_INST_RETURN) {
                if (!mir_stmt_population_append(new_insts,
                                                new_cap,
                                                &new_count,
                                                old_insts[t])) {
                    free(copied_flags);
                    free(new_insts);
                    return false;
                }
            }
        }

        /* Replace block's instruction array */
        mir_reorder_with_release_after_body_tail(new_insts, new_count);
        mir_assign_resource_op_source_statement_indices(
            new_insts,
            new_count,
            mir_block_source_inventory_items(block),
            inventory_count);
        free(copied_flags);
        free(old_insts);
        block->instructions = new_insts;
        block->instruction_count = new_count;
        block->instruction_capacity = new_cap;
        for (size_t fact_i = 0; fact_i < block->instruction_count; fact_i++)
            mir_instruction_record_surface_usage(&block->instructions[fact_i]);
    }

    for (size_t block_id = 0; block_id < routine->block_count && !has_stmt_inst; block_id++) {
        MIRBasicBlock *block = &routine->blocks[block_id];
        for (size_t i = 0; i < block->instruction_count; i++) {
            if (block->instructions[i].kind == MIR_INST_STMT) {
                has_stmt_inst = true;
                break;
            }
        }
    }

    return true;
}
