/* Who releases the storage of a local value, and where.
 *
 * The type says how storage is released. This plan says whether one value
 * owns its storage and where that value is last needed. A value owns its
 * storage when the storage was made for it and every use of that value is
 * known to leave it there. A use nobody can answer for stops the release of
 * that value and of the values joined with it. It never stops another one.
 *
 * A join and `let y = x` after the last use of x hand the storage on, so the
 * values they connect share one answer. `let y = x` with x still in use, and
 * a slice of x, only look at it, and x stays until both are done.
 *
 * A release sits on a control-flow edge: on every edge out of the block that
 * needs the value last, and on each edge that leaves the live range. A
 * return keeps the storage it hands to the caller. */

#include "mir_value_release_internal.h"

#include <stdlib.h>
#include <string.h>

#include "../../common/string_compat.h"
#include "../hir/hir_cfg.h"
#include "mir_abi_layout.h"
#include "mir_base_helpers.h"
#include "mir_branch_source_facts.h"
#include "mir_call_fact.h"
#include "mir_dce.h"
#include "mir_loop_collection_cleanup.h"
#include "mir_source_emit_predicates.h"

enum { LIVE_IN = 1, LIVE_OUT = 2, HANDED_ON = 4 };
#define NONE SIZE_MAX

typedef struct
{
    uint32_t    syntax_id;
    const char *type_name;
    MIRResourceRuntimeRow release;
    bool        is_slice;
    bool        in_defer;
    size_t      named;      /* occurrences in the instruction being read */
    size_t      answered;   /* of those, the ones with a known use */
    bool        changed;    /* one of them may change the storage in place */
    bool        kept;       /* one of them puts it in a local map */
} Binding;

typedef struct
{
    const char *name;
    size_t      binding, block;
    size_t      group;      /* union-find parent */
    size_t      looks_at;   /* the value this one only reads through */
    size_t      let_source, let_block;
    bool        joined, changed, kept, used_after_let, unknown;
} Value;

typedef struct
{
    const MIRRoutine *r;
    Binding *bindings;
    size_t   binding_count;
    Value   *values;
    size_t   value_count;
    size_t  *slots, slot_mask;
    uint8_t *state;         /* block_count rows of value_count flags */
    size_t  *touched, touched_count;
    const MIRInstruction *reading;
    bool     opaque;
} Plan;

static void plan_free(Plan *p)
{
    free(p->bindings);
    free(p->values);
    free(p->slots);
    free(p->state);
    free(p->touched);
    memset(p, 0, sizeof(*p));
}

static size_t binding_of(const Plan *p, uint32_t syntax_id)
{
    for (size_t b = 0; syntax_id != 0 && b < p->binding_count; b++)
        if (p->bindings[b].syntax_id == syntax_id) return b;
    return NONE;
}

static size_t name_hash(const char *name)
{
    size_t h = 1469598103934665603u;
    for (; *name; name++) h = (h ^ (unsigned char)*name) * 1099511628211u;
    return h;
}

static size_t value_of(const Plan *p, const char *name)
{
    if (name == NULL || p->value_count == 0) return NONE;
    for (size_t s = name_hash(name) & p->slot_mask; p->slots[s] != 0; s = (s + 1) & p->slot_mask)
        if (strcmp(p->values[p->slots[s] - 1].name, name) == 0) return p->slots[s] - 1;
    return NONE;
}

static uint8_t *state_at(const Plan *p, size_t block, size_t value)
{
    return &p->state[block * p->value_count + value];
}

static size_t group_of(Plan *p, size_t v)
{
    while (p->values[v].group != v) v = p->values[v].group = p->values[p->values[v].group].group;
    return v;
}

static void join(Plan *p, size_t a, size_t b)
{
    p->values[a].joined = p->values[b].joined = true;
    p->values[group_of(p, a)].group = group_of(p, b);
}

static bool routine_has_plan(const MIRRoutine *r)
{
    return r->kind == MIR_SCOPE_FUNCTION && r->hir_routine != NULL && r->hir_routine->has_cfg &&
        !r->used_non_cfg_body_fallback && r->blocks != NULL && r->has_liveness &&
        r->ast != NULL && r->ast->type == AST_FUNC_DECL;
}

static bool collect_bindings(Plan *p)
{
    const MIRRoutine *r = p->r;
    bool any = false;
    p->bindings = calloc(r->source_local_type_count + 1, sizeof(*p->bindings));
    if (p->bindings == NULL) return false;
    for (size_t l = 0; l < r->source_local_type_count; l++) {
        const MIRSourceLocalType *local = &r->source_local_types[l];
        if (local->type_name == NULL || local->binding_syntax_id == 0 || local->is_callable) continue;
        Binding *b = &p->bindings[p->binding_count];
        *b = (Binding){.syntax_id = local->binding_syntax_id, .type_name = local->type_name};
        const MIRResourceRuntimeRow *row = mir_value_release_row(local->type_name);
        if (row != NULL) b->release = *row;
        else if (strncmp(local->type_name, "Slice<", 6) == 0) b->is_slice = true;
        else continue;
        any |= row != NULL;
        p->binding_count++;
    }
    if (!any) p->binding_count = 0;
    return true;
}

static bool add_value(Plan *p, size_t *capacity, const char *name, size_t binding, size_t block, bool unknown)
{
    if (p->value_count == *capacity) {
        size_t next = *capacity ? *capacity * 2 : 16;
        Value *grown = realloc(p->values, next * sizeof(*grown));
        if (grown == NULL) return false;
        p->values = grown;
        *capacity = next;
    }
    size_t v = p->value_count++;
    p->values[v] = (Value){.name = name, .binding = binding, .block = block, .group = v,
        .looks_at = NONE, .let_source = NONE, .let_block = NONE, .unknown = unknown};
    return true;
}

/* A binding written without a name of its own has no value to follow. */
static bool collect_values(Plan *p)
{
    const MIRRoutine *r = p->r;
    size_t capacity = 0;
    for (size_t b = 0; b < r->block_count; b++) {
        const MIRBasicBlock *block = &r->blocks[b];
        if (!block->is_reachable) continue;
        for (size_t i = 0; i < block->instruction_count; i++) {
            const MIRInstruction *inst = &block->instructions[i];
            if (inst->kind == MIR_INST_DEF || inst->kind == MIR_INST_PHI) {
                size_t binding = binding_of(p, inst->binding_syntax_id);
                if (binding != NONE && inst->result_name != NULL &&
                    !add_value(p, &capacity, inst->result_name, binding, b, false)) return false;
            }
            if (inst->kind == MIR_INST_DESTRUCTURE && inst->destructure_result_names != NULL)
                for (size_t d = 0; d < inst->destructure_binding_count; d++) {
                    size_t binding = binding_of(p, inst->destructure_binding_ids[d]);
                    if (binding != NONE && inst->destructure_result_names[d] != NULL &&
                        !add_value(p, &capacity, inst->destructure_result_names[d], binding, b, true))
                        return false;
                }
        }
    }
    size_t slots = 16;
    while (slots < p->value_count * 2) slots *= 2;
    p->slots = calloc(slots, sizeof(*p->slots));
    p->slot_mask = slots - 1;
    p->state = calloc(r->block_count * p->value_count + 1, sizeof(*p->state));
    p->touched = calloc(p->value_count + 1, sizeof(*p->touched));
    if (p->slots == NULL || p->state == NULL || p->touched == NULL) return false;
    for (size_t v = 0; v < p->value_count; v++) {
        size_t twin = value_of(p, p->values[v].name);
        if (twin != NONE) {
            p->values[twin].unknown = p->values[v].unknown = true;
            continue;
        }
        size_t s = name_hash(p->values[v].name) & p->slot_mask;
        while (p->slots[s] != 0) s = (s + 1) & p->slot_mask;
        p->slots[s] = v + 1;
    }
    return true;
}

static void read_liveness(Plan *p)
{
    const MIRRoutine *r = p->r;
    for (size_t b = 0; b < r->block_count; b++) {
        const MIRBasicBlock *block = &r->blocks[b];
        for (size_t i = 0; i < block->live_in_name_count; i++) {
            size_t v = value_of(p, block->live_in_names[i]);
            if (v != NONE) *state_at(p, b, v) |= LIVE_IN;
        }
        for (size_t i = 0; i < block->live_out_name_count; i++) {
            size_t v = value_of(p, block->live_out_names[i]);
            if (v != NONE) *state_at(p, b, v) |= LIVE_OUT;
        }
    }
}

static void answer(Plan *p, const ASTNode *name, MIRValueUse use)
{
    if (name == NULL || name->type != AST_IDENTIFIER || use == MIR_VALUE_USE_UNKNOWN) return;
    size_t b = binding_of(p, ast_identifier_binding_syntax_id(name));
    if (b == NONE) return;
    p->bindings[b].answered++;
    p->bindings[b].changed |= use == MIR_VALUE_USE_HOLD;
    p->bindings[b].kept |= use == MIR_VALUE_USE_KEPT;
}

static void visit(ASTNode *node, void *context)
{
    Plan *p = context;
    if (!mir_value_node_is_plain(node)) p->opaque = true;
    if (node->type == AST_IDENTIFIER) {
        size_t b = binding_of(p, ast_identifier_binding_syntax_id(node));
        if (b != NONE) p->bindings[b].named++;
    } else if (node->type == AST_ARRAY_ACCESS) {
        answer(p, ast_array_access_array(node), MIR_VALUE_USE_READ);
    } else if (ast_parallel_is_join_form(node)) {
        answer(p, ast_parallel_join_collection(node), MIR_VALUE_USE_READ);
    } else if (node->type == AST_CALL) {
        for (size_t i = 0; i < ast_call_arg_count(node); i++) {
            const ASTNode *argument = ast_call_argument(node, i);
            if (argument != NULL && argument->type == AST_IDENTIFIER &&
                binding_of(p, ast_identifier_binding_syntax_id(argument)) != NONE)
                answer(p, argument, mir_value_call_use(p->r, p->reading, node, i));
        }
    }
}

static size_t touched_value(const Plan *p, size_t binding)
{
    size_t found = NONE;
    for (size_t t = 0; t < p->touched_count; t++)
        if (p->values[p->touched[t]].binding == binding) {
            if (found != NONE) return NONE;
            found = p->touched[t];
        }
    return found;
}

static bool reads_loop_source(const MIRInstruction *inst)
{
    return inst->kind == MIR_INST_LOOP_INIT ||
        (inst->kind == MIR_INST_BRANCH && inst->branch_shape == MIR_BRANCH_FOR_IN);
}

/* The name that is the whole expression: a return and a let hand the value
 * on, a loop reads it. Anywhere else the place it is stored in keeps it. */
static void read_root(Plan *p, const MIRInstruction *inst, const ASTNode *root, size_t block)
{
    if (root == NULL || root->type != AST_IDENTIFIER) return;
    size_t b = binding_of(p, ast_identifier_binding_syntax_id(root));
    if (b == NONE) return;
    size_t v = touched_value(p, b);
    if (v == NONE) return;
    if (reads_loop_source(inst)) {
        p->bindings[b].answered++;
    } else if (p->bindings[b].is_slice) {
        return;
    } else if (inst->kind == MIR_INST_RETURN) {
        p->bindings[b].answered++;
        *state_at(p, block, v) |= HANDED_ON;
    } else if (inst->kind == MIR_INST_DEF) {
        size_t d = value_of(p, inst->result_name);
        if (d == NONE || (inst->ast != NULL && inst->ast->type == AST_LET_DECL &&
                          ast_let_is_alias(inst->ast))) return;
        p->bindings[b].answered++;
        p->values[d].let_source = v;
        p->values[d].let_block = block;
    }
}

static void read_birth(Plan *p, const MIRInstruction *inst, ASTNode *const roots[2])
{
    size_t d = inst->kind == MIR_INST_DEF ? value_of(p, inst->result_name) : NONE;
    if (d == NONE) return;
    const Binding *b = &p->bindings[p->values[d].binding];
    const ASTNode *source = mir_value_slice_source(roots[0]);
    if (b->is_slice) {
        size_t at = source ? binding_of(p, ast_identifier_binding_syntax_id(source)) : NONE;
        size_t v = at == NONE ? NONE : touched_value(p, at);
        if (v == NONE) return;
        p->bindings[at].answered++;
        p->values[d].looks_at = v;
        return;
    }
    if (roots[1] != NULL || inst->abi_type_name == NULL ||
        strcmp(inst->abi_type_name, b->type_name) != 0 ||
        (p->values[d].let_source == NONE && !mir_value_is_born(p->r, roots[0], b->type_name)))
        p->values[d].unknown = true;
}

static void settle(Plan *p, const MIRInstruction *inst, size_t block)
{
    for (size_t b = 0; b < p->binding_count; b++) {
        Binding *binding = &p->bindings[b];
        if (binding->named == 0) continue;
        size_t v = touched_value(p, b);
        /* A name the instruction does not list as a use is read at a point
         * liveness knows nothing about. A defer is read by the returns. */
        bool defers = mir_instruction_source_is_defer_stmt(inst);
        bool known = (v != NONE || defers) && binding->named == binding->answered && !p->opaque;
        binding->in_defer |= defers;
        for (size_t at = 0; at < p->value_count; at++) {
            Value *value = &p->values[at];
            if (value->binding != b || (v != NONE && v != at)) continue;
            value->unknown |= !known;
            value->changed |= binding->changed;
            value->kept |= binding->kept;
        }
    }
    for (size_t t = 0; t < p->touched_count; t++) {
        Value *value = &p->values[p->touched[t]];
        bool named = p->bindings[value->binding].named != 0;
        bool at_exit = inst->kind == MIR_INST_RETURN && p->bindings[value->binding].in_defer;
        if (!named && !at_exit && !reads_loop_source(inst)) value->unknown = true;
        for (size_t d = 0; d < p->value_count; d++)
            if (p->values[d].let_source == p->touched[t] && p->values[d].let_block == block &&
                value_of(p, inst->result_name) != d) value->used_after_let = true;
    }
    for (size_t b = 0; b < p->binding_count; b++) {
        p->bindings[b].named = p->bindings[b].answered = 0;
        p->bindings[b].changed = p->bindings[b].kept = false;
    }
}

/* A loop over a collection takes the element at the top of its body, after
 * the edge that enters it. */
static void read_element(Plan *p, size_t block)
{
    const MIRBasicBlock *from = &p->r->blocks[block];
    size_t body = from->has_succ_true ? from->succ_true : NONE;
    for (size_t t = 0; t < p->touched_count; t++) {
        size_t v = p->touched[t];
        if (body >= p->r->block_count || p->r->blocks[body].predecessor_count != 1) {
            p->values[v].unknown = true;
            continue;
        }
        *state_at(p, block, v) |= LIVE_OUT;
        *state_at(p, body, v) |= LIVE_IN;
    }
}

static void read_instruction(Plan *p, const MIRInstruction *inst, size_t block)
{
    ASTNode *roots[2] = {NULL, NULL};
    p->touched_count = 0;
    p->opaque = false;
    p->reading = inst;
    for (size_t u = 0; u < inst->use_count; u++) {
        size_t v = value_of(p, inst->uses[u]);
        bool seen = v == NONE;
        for (size_t t = 0; t < p->touched_count && !seen; t++) seen = p->touched[t] == v;
        if (!seen) p->touched[p->touched_count++] = v;
    }
    if (mir_instruction_source_is_defer_stmt(inst)) roots[0] = mir_defer_part_statement(inst);
    else if (!mir_instruction_executable_roots(p->r, inst, roots, NULL, NULL)) p->opaque = true;
    for (size_t e = 0; e < 2; e++) {
        if (roots[e] == NULL) continue;
        ast_visit_nodes(roots[e], visit, p);
        read_root(p, inst, roots[e], block);
    }
    read_birth(p, inst, roots);
    settle(p, inst, block);
    if (inst->kind == MIR_INST_BRANCH && inst->branch_shape == MIR_BRANCH_FOR_IN)
        read_element(p, block);
}

/* A join takes over what reaches it on each edge. A value that two joins
 * take has two holders. */
static void read_joins(Plan *p, size_t b)
{
    const MIRBasicBlock *block = &p->r->blocks[b];
    for (size_t i = 0; i < block->instruction_count; i++) {
        const MIRInstruction *inst = &block->instructions[i];
        size_t result = inst->kind == MIR_INST_PHI ? value_of(p, inst->result_name) : NONE;
        if (inst->kind != MIR_INST_PHI) continue;
        for (size_t k = 0; k < inst->phi_incoming_count; k++) {
            size_t v = value_of(p, inst->phi_incomings[k].value_name);
            if (v == NONE || result == NONE) {
                if (v != NONE) p->values[v].unknown = true;
                if (result != NONE) p->values[result].unknown = true;
                continue;
            }
            join(p, result, v);
            for (size_t other = 0; other < i; other++) {
                const MIRInstruction *phi = &block->instructions[other];
                for (size_t o = 0; phi->kind == MIR_INST_PHI && o < phi->phi_incoming_count; o++)
                    if (phi->phi_incomings[o].predecessor_block == inst->phi_incomings[k].predecessor_block &&
                        strcmp(phi->phi_incomings[o].value_name, p->values[v].name) == 0)
                        p->values[v].unknown = true;
            }
        }
    }
}

/* `let y = x`: with x done, y takes the storage over; with x still needed,
 * y may only read it. */
static void settle_lets(Plan *p)
{
    for (size_t d = 0; d < p->value_count; d++) {
        size_t v = p->values[d].let_source;
        if (v == NONE) continue;
        size_t block = p->values[d].let_block;
        if (p->values[v].used_after_let || (*state_at(p, block, v) & LIVE_OUT)) {
            p->values[d].looks_at = v;
        } else {
            join(p, d, v);
            *state_at(p, block, v) |= HANDED_ON;
        }
    }
    for (size_t d = 0; d < p->value_count; d++) {
        size_t v = p->values[d].looks_at;
        if (v == NONE) continue;
        Value *view = &p->values[d];
        if (view->unknown || view->joined || view->changed || view->kept ||
            p->values[v].looks_at != NONE) p->values[v].unknown = true;
        for (size_t b = 0; b < p->r->block_count; b++) {
            uint8_t seen = *state_at(p, b, d);
            if (seen & HANDED_ON) p->values[v].unknown = true;
            *state_at(p, b, v) |= seen & (LIVE_IN | LIVE_OUT);
            if ((seen & (LIVE_IN | LIVE_OUT)) && (*state_at(p, b, v) & HANDED_ON))
                p->values[v].unknown = true;
        }
    }
}

static bool dominates(const HIRRoutine *hir, size_t dom, size_t block)
{
    for (size_t fuel = 0; fuel <= hir->cfg.block_count; fuel++) {
        if (block == dom) return true;
        if (block >= hir->cfg.block_count || !hir->cfg.blocks[block].has_immediate_dominator ||
            hir->cfg.blocks[block].immediate_dominator == block) return false;
        block = hir->cfg.blocks[block].immediate_dominator;
    }
    return false;
}

/* A value a local map holds stays until the routine returns, so its birth
 * has to be on the way to every return it can reach. */
static void settle_kept(Plan *p)
{
    const MIRRoutine *r = p->r;
    for (size_t v = 0; v < p->value_count; v++) {
        Value *value = &p->values[v];
        if (!value->kept || value->unknown) continue;
        if (value->joined || value->looks_at != NONE) { value->unknown = true; continue; }
        for (size_t b = 0; b < r->block_count; b++) {
            const MIRBasicBlock *block = &r->blocks[b];
            if (!block->is_reachable || !dominates(r->hir_routine, value->block, b)) continue;
            size_t next[2] = {block->has_succ_true ? block->succ_true : NONE,
                              block->has_succ_false ? block->succ_false : NONE};
            for (size_t s = 0; s < 2; s++) {
                if (next[s] == NONE) continue;
                if (next[s] == value->block || !dominates(r->hir_routine, value->block, next[s]))
                    value->unknown = true;
                else *state_at(p, b, v) |= LIVE_OUT;
            }
            if (b != value->block) *state_at(p, b, v) |= LIVE_IN;
        }
    }
}

/* A value that is still read after a join took it, by its own name or
 * through a view, has two holders as well. */
static void settle_joins(Plan *p, size_t b)
{
    const MIRBasicBlock *block = &p->r->blocks[b];
    for (size_t i = 0; i < block->instruction_count; i++) {
        const MIRInstruction *inst = &block->instructions[i];
        for (size_t k = 0; inst->kind == MIR_INST_PHI && k < inst->phi_incoming_count; k++) {
            size_t v = value_of(p, inst->phi_incomings[k].value_name);
            if (v != NONE && (*state_at(p, b, v) & LIVE_IN)) p->values[v].unknown = true;
        }
    }
}

static void settle_groups(Plan *p)
{
    const MIRRoutine *r = p->r;
    for (size_t b = 0; b < r->block_count; b++) {
        const MIRBasicBlock *block = &r->blocks[b];
        settle_joins(p, b);
        size_t abnormal[3] = {block->has_cleanup_succ ? block->cleanup_succ : NONE,
                              block->has_rollback_succ ? block->rollback_succ : NONE,
                              block->has_invalidation_succ ? block->invalidation_succ : NONE};
        for (size_t v = 0; v < p->value_count; v++) {
            if (b == r->entry_block && (*state_at(p, b, v) & LIVE_IN)) p->values[v].unknown = true;
            for (size_t a = 0; a < 3; a++)
                if (abnormal[a] < r->block_count && (*state_at(p, abnormal[a], v) & LIVE_IN))
                    p->values[v].unknown = true;
        }
    }
    for (size_t v = 0; v < p->value_count; v++) {
        const Value *value = &p->values[v];
        bool owns = !p->bindings[value->binding].is_slice && value->looks_at == NONE;
        if (value->unknown || !owns) p->values[group_of(p, v)].unknown = true;
    }
}

static bool owned(Plan *p, size_t v)
{
    return !p->values[group_of(p, v)].unknown;
}

static bool plan_routine(Plan *p, const MIRRoutine *r)
{
    *p = (Plan){.r = r};
    if (!routine_has_plan(r)) return true;
    if (!collect_bindings(p)) return false;
    if (p->binding_count == 0) return true;
    if (!collect_values(p)) return false;
    if (p->value_count == 0) return true;
    read_liveness(p);
    for (size_t b = 0; b < r->block_count; b++) {
        const MIRBasicBlock *block = &r->blocks[b];
        if (!block->is_reachable) continue;
        for (size_t i = 0; i < block->instruction_count; i++)
            if (block->instructions[i].kind != MIR_INST_PHI &&
                !mir_value_release_planned(&block->instructions[i]))
                read_instruction(p, &block->instructions[i], b);
        read_joins(p, b);
    }
    settle_lets(p);
    settle_kept(p);
    settle_groups(p);
    return true;
}

/* Every return hands the caller storage nothing else holds. */
static bool returns_owned(Plan *p)
{
    const MIRRoutine *r = p->r;
    size_t returns = 0;
    if (!routine_has_plan(r) || mir_value_release_row(r->return_type_name) == NULL) return false;
    for (size_t b = 0; b < r->block_count; b++) {
        const MIRBasicBlock *block = &r->blocks[b];
        if (!block->is_reachable) continue;
        for (size_t i = 0; i < block->instruction_count; i++) {
            const MIRInstruction *inst = &block->instructions[i];
            if (inst->kind != MIR_INST_RETURN) continue;
            returns++;
            if (mir_value_is_born(r, inst->expr0, r->return_type_name)) continue;
            size_t binding = inst->expr0 != NULL && inst->expr0->type == AST_IDENTIFIER
                ? binding_of(p, ast_identifier_binding_syntax_id(inst->expr0)) : NONE;
            bool held = false;
            for (size_t v = 0; binding != NONE && v < p->value_count; v++)
                if (p->values[v].binding == binding && (*state_at(p, b, v) & HANDED_ON))
                    held = owned(p, v);
            if (!held || strcmp(p->bindings[binding].type_name, r->return_type_name) != 0) return false;
        }
    }
    return returns != 0;
}

bool mir_value_release_planned(const MIRInstruction *inst)
{
    const MIRResourceRuntimeRow *row = mir_collection_retirement_runtime_row(inst);
    return row != NULL && mir_value_release_row(row->abi_type_name) != NULL;
}

static bool join_takes(const MIRBasicBlock *to, size_t from, const char *name)
{
    for (size_t i = 0; i < to->instruction_count; i++) {
        const MIRInstruction *inst = &to->instructions[i];
        for (size_t k = 0; inst->kind == MIR_INST_PHI && k < inst->phi_incoming_count; k++)
            if (inst->phi_incomings[k].predecessor_block == from &&
                strcmp(inst->phi_incomings[k].value_name, name) == 0) return true;
    }
    return false;
}

static bool is_return_block(const MIRBasicBlock *block)
{
    for (size_t i = 0; i < block->instruction_count; i++)
        if (block->instructions[i].kind == MIR_INST_RETURN) return true;
    return false;
}

/* Put each release on its edge, or count the ones already there. */
static bool place(Plan *p, bool issue, size_t *expected)
{
    MIRRoutine *r = (MIRRoutine *)p->r;
    for (size_t b = 0; b < r->block_count && p->value_count != 0; b++) {
        if (!r->blocks[b].is_reachable) continue;
        size_t next[2] = {r->blocks[b].has_succ_true ? r->blocks[b].succ_true : NONE,
                          r->blocks[b].has_succ_false ? r->blocks[b].succ_false : NONE};
        bool returns = is_return_block(&r->blocks[b]);
        for (size_t v = 0; v < p->value_count; v++) {
            const Value *value = &p->values[v];
            const Binding *binding = &p->bindings[value->binding];
            uint8_t state = *state_at(p, b, v);
            if (!owned(p, v) || (state & HANDED_ON) ||
                (!(state & LIVE_IN) && value->block != b)) continue;
            if (returns && !mir_record_value_release(r, b, binding->syntax_id, value->name, SIZE_MAX,
                    issue, expected, &binding->release)) return false;
            for (size_t s = 0; s < 2 && !returns; s++) {
                if (next[s] >= r->block_count || (s == 1 && next[1] == next[0]) ||
                    (*state_at(p, next[s], v) & LIVE_IN) ||
                    join_takes(&r->blocks[next[s]], b, value->name)) continue;
                if (!mir_record_value_release(r, b, binding->syntax_id, value->name, next[s],
                        issue, expected, &binding->release)) return false;
            }
        }
    }
    return true;
}

static size_t planned_count(const MIRRoutine *r)
{
    size_t count = 0;
    for (size_t b = 0; b < r->block_count; b++)
        for (size_t i = 0; i < r->blocks[b].instruction_count; i++)
            count += mir_value_release_planned(&r->blocks[b].instructions[i]);
    return count;
}

static bool fail(const MIRRoutine *r, char **error)
{
    if (error != NULL && *error == NULL)
        *error = mir_strdup_fmt("MIR value releases of '%s' are missing, stale, or inconsistent",
            r != NULL && r->name != NULL ? r->name : "(anonymous)");
    return false;
}

/* A call result is the caller's when every return of the callee hands over
 * storage of its own. Start from every function that could, and take away
 * the ones whose returns do not hold up until nothing changes. */
static bool settle_results(MIRProgram *mir)
{
    for (size_t i = 0; i < mir->routine_count; i++)
        mir->routines[i].returns_owned_value = routine_has_plan(&mir->routines[i]) &&
            !mir->routines[i].ast->is_async_decl && mir_value_release_row(mir->routines[i].return_type_name) != NULL;
    for (bool changed = true; changed;) {
        changed = false;
        for (size_t i = 0; i < mir->routine_count; i++) {
            Plan p;
            if (!mir->routines[i].returns_owned_value) continue;
            bool made = plan_routine(&p, &mir->routines[i]);
            bool holds = made && returns_owned(&p);
            plan_free(&p);
            if (!made) return false;
            changed |= !holds;
            mir->routines[i].returns_owned_value = holds;
        }
    }
    return true;
}

bool mir_plan_value_releases(MIRProgram *mir, char **error)
{
    if (mir == NULL || !settle_results(mir)) return fail(NULL, error);
    for (size_t i = 0; i < mir->routine_count; i++) {
        MIRRoutine *r = &mir->routines[i];
        size_t expected = 0;
        Plan p = {0};
        bool valid = planned_count(r) == 0 && plan_routine(&p, r) && place(&p, true, &expected);
        plan_free(&p);
        if (!valid || (expected != 0 && !mir_recompute_analysis(r))) return fail(r, error);
    }
    return true;
}

bool mir_validate_value_releases(const MIRRoutine *r, char **error)
{
    size_t expected = 0;
    Plan p;
    if (r == NULL) return fail(r, error);
    bool valid = plan_routine(&p, r) && place(&p, false, &expected) &&
        expected == planned_count(r) && (!r->returns_owned_value || returns_owned(&p));
    plan_free(&p);
    return valid || fail(r, error);
}
