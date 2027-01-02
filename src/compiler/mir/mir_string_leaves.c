#include "mir_string_result.h"
#include "../hir/hir_cfg.h"
#include "../../semantic/builtin_kind.h"
#include "../../parser/ast_api.h"
#include "mir_source_local_type_shape.h"
#include "mir_program_fact_validate.h"
#include "mir_abi_layout.h"
#include "mir_call_fact.h"
#include "mir_loop_collection_cleanup.h"
#include "mir_resource_runtime_population.h"
#include <string.h>

/* Follow only proven construction edges. Stop at an allocation, even
 * when its operands also allocate: those die at the operand consumer.
 * References, inactive variants and regions contribute no addresses. */
typedef struct {
    size_t heaps, calls;
} StringSites;

static void record_call(const MIRRoutine *r, MIRStringCall *out, const ASTNode *call,
    const MIRRoutine *fn, MIRStringDestination dest)
{
    out->node = call;
    out->routine_index = (size_t)(fn - r->program->routines);
    out->callee = fn->source_syntax_id;
    out->destination = dest;
}

static void collect(const MIRRoutine *r, const ASTNode *node, MIRInstruction *out, StringSites *n)
{
    if (!node) return;
    unsigned facts = pgy_string_site(r->program->string_lifetime, ast_node_stable_id(node));
    if (facts & PGY_STRING_HEAP) {
        if (out) out->string_leaves[n->heaps] = node;
        ++n->heaps;
    } else if ((facts & PGY_STRING_VALUE_CONSTRUCTION) && node->type == AST_CALL) {
        for (size_t i = 0; i < ast_call_arg_count(node); ++i)
            collect(r, ast_call_argument(node, i), out, n);
    } else {
        const MIRRoutine *fn = mir_direct_callee(r, node);
        if (!fn || !fn->return_type_name) return;
        if (out) record_call(r, &out->string_calls[n->calls], node, fn, MIR_STRING_LOCAL);
        ++n->calls;
    }
}

size_t mir_string_plan_leaves(MIRRoutine *r, MIRInstruction *inst, const ASTNode *root)
{
    StringSites n = {0};
    collect(r, root, NULL, &n);
    if (!n.heaps && !n.calls) return 0;
    if (n.heaps > SIZE_MAX / sizeof(*inst->string_leaves) ||
        n.calls > SIZE_MAX / sizeof(*inst->string_calls)) return SIZE_MAX;
    if (n.heaps) {
        inst->string_leaves = pgy_arena_calloc(&r->scratch, n.heaps * sizeof(*inst->string_leaves));
        if (!inst->string_leaves) return SIZE_MAX;
    }
    if (n.calls) {
        inst->string_calls = pgy_arena_calloc(&r->scratch, n.calls * sizeof(*inst->string_calls));
        if (!inst->string_calls) return SIZE_MAX;
    }
    n = (StringSites){0};
    collect(r, root, inst, &n);
    inst->string_leaf_count = n.heaps;
    inst->string_call_count = n.calls;
    return n.heaps;
}

const MIRStringCall *mir_string_call_at(const MIRInstruction *inst, const ASTNode *node)
{
    if (inst)
        for (size_t i = 0; i < inst->string_call_count; i++)
            if (inst->string_calls[i].node == node && inst->string_calls[i].width)
                return &inst->string_calls[i];
    return NULL;
}

bool mir_string_single_call(MIRRoutine *r, MIRInstruction *inst, MIRStringDestination dest)
{
    const MIRRoutine *fn = mir_direct_callee(r, inst->expr0);
    if (!fn) return dest == MIR_STRING_PROJECT;
    inst->string_calls = pgy_arena_calloc(&r->scratch, sizeof(*inst->string_calls));
    if (!inst->string_calls) return false;
    record_call(r, inst->string_calls, inst->expr0, fn, dest);
    inst->string_call_count = 1;
    if (dest == MIR_STRING_MATCH) {
        if (fn->string_receipt_width != 1 || fn->string_receipt_general) return false;
        inst->string_calls->width = 1;
    }
    return true;
}

static bool reserve_call(MIRStringCall *call, const MIRRoutine *fn, size_t *first)
{
    if (!fn->string_receipt_width || fn->string_receipt_width >= SIZE_MAX - *first)
        return false;
    call->carries_strings = fn->forwards_carried_strings;
    call->first = *first;
    call->width = fn->string_receipt_width;
    *first += call->width;
    return true;
}

bool mir_layout_local_calls(MIRRoutine *r, MIRInstruction *inst, size_t *first)
{
    for (size_t i = 0; i < inst->string_call_count; ++i) {
        MIRStringCall *call = &inst->string_calls[i];
        const MIRRoutine *fn = &r->program->routines[call->routine_index];
        if (fn->produces_string_receipt && !reserve_call(call, fn, first)) return false;
        r->retains_loop_strings |= call->carries_strings;
    }
    return true;
}

/* Calls in one construction coexist, so their widths add. Alternative
 * exits share storage and take the maximum. Direct recursive forwards
 * consequently converge on the widest exit of the cycle. The success-only
 * projection cannot participate until all general returns are known. */
static bool layout_return(MIRRoutine *r, bool projections, bool *changed)
{
    size_t width = r->string_receipt_width;
    bool general = r->string_receipt_general;
    bool carries = r->forwards_carried_strings;
    for (size_t b = 0; b < r->block_count; ++b) {
        MIRBasicBlock *block = &r->blocks[b];
        if (!block->is_reachable) continue;
        size_t first = 0;
        for (size_t i = 0; i < block->instruction_count; ++i) {
            const MIRInstruction *inst = &block->instructions[i];
            if (inst->string_leaf_count >= SIZE_MAX - first) return false;
            first += inst->string_leaf_count;
        }
        for (size_t i = 0; i < block->instruction_count; ++i) {
            MIRInstruction *inst = &block->instructions[i];
            for (size_t k = 0; k < inst->string_call_count; ++k) {
                MIRStringCall *call = &inst->string_calls[k];
                if (call->routine_index >= r->program->routine_count) return false;
                const MIRRoutine *fn = &r->program->routines[call->routine_index];
                if (!fn->produces_string_receipt) continue;
                bool project = call->destination == MIR_STRING_PROJECT;
                if (project && (!projections || fn->string_receipt_general ||
                                fn->string_receipt_width != 1)) continue;
                bool direct = inst->kind == MIR_INST_RETURN && inst->expr0 == call->node;
                if (direct && (!fn->return_type_name || strcmp(fn->return_type_name, r->return_type_name)))
                    continue;
                if (!reserve_call(call, fn, &first)) return false;
                r->forwards_carried_strings |= call->carries_strings;
                if (!project) call->destination = MIR_STRING_RETURN;
                inst->string_receipt_forward = true;
                r->produces_string_receipt = true;
                r->string_receipt_general |= (!direct && !project) || fn->string_receipt_general;
                if (first > r->string_receipt_width) r->string_receipt_width = first;
            }
        }
    }
    *changed |= width != r->string_receipt_width || general != r->string_receipt_general ||
        carries != r->forwards_carried_strings;
    return true;
}

bool mir_layout_string_returns(MIRProgram *program)
{
    for (unsigned phase = 0; phase < 2; ++phase) {
        bool changed;
        size_t remaining = program->routine_count;
        do {
            changed = false;
            for (size_t i = 0; i < program->routine_count; ++i)
                if (!layout_return(&program->routines[i], phase != 0, &changed)) return false;
            /* A growing cycle has no finite output range. Never emit a
             * smaller buffer or silently drop just its recursive edges. */
            if (changed && !remaining) return false;
            if (changed) --remaining;
        } while (changed);
    }
    return true;
}

size_t mir_string_leaf_slot(const MIRInstruction *inst, const ASTNode *node)
{
    if (inst)
        for (size_t i = 0; i < inst->string_leaf_count; ++i)
            if (inst->string_leaves[i] == node) return inst->string_leaf_first + i;
    return SIZE_MAX;
}

/* A structural Clone may allocate more than one independent String. Give
 * each potential allocation a zero-initialized slot, including a skipped
 * Option payload. No container or identity-bearing field participates. */
bool mir_string_clone_leaves(const MIRProgram *program, const char *type, size_t depth, size_t *count)
{
    if (!type || depth > 16) return false;
    if (!strcmp(type, "String")) {
        if (*count == SIZE_MAX) return false;
        (*count)++;
        return true;
    }
    char inner[MIR_SOURCE_LOCAL_TYPE_SCRATCH_SIZE];
    if (mir_source_local_unwrap_option_type(type, inner, sizeof(inner)))
        return mir_string_clone_leaves(program, inner, depth + 1, count);
    if (!strcmp(type, "Int") || !strcmp(type, "Long") || !strcmp(type, "Bool") ||
        !strcmp(type, "Float") || !strcmp(type, "Double") || !strcmp(type, "Duration")) return true;
    const MIRDeclHeader *decl = mir_find_decl_header_of_type(program, AST_CLASS_DECL, type);
    if (!decl || decl->nominal_kind != NOMINAL_DECL_STRUCT || decl->generic_param_count ||
        decl->field_count != decl->field_metadata_count ||
        (decl->field_count && !decl->field_metadata)) return false;
    for (size_t i = 0; i < decl->field_count; ++i) {
        const MIRDeclField *f = &decl->field_metadata[i];
        if (f->is_subject_like || f->is_dynamic ||
            !mir_string_clone_leaves(program, f->type_name, depth + 1, count)) return false;
    }
    return true;
}

/* The table holds a descriptor. Preserve the actual independent copy
 * through all local uses, including key replacement and early returns. */
bool mir_plan_stored_array(MIRRoutine *r, MIRInstruction *inst, const ASTNode *root, const char *type)
{
    const char *operation = inst->kind == MIR_INST_DESTRUCTURE
        ? "ReleaseOwnedStorage" : "ReleaseStorage";
    if (!mir_abi_resource_runtime_row_for_type_name(type, operation))
        return inst->kind != MIR_INST_DESTRUCTURE;
    if (!r->stored_array_rows) {
        if (r->instruction_count > SIZE_MAX / sizeof(*r->stored_array_rows)) return false;
        r->stored_array_rows = pgy_arena_calloc(&r->scratch,
            r->instruction_count * sizeof(*r->stored_array_rows));
    }
    if (!r->stored_array_rows || r->stored_array_count >= r->instruction_count) return false;
    MIRResourceRuntimeRow *row = &r->stored_array_rows[r->stored_array_count];
    if (!mir_materialize_resource_runtime_row(r, type, operation, row) ||
        !row->runtime_call_abi_id) return false;
    inst->stored_array_site = root;
    inst->stored_array_slot = r->stored_array_count++;
    return true;
}

/* Resolve only an immutable SSA definition immediately preceding this
 * exit. No mutation of a lending table can intervene. */
const MIRInstruction *mir_immediate_return_binding(const MIRRoutine *r, const MIRInstruction *ret)
{
    if (!ret || ret->kind != MIR_INST_RETURN || !ret->expr0 ||
        ret->expr0->type != AST_IDENTIFIER || ret->use_count != 1 || !ret->uses) return NULL;
    for (size_t b = 0; b < r->block_count; ++b) {
        const MIRBasicBlock *block = &r->blocks[b];
        for (size_t j = 1; j < block->instruction_count; ++j) {
            if (&block->instructions[j] != ret) continue;
            const MIRInstruction *def = &block->instructions[j - 1];
            return def->kind == MIR_INST_DEF && def->binding_syntax_id && def->ast &&
                def->ast->type == AST_LET_DECL && !ast_let_is_mutable(def->ast) &&
                !ast_let_is_alias(def->ast) && !def->defer_part_count && def->result_name &&
                ret->uses[0] && !strcmp(ret->uses[0], def->result_name) &&
                ast_identifier_binding_syntax_id(ret->expr0) == def->binding_syntax_id ? def : NULL;
        }
    }
    return NULL;
}

/* Walk exactly the checked constructor edges that carry the returned
 * value. A call through any other edge has its own retention contract. */
static bool forwarded_value(const MIRRoutine *r, const ASTNode *node, const ASTNode **value)
{
    if (!node) return false;
    unsigned facts = pgy_string_site(r->program->string_lifetime, ast_node_stable_id(node));
    if (node->type == AST_CALL && (facts & PGY_STRING_VALUE_CONSTRUCTION)) {
        for (size_t i = 0; i < ast_call_arg_count(node); i++)
            if (!forwarded_value(r, ast_call_argument(node, i), value)) return false;
        return true;
    }
    if (node->type == AST_IDENTIFIER || mir_direct_callee(r, node)) {
        if (*value) return false;
        *value = node;
        return true;
    }
    return node->type == AST_STRING || node->type == AST_BOOLEAN ||
        node->type == AST_NUMBER || (facts & PGY_STRING_INERT_VALUE);
}

/* An exit transfers the immutable binding, or the complete private
 * MapNew-to-return interval. All stores must be effects on that same
 * descriptor. Replaced and removed values also need one release, since
 * an aggregate table only stores their shallow representations. */
size_t mir_forward_stored_leaves(MIRRoutine *r, MIRBasicBlock *block, size_t pos)
{
    if (!pos || r->loop_flow_summary_count) return 0;
    MIRInstruction *ret = &block->instructions[pos];
    MIRInstruction *source = &block->instructions[pos-1];
    const ASTNode *value = NULL;
    if (!forwarded_value(r, ret->expr0, &value) || !value || value->type != AST_IDENTIFIER ||
        !ast_identifier_binding_syntax_id(value) || source->defer_part_count) return 0;
    uint32_t binding = ast_identifier_binding_syntax_id(value);
    if (source->kind == MIR_INST_DEF && source->binding_syntax_id == binding &&
        source->ast && source->ast->type == AST_LET_DECL && !ast_let_is_alias(source->ast) &&
        !ast_let_is_mutable(source->ast)) {
        size_t width = mir_string_plan_leaves(r, source, source->expr0);
        if (width || source->string_call_count) source->string_receipt_forward = true;
        return width;
    }
    if (ret->expr0 != value) return 0;
    size_t first = pos;
    while (first) {
        const MIRInstruction *effect = &block->instructions[first - 1];
        if (!mir_private_map_effect(r, effect)) break;
        const ASTNode *call = effect->expr0;
        if (ast_identifier_binding_syntax_id(ast_call_argument(call, 0)) != binding ||
            (pgy_string_site(r->program->string_lifetime, ast_node_stable_id(call)) &
             PGY_STRING_MAP_COPY)) return 0;
        --first;
    }
    if (!first || first == pos || !mir_private_map_birth(&block->instructions[first - 1]) ||
        block->instructions[first - 1].binding_syntax_id != binding) return 0;
    size_t total = 0;
    for (size_t i = first; i < pos; ++i) {
        MIRInstruction *effect = &block->instructions[i];
        if (ast_call_arg_count(effect->expr0) != 3) continue;
        size_t width = mir_string_plan_leaves(r, effect, ast_call_argument(effect->expr0, 2));
        if (width >= SIZE_MAX - total) return SIZE_MAX;
        if (!width && !effect->string_call_count) continue;
        effect->string_receipt_forward = true;
        effect->string_leaf_first = total;
        total += width;
    }
    return total;
}

/* Only local value bindings may cross a join. Prove the declaration,
 * not just the shape of an assignment that might target a formal. */
bool mir_string_local_carrier(const MIRRoutine *r, uint32_t binding)
{
    if (!binding) return false;
    for (size_t b = 0; b < r->block_count; ++b)
        for (size_t j = 0; j < r->blocks[b].instruction_count; ++j) {
            const MIRInstruction *def = &r->blocks[b].instructions[j];
            if (def->kind != MIR_INST_DEF || def->binding_syntax_id != binding ||
                !def->ast || def->ast->type != AST_LET_DECL ||
                ast_node_stable_id(def->ast) != binding) continue;
            size_t leaves = 0;
            return ast_let_is_mutable(def->ast) && !ast_let_is_alias(def->ast) &&
                mir_string_clone_leaves(r->program, def->abi_type_name, 0, &leaves) && leaves;
        }
    return false;
}

bool mir_scalar_loop_join(const MIRRoutine *r, const MIRInstruction *join)
{
    if (!join->binding_syntax_id) return false;
    bool scalar = false;
    for (size_t b = 0; b < r->block_count; ++b)
        for (size_t j = 0; j < r->blocks[b].instruction_count; ++j) {
            const MIRInstruction *def = &r->blocks[b].instructions[j];
            if (def->kind != MIR_INST_DEF || def->binding_syntax_id != join->binding_syntax_id) continue;
            if (!def->expr0 || !(pgy_string_site(r->program->string_lifetime,
                    ast_node_stable_id(def->expr0)) & PGY_STRING_SCALAR)) return false;
            scalar = true;
        }
    return scalar;
}

/* Partial lifetime plans must not infer independence from an incomplete
 * SSA census: the use walker deliberately leaves unmodelled AST forms alone.
 * This is an optimization gate, never a source-language admission rule. */
static bool partial_expression_known(const MIRRoutine *r, const ASTNode *n, unsigned depth)
{
    if (!n || depth > 64) return false;
    ++depth;
    switch (n->type) {
    case AST_IDENTIFIER: case AST_NUMBER: case AST_STRING: case AST_BOOLEAN:
        return true;
    case AST_BINARY:
        return partial_expression_known(r, ast_binary_left(n), depth) &&
            partial_expression_known(r, ast_binary_right(n), depth);
    case AST_UNARY: return partial_expression_known(r, ast_unary_operand(n), depth);
    case AST_MEMBER_ACCESS: return partial_expression_known(r, ast_member_object(n), depth);
    case AST_ARRAY_ACCESS:
        return partial_expression_known(r, ast_array_access_array(n), depth) &&
            partial_expression_known(r, ast_array_access_index(n), depth);
    case AST_ARRAY_LITERAL:
        for (size_t i = 0; i < ast_array_literal_count(n); ++i)
            if (!partial_expression_known(r, ast_array_literal_element(n, i), depth)) return false;
        return true;
    case AST_TUPLE_LITERAL:
        for (size_t i = 0; i < ast_tuple_literal_count(n); ++i)
            if (!partial_expression_known(r, ast_tuple_literal_element(n, i), depth)) return false;
        return true;
    case AST_MAP_LITERAL:
        for (size_t i = 0; i < ast_map_literal_count(n); ++i)
            if (!partial_expression_known(r, ast_map_literal_key(n, i), depth) ||
                !partial_expression_known(r, ast_map_literal_value(n, i), depth)) return false;
        return true;
    case AST_CAST: return partial_expression_known(r, ast_cast_operand(n), depth);
    case AST_TYPE_TEST: return partial_expression_known(r, ast_type_test_operand(n), depth);
    case AST_CALL: {
        const ASTNode *target = ast_call_callee(n);
        uint32_t builtin;
        if (!target || target->type != AST_IDENTIFIER ||
            ast_call_semantic_callee_value_binding_id(n) ||
            (!(pgy_string_site(r->program->string_lifetime, ast_node_stable_id(n)) & PGY_STRING_VALUE_CONSTRUCTION) &&
             !mir_checked_stdlib_call(n) &&
             !(ast_call_semantic_callee_builtin_kind(n, &builtin) &&
               builtin != BUILTIN_NOT_BUILTIN && !ast_call_semantic_callee_decl_id(n)))) return false;
        for (size_t i = 0; i < ast_call_arg_count(n); ++i)
            if (ast_call_argument_name(n, i) ||
                !partial_expression_known(r, ast_call_argument(n, i), depth)) return false;
        return true;
    }
    default: return false;
    }
}

bool mir_string_partial_roots_closed(const MIRRoutine *r, uint32_t binding)
{
    if (!r || !r->has_use_def_summary || !r->hir_routine || !r->hir_routine->has_cfg ||
        !binding || r->instruction_count > 4096) return false;
    bool checked_cleanup = false;
    for (size_t b = 0; b < r->block_count; ++b) {
        const MIRBasicBlock *block = &r->blocks[b];
        if (!block->is_reachable) continue;
        if (block->is_cleanup || block->is_pin_region || block->has_cleanup_succ ||
            block->has_rollback_succ || block->has_invalidation_succ) return false;
        for (size_t i = 0; i < block->instruction_count; ++i) {
            const MIRInstruction *inst = &block->instructions[i];
            /* DEFs carry source-emission facts for exact lexical
             * declarations/assignments; no other fallback is admitted. */
            if (inst->defer_part_count ||
                (inst->kind != MIR_INST_DEF && (inst->requires_source_statement_emit ||
                                                inst->requires_source_local_decl_emit)) ||
                inst->requires_source_branch_emit || inst->requires_channel_receive_statement_emit ||
                inst->requires_select_receive_statement_emit ||
                (inst->use_count && !inst->uses)) return false;
            for (size_t k = 0; k < inst->use_count; ++k)
                if (!inst->uses[k]) return false;
            switch (inst->kind) {
            case MIR_INST_PHI:
                if (inst->ast || inst->expr0 || inst->expr1) return false;
                continue;
            case MIR_INST_CLEANUP_EDGE:
                /* Kind 2 retires the keys of a map, not a scalar ABI row.
                 * Revalidate the existing collection owner; do not infer
                 * retirement from its instruction name or a kind alone. */
                if (inst->collection_cleanup_kind < 2 || inst->collection_cleanup_kind > 4 ||
                    !inst->binding_syntax_id || inst->binding_syntax_id == binding ||
                    (inst->collection_cleanup_target != SIZE_MAX &&
                     inst->collection_cleanup_target >= r->block_count) ||
                    inst->ast || inst->expr0 || inst->expr1 || inst->has_collection_ownership_receipt ||
                    inst->use_count != 1 || !inst->arg0 || strcmp(inst->arg0, inst->uses[0]) ||
                    (inst->collection_cleanup_kind == 3
                        ? !mir_collection_retirement_runtime_row(inst)
                        : inst->resource_runtime_fact_present)) return false;
                if (!checked_cleanup) {
                    if (!mir_validate_loop_collection_cleanup(r, NULL)) return false;
                    checked_cleanup = true;
                }
                continue;
            case MIR_INST_DEF:
                if (!inst->ast || !inst->expr0 || !inst->binding_syntax_id ||
                    !inst->requires_source_statement_emit) return false;
                if (inst->ast->type == AST_LET_DECL) {
                    if (!inst->requires_source_local_decl_emit ||
                        ast_let_initializer(inst->ast) != inst->expr0 ||
                        ast_let_type(inst->ast) != inst->expr1 ||
                        ast_node_stable_id(inst->ast) != inst->binding_syntax_id ||
                        ast_let_is_alias(inst->ast)) return false;
                } else if (inst->ast->type == AST_ASSIGNMENT) {
                    if (inst->requires_source_local_decl_emit ||
                        ast_assignment_operation(inst->ast) != AST_ASSIGN_SET ||
                        ast_assignment_value(inst->ast) != inst->expr0 ||
                        ast_assignment_target(inst->ast) != inst->expr1 || !inst->expr1 ||
                        inst->expr1->type != AST_IDENTIFIER ||
                        ast_identifier_binding_syntax_id(inst->expr1) != inst->binding_syntax_id)
                        return false;
                } else return false;
                break;
            case MIR_INST_STMT:
                if (!inst->expr0 || inst->expr0->type != AST_CALL ||
                    inst->ast != inst->expr0) return false;
                break;
            case MIR_INST_BRANCH:
                if (inst->branch_shape != MIR_BRANCH_EXPR || inst->match_case_guard ||
                    !inst->has_source_terminator_kind || inst->source_terminator_kind != HIR_BLOCK_BRANCH ||
                    !inst->expr0 || inst->ast != inst->expr0 || inst->expr1 ||
                    inst->source_terminator_has_value) return false;
                break;
            case MIR_INST_RETURN:
                if (!inst->has_source_terminator_kind || inst->source_terminator_kind != HIR_BLOCK_RETURN ||
                    inst->ast != inst->expr0 || inst->expr1 ||
                    inst->source_terminator_has_value != (inst->expr0 != NULL)) return false;
                break;
            default: return false;
            }
            ASTNode *roots[2];
            bool summary = false;
            if (!mir_instruction_executable_roots(r, inst, roots, &summary, NULL) || summary)
                return false;
            for (size_t k = 0; k < 2; ++k)
                if (roots[k] && !partial_expression_known(r, roots[k], 0)) return false;
        }
    }
    return true;
}
