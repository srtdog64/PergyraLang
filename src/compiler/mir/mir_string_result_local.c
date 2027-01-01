/* Local and loop-carried String ownership plans. */
#include "mir_string_result_internal.h"
#include "mir_destructure_type_facts.h"
#include "mir_call_fact.h"
#include "mir_loop_collection_cleanup.h"
#include "../hir/hir_cfg.h"
#include "mir_source_local_type_shape.h"
#include "mir_branch_source_facts.h"
#include "mir_liveness_dce.h"
#include "mir_program_fact_validate.h"
#include "../../semantic/slot_summary.h"
#include "../../common/match_variant_policy.h"
#include "../../parser/ast_api.h"
#include "../../semantic/builtin_kind.h"
#include <string.h>

static const ASTNode *result_call(const ASTNode *expr)
{
    return mir_string_result_intrinsic(expr, BUILTIN_CLONE) && ast_call_arg_count(expr) == 1
        ? ast_call_argument(expr, 0) : expr;
}

/* A local reader cannot publish or destroy the backing. Loop-carried
 * values require a separate owner for earlier allocations. */
static bool local_expression(const MIRRoutine *r, const ASTNode *expr)
{
    if (!expr) return false;
    switch (expr->type) {
    case AST_NUMBER: case AST_BOOLEAN: case AST_STRING: case AST_IDENTIFIER:
        return true;
    case AST_ARRAY_ACCESS:
        return mir_string_result_reads_only(r, expr);
    case AST_ARRAY_LITERAL:
        for (size_t i = 0; i < ast_array_literal_count(expr); i++)
            if (!mir_string_result_scalar_read(r, ast_array_literal_element(expr, i)) &&
                ast_array_literal_element(expr, i)->type != AST_STRING &&
                !(mir_string_result_site(r, ast_array_literal_element(expr, i)) & PGY_STRING_HEAP)) return false;
        return true;
    case AST_MEMBER_ACCESS:
        return local_expression(r, ast_member_object(expr));
    case AST_UNARY:
        return ast_unary_operator(expr).type == TOKEN_NOT &&
            local_expression(r, ast_unary_operand(expr));
    case AST_BINARY:
        if (ast_binary_operator(expr).type == TOKEN_AND || ast_binary_operator(expr).type == TOKEN_OR)
            return (mir_string_result_site(r, ast_binary_left(expr)) & PGY_STRING_SCALAR) &&
                (mir_string_result_site(r, ast_binary_right(expr)) & PGY_STRING_SCALAR) &&
                local_expression(r, ast_binary_left(expr)) && local_expression(r, ast_binary_right(expr));
        if (mir_string_result_site(r, expr) & PGY_STRING_HEAP)
            return local_expression(r, ast_binary_left(expr)) && local_expression(r, ast_binary_right(expr));
        return mir_string_result_reads_only(r, expr);
    case AST_CALL:
        break;
    default: return false;
    }
    if (mir_string_result_site(r, expr) & PGY_STRING_HEAP) {
        for (size_t p = 0; p < ast_call_arg_count(expr); ++p)
            if (!local_expression(r, ast_call_argument(expr, p))) return false;
        return true;
    }
    const MIRRoutine *fn = mir_direct_callee(r, expr);
    size_t arity = ast_call_arg_count(expr);
    if (fn) {
        if (!mir_string_result_plain_function(fn) || fn->owner_name || fn->param_count != arity ||
            !ast_call_callee(expr) || ast_call_callee(expr)->type != AST_IDENTIFIER ||
            !fn->hir_routine || !fn->block_count) return false;
    } else if (!(mir_string_result_site(r, expr) & (PGY_STRING_VALUE_CONSTRUCTION | PGY_STRING_INERT_VALUE)) &&
        !mir_string_result_intrinsic(expr, BUILTIN_CLONE) && !mir_string_result_intrinsic(expr, BUILTIN_STRING_LENGTH)) {
        if (!mir_checked_stdlib_call(expr)) return false;
        const char *name = ast_identifier_name(ast_call_callee(expr));
        if (!name || (strcmp(name, "IsNone") && strcmp(name, "IsSome") &&
            strcmp(name, "Some") && strcmp(name, "MapGet") && strcmp(name, "MapHas") &&
            strcmp(name, "MapSize"))) return false;
    }
    for (size_t p = 0; p < arity; p++) {
        const ASTNode *arg = ast_call_argument(expr, p);
        if (ast_call_argument_name(expr, p) || !local_expression(r, arg)) return false;
        if (fn && (!fn->params || !fn->params[p] ||
            (fn->params[p]->mode != PARAM_MODE_DEFAULT && fn->params[p]->mode != PARAM_MODE_REF)))
            return false;
        if (!fn || arg->type == AST_STRING || arg->type == AST_NUMBER || arg->type == AST_BOOLEAN ||
            (mir_string_result_site(r, arg) & PGY_STRING_SCALAR) ||
            (mir_string_result_site(r, arg) & PGY_STRING_INERT_VALUE)) continue;
        if (!mir_string_result_transfer_summary(fn, p, SLOT_PARAM_SUMMARY_READ | SLOT_PARAM_SUMMARY_RETURN_ESCAPE))
            return false;
    }
    return true;
}

bool mir_string_result_local_reader(const MIRRoutine *r, bool *retains, uint32_t returned_map)
{
    if (!mir_string_result_plain_function(r) || r->owner_name || !r->hir_routine || !r->hir_routine->has_cfg)
        return false;
    for (size_t b = 0; b < r->block_count; ++b) {
        const MIRBasicBlock *block = &r->blocks[b];
        if (!block->is_reachable) continue;
        for (size_t i = 0; i < block->instruction_count; ++i) {
            const MIRInstruction *inst = &block->instructions[i];
            if (inst->defer_part_count || inst->has_collection_ownership_receipt) return false;
            if (inst->kind == MIR_INST_RETURN) {
                if (!inst->expr0 || mir_string_result_scalar_read(r, inst->expr0)) continue;
                if (returned_map && inst->expr0->type == AST_IDENTIFIER &&
                    ast_identifier_binding_syntax_id(inst->expr0) == returned_map) continue;
                return false;
            }
            if (mir_string_result_is_read_statement(r, inst)) continue;
            if (inst->kind == MIR_INST_CLEANUP_EDGE && inst->collection_cleanup_kind) continue;
            if (mir_private_map_birth(inst)) continue;
            if (mir_private_map_effect(r, inst)) {
                if (retains && ast_call_arg_count(inst->expr0) == 3 &&
                    !(mir_string_result_site(r, inst->expr0) & PGY_STRING_MAP_COPY)) *retains = true;
                for (size_t p = 1; p < ast_call_arg_count(inst->expr0); ++p)
                    if (!local_expression(r, ast_call_argument(inst->expr0, p))) return false;
                continue;
            }
            if (inst->kind == MIR_INST_PHI && mir_scalar_loop_join(r, inst)) continue;
            if (inst->binding_syntax_id &&
                (inst->kind == MIR_INST_PHI || (inst->kind == MIR_INST_DEF &&
                 !(mir_string_result_site(r, inst->expr0) & PGY_STRING_SCALAR) &&
                 ((inst->ast && inst->ast->type == AST_LET_DECL && ast_let_is_mutable(inst->ast)) ||
                  (inst->expr1 && inst->expr1->type == AST_IDENTIFIER &&
                   ast_identifier_binding_syntax_id(inst->expr1) == inst->binding_syntax_id)))) &&
                mir_string_local_carrier(r, inst->binding_syntax_id)) {
                if (inst->kind == MIR_INST_DEF && !local_expression(r, inst->expr0)) return false;
                if (retains) *retains = true;
                continue;
            }
            if (inst->kind == MIR_INST_DEF && inst->binding_syntax_id &&
                mir_string_result_scalar_read(r, inst->expr0) &&
                ((inst->ast && inst->ast->type == AST_LET_DECL && !ast_let_is_alias(inst->ast)) ||
                 (inst->expr1 && inst->expr1->type == AST_IDENTIFIER &&
                  ast_identifier_binding_syntax_id(inst->expr1) == inst->binding_syntax_id))) continue;
            if (inst->kind == MIR_INST_DEF && inst->ast && inst->ast->type == AST_LET_DECL &&
                !ast_let_is_alias(inst->ast) && !ast_let_is_mutable(inst->ast) &&
                local_expression(r, inst->expr0)) continue;
            if (inst->kind == MIR_INST_BRANCH && !inst->match_case_guard &&
                (inst->branch_shape == MIR_BRANCH_MATCH_CASE || inst->branch_shape == MIR_BRANCH_EXPR) &&
                local_expression(r, inst->expr0)) continue;
            if (inst->kind == MIR_INST_STMT && inst->expr0 && inst->expr0->type == AST_CALL &&
                local_expression(r, inst->expr0)) continue;
            return false;
        }
    }
    return true;
}

bool mir_local_value_reader(const MIRRoutine *r)
{
    return mir_string_result_local_reader(r, NULL, 0);
}

/* An independently allocated immutable local need not be leaked just
 * because another binding in the routine mutates a collection. Admit only
 * a checked value construction with all of its explicit SSA reads in the
 * defining block, through non-retaining built-in readers. */
static bool closed_local_result(const MIRRoutine *r, const MIRBasicBlock *block,
                                size_t pos, const MIRInstruction *def)
{
    if (!mir_string_result_plain_function(r) || r->loop_flow_summary_count || block->is_cleanup ||
        block->is_pin_region || block->has_cleanup_succ || block->has_rollback_succ ||
        block->has_invalidation_succ || def->kind != MIR_INST_DEF ||
        !def->ast || def->ast->type != AST_LET_DECL || def->defer_part_count ||
        ast_let_is_alias(def->ast) || ast_let_is_mutable(def->ast) ||
        !def->binding_syntax_id || ast_node_stable_id(def->ast) != def->binding_syntax_id ||
        !def->result_name || !def->abi_type_name || !local_expression(r, def->expr0) ||
        !mir_string_partial_roots_closed(r, def->binding_syntax_id))
        return false;
    unsigned facts = mir_string_result_site(r, def->expr0);
    if (strcmp(def->abi_type_name, "String") == 0) {
        if (!(facts & PGY_STRING_HEAP)) return false;
    } else {
        size_t leaves = 0;
        if (!(facts & PGY_STRING_VALUE_CONSTRUCTION) ||
            !mir_string_clone_leaves(r->program, def->abi_type_name, 0, &leaves) || !leaves)
            return false;
    }
    int index = mir_find_value_summary(r, def->result_name);
    if (index < 0) return false;
    const MIRValueSummary *uses = &r->value_summaries[index];
    if (!uses->use_count || uses->def_block != block->id || uses->def_inst != pos ||
        uses->crosses_block_boundary || uses->used_by_phi || uses->has_ast_reassignment ||
        uses->ast_write_count != 1 || uses->reaches_cleanup)
        return false;
    size_t seen = 0;
    for (size_t i = pos + 1; i < block->instruction_count; ++i) {
        const MIRInstruction *inst = &block->instructions[i];
        size_t count = 0;
        for (size_t k = 0; k < inst->use_count; ++k)
            if (!strcmp(inst->uses[k], def->result_name)) ++count;
        if (!count) continue;
        uint32_t builtin;
        if (count != 1 || !mir_string_result_is_read_statement(r, inst) ||
            !ast_call_semantic_callee_builtin_kind(inst->expr0, &builtin) ||
            (builtin != BUILTIN_LOG && builtin != BUILTIN_PRINT && builtin != BUILTIN_LOG_RAW))
            return false;
        const ASTNode *arg = ast_call_argument(inst->expr0, 0);
        while (arg && arg->type == AST_MEMBER_ACCESS) arg = ast_member_object(arg);
        if (!arg || arg->type != AST_IDENTIFIER ||
            ast_identifier_binding_syntax_id(arg) != def->binding_syntax_id) return false;
        ++seen;
    }
    return seen == uses->use_count;
}

/* Count only current evaluated values. A same-binding PHI joins a version;
 * any other use must be a checked direct read of that binding. */
static bool loop_carrier_version(const MIRRoutine *r, const char *name, uint32_t binding)
{
    int n = name ? mir_find_value_summary(r, name) : -1;
    if (n < 0) return false;
    const MIRValueSummary *s = &r->value_summaries[n];
    if (s->def_block >= r->block_count) return false;
    const MIRBasicBlock *b = &r->blocks[s->def_block];
    if (!b->is_reachable || s->def_inst >= b->instruction_count) return false;
    const MIRInstruction *def = &b->instructions[s->def_inst];
    return def->binding_syntax_id == binding && def->result_name &&
        !strcmp(def->result_name, name) &&
        (def->kind == MIR_INST_DEF || def->kind == MIR_INST_PHI);
}

static bool loop_phi_current(const MIRRoutine *r, const MIRBasicBlock *block,
                             const MIRInstruction *phi, uint32_t binding)
{
    if (phi->binding_syntax_id != binding || !phi->phi_incomings ||
        !phi->phi_incoming_count || phi->phi_incoming_count != phi->use_count ||
        phi->phi_incoming_count != block->predecessor_count) return false;
    for (size_t k = 0; k < phi->phi_incoming_count; ++k) {
        const MIRPhiIncoming *edge = &phi->phi_incomings[k];
        if (!edge->value_name || !phi->uses[k] || strcmp(edge->value_name, phi->uses[k]) ||
            !loop_carrier_version(r, edge->value_name, binding) ||
            edge->predecessor_block >= r->block_count) return false;
        size_t matches = 0;
        for (size_t p = 0; p < block->predecessor_count; ++p)
            matches += block->predecessors[p] == edge->predecessor_block;
        if (matches != 1) return false;
        const MIRBasicBlock *pred = &r->blocks[edge->predecessor_block];
        bool exits = false;
        if (!pred->is_reachable || (pred->ssa_exit_value_count && !pred->ssa_exit_values)) return false;
        for (size_t p = 0; p < pred->ssa_exit_value_count; ++p)
            if (pred->ssa_exit_values[p] && !strcmp(pred->ssa_exit_values[p], edge->value_name)) exits = true;
        if (!exits) return false;
        for (size_t p = 0; p < k; ++p)
            if (phi->phi_incomings[p].predecessor_block == edge->predecessor_block) return false;
    }
    return true;
}

static bool loop_version_dead_after(const MIRBasicBlock *block, size_t pos, const char *name)
{
    bool live = false;
    if (block->live_out_name_count && !block->live_out_names) return false;
    for (size_t k = 0; k < block->live_out_name_count; ++k) {
        if (!block->live_out_names[k]) return false;
        if (!strcmp(block->live_out_names[k], name)) live = true;
    }
    for (size_t j = block->instruction_count; j > pos + 1;) {
        const MIRInstruction *inst = &block->instructions[--j];
        if (inst->result_name && !strcmp(inst->result_name, name)) live = false;
        for (size_t k = 0; k < inst->use_count; ++k)
            if (!strcmp(inst->uses[k], name)) live = true;
    }
    return !live;
}

/* Only the carrier's independent construction edges can allocate into its
 * receipt slots. Other reads within a construction are allowed, but no
 * unmodelled or named result receipt is introduced by this fallback. */
static bool loop_leaf_construction(const MIRRoutine *r, const ASTNode *n)
{
    if (!n) return false;
    if (mir_string_result_site(r, n) & PGY_STRING_HEAP) return local_expression(r, n);
    if (n->type == AST_CALL && (mir_string_result_site(r, n) & PGY_STRING_VALUE_CONSTRUCTION)) {
        for (size_t p = 0; p < ast_call_arg_count(n); ++p)
            if (!loop_leaf_construction(r, ast_call_argument(n, p))) return false;
        return true;
    }
    return n->type == AST_STRING || n->type == AST_IDENTIFIER || mir_string_result_scalar_read(r, n) ||
        (mir_string_result_site(r, n) & PGY_STRING_INERT_VALUE);
}

static bool closed_loop_carrier_result(const MIRRoutine *r, const MIRInstruction *target)
{
    uint32_t binding = target->binding_syntax_id;
    size_t layout = 0;
    if (!r->loop_flow_summary_count || target->kind != MIR_INST_DEF ||
        !target->abi_type_name || !mir_string_local_carrier(r, binding) ||
        !mir_string_clone_leaves(r->program, target->abi_type_name, 0, &layout) ||
        !layout || !mir_string_result_plain_function(r) || !mir_string_partial_roots_closed(r, binding)) return false;
    struct {
        const MIRInstruction *instruction;
        const MIRValueSummary *summary;
        size_t seen;
    } versions[64];
    size_t count = 0, births = 0, replacements = 0, phis = 0;
    for (size_t b = 0; b < r->block_count; ++b) {
        const MIRBasicBlock *block = &r->blocks[b];
        if (!block->is_reachable) continue;
        for (size_t j = 0; j < block->instruction_count; ++j) {
            const MIRInstruction *inst = &block->instructions[j];
            if (inst->binding_syntax_id != binding) continue;
            if (count == sizeof(versions) / sizeof(*versions) ||
                !loop_carrier_version(r, inst->result_name, binding)) return false;
            const MIRValueSummary *s = &r->value_summaries[mir_find_value_summary(r, inst->result_name)];
            if (s->def_block != b || s->def_inst != j || s->reaches_cleanup) return false;
            versions[count].instruction = inst;
            versions[count].summary = s;
            versions[count++].seen = 0;
            if (inst->kind == MIR_INST_PHI) {
                if (!loop_phi_current(r, block, inst, binding)) return false;
                ++phis;
                continue;
            }
            if (!inst->abi_type_name || strcmp(inst->abi_type_name, target->abi_type_name) ||
                !(mir_string_result_site(r, inst->expr0) & (PGY_STRING_HEAP | PGY_STRING_VALUE_CONSTRUCTION)) ||
                !local_expression(r, inst->expr0) || !loop_leaf_construction(r, inst->expr0))
                return false;
            if (inst->ast->type == AST_LET_DECL) {
                if (!ast_let_is_mutable(inst->ast)) return false;
                ++births;
            } else ++replacements;
        }
    }
    if (births != 1 || !replacements || !phis) return false;
    /* The census above bound every version name to its exact definition.
     * Different definition positions cannot share a value-summary name.
     * Count the same explicit uses in one reachable-instruction traversal
     * rather than walking every block again for every version. */
    for (size_t b = 0; b < r->block_count; ++b) {
        const MIRBasicBlock *block = &r->blocks[b];
        if (!block->is_reachable) continue;
        for (size_t j = 0; j < block->instruction_count; ++j) {
            const MIRInstruction *inst = &block->instructions[j];
            for (size_t k = 0; k < inst->use_count; ++k) {
                size_t v = 0;
                while (v < count && strcmp(inst->uses[k], versions[v].instruction->result_name))
                    ++v;
                if (v == count) continue;
                ++versions[v].seen;
                if (inst->kind == MIR_INST_PHI && inst->binding_syntax_id == binding)
                    continue;
                uint32_t builtin;
                if (!mir_string_result_is_read_statement(r, inst) ||
                    !ast_call_semantic_callee_builtin_kind(inst->expr0, &builtin) ||
                    (builtin != BUILTIN_LOG && builtin != BUILTIN_PRINT &&
                     builtin != BUILTIN_LOG_RAW)) return false;
                const ASTNode *arg = ast_call_argument(inst->expr0, 0);
                while (arg && arg->type == AST_MEMBER_ACCESS) arg = ast_member_object(arg);
                if (!arg || arg->type != AST_IDENTIFIER ||
                    ast_identifier_binding_syntax_id(arg) != binding) return false;
            }
        }
    }
    for (size_t v = 0; v < count; ++v) {
        if (versions[v].seen != versions[v].summary->use_count) return false;
        const char *name = versions[v].instruction->result_name;
        for (size_t w = 0; w < count; ++w) {
            if (v == w || versions[w].instruction->kind != MIR_INST_DEF) continue;
            const MIRValueSummary *def = versions[w].summary;
            if (!loop_version_dead_after(&r->blocks[def->def_block], def->def_inst, name))
                return false;
        }
    }
    return true;
}

bool mir_string_result_local_results(MIRRoutine *r)
{
    if (!r->return_type_name || r->owner_name) return true;
    bool checked = r->returned_map_binding != 0, retains = checked;
    bool rejected = false;
    for (size_t b = 0; b < r->block_count; ++b) {
        MIRBasicBlock *block = &r->blocks[b];
        if (!block->is_reachable) continue;
        for (size_t i = 0; i < block->instruction_count; ++i) {
            MIRInstruction *inst = &block->instructions[i];
            const ASTNode *root = inst->expr0;
            if (inst->kind == MIR_INST_DESTRUCTURE) {
                if (!mir_plan_destructure_storage(r, inst)) return false;
                continue;
            }
            if (inst->kind != MIR_INST_DEF) {
                if (!mir_private_map_effect(r, inst) || ast_call_arg_count(root) != 3 ||
                    (mir_string_result_site(r, root) & PGY_STRING_MAP_COPY)) continue;
                root = ast_call_argument(root, 2);
            }
            if (inst->kind == MIR_INST_STMT && (mir_string_result_site(r, root) & PGY_STRING_INDEPENDENT_CLONE)) {
                const char *type = ast_call_semantic_value_type_name(root);
                if (type && !strncmp(type, "Array<", 6)) {
                    if (!checked && !rejected) {
                        bool local_retains = false;
                        checked = mir_string_result_local_reader(r, &local_retains, 0);
                        rejected = !checked;
                        if (checked) retains |= local_retains;
                    }
                    if (!checked) continue;
                    if (!mir_plan_stored_array(r, inst, root, type)) return false;
                    continue;
                }
            }
            if (inst->string_receipt_option || inst->string_receipt_forward ||
                inst->defines_released_value || mir_string_call_at(inst, root)) continue;
            const ASTNode *call = result_call(root);
            const MIRRoutine *fn = mir_direct_callee(r, call);
            bool returned = fn && fn->produces_string_receipt;
            size_t leaves = 0;
            if (call != root && inst->abi_type_name && strcmp(inst->abi_type_name, "String") &&
                !mir_string_clone_leaves(r->program, inst->abi_type_name, 0, &leaves)) leaves = 0;
            if (!returned && !leaves &&
                !(mir_string_result_site(r, root) & (PGY_STRING_VALUE_CONSTRUCTION | PGY_STRING_HEAP))) continue;
            if (!checked && !rejected) {
                bool local_retains = false;
                checked = mir_string_result_local_reader(r, &local_retains, 0);
                rejected = !checked;
                if (checked) retains |= local_retains;
            }
            if (!checked && (returned || leaves ||
                (!closed_local_result(r, block, i, inst) && !closed_loop_carrier_result(r, inst))))
                continue;
            size_t first = r->local_string_count;
            if (returned || !leaves) {
                inst->string_leaf_first = r->local_string_count;
                size_t width = mir_string_plan_leaves(r, inst, returned ? call : root);
                if (width >= SIZE_MAX - r->local_string_count) return false;
                r->local_string_count += width;
                if (!mir_layout_local_calls(r, inst, &r->local_string_count)) return false;
            }
            if (leaves >= SIZE_MAX - r->local_string_count) return false;
            if (leaves) {
                inst->string_clone_first = r->local_string_count;
                inst->string_clone_count = leaves;
                r->local_string_count += leaves;
            }
            if (r->loop_flow_summary_count && first < r->local_string_count) {
                inst->string_reuse_first = first;
                inst->string_reuse_count = r->local_string_count - first;
            }
        }
    }
    r->retains_loop_strings |= retains && r->loop_flow_summary_count && r->local_string_count;
    if (r->local_string_count || r->stored_array_count)
        for (size_t b = 0; b < r->block_count; ++b)
            for (size_t i = 0; i < r->blocks[b].instruction_count; ++i)
                if (r->blocks[b].instructions[i].kind == MIR_INST_RETURN) {
                    r->blocks[b].string_release_count = r->local_string_count;
                    r->blocks[b].retires_stored_arrays = r->stored_array_count != 0;
                }
    return true;
}
