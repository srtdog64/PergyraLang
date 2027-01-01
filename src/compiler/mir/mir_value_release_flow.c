/* Which local values own their storage, and where each is last needed.
 *
 * A value owns its storage when the storage was made for it and every use of
 * that value is known to leave it there. A use nobody can answer for stops
 * the release of that value and of the values joined with it. It never stops
 * another one.
 *
 * A join and `let y = x` after the last use of x hand the storage on, so the
 * values they connect share one answer. `let y = x` with x still in use, and
 * a slice of x, only look at it, and x stays until both are done.
 *
 * A text can also be a literal, a field or a parameter, whose storage is not
 * the value's own. Where such a text shares an answer with one that was made
 * here, it gets a copy of its own. */

#include "mir_value_release_internal.h"

#include <stdlib.h>
#include <string.h>

#include "../../common/string_compat.h"
#include "../hir/hir_cfg.h"
#include "mir_abi_layout.h"
#include "mir_base_helpers.h"
#include "mir_branch_source_facts.h"
#include "mir_call_fact.h"
#include "mir_loop_collection_cleanup.h"
#include "mir_source_emit_predicates.h"

#define NONE MIR_VALUE_NONE
#define group_of mir_value_plan_group
#define LIVE_IN MIR_VALUE_LIVE_IN
#define LIVE_OUT MIR_VALUE_LIVE_OUT
#define HANDED_ON MIR_VALUE_HANDED_ON
typedef MIRValuePlan Plan;
typedef MIRValueBinding Binding;
typedef MIRValueRow Value;
typedef MIRValueStore Store;

void mir_value_plan_free(Plan *p)
{
    free(p->bindings);
    free(p->values);
    free(p->slots);
    free(p->state);
    free(p->touched);
    free(p->stores);
    memset(p, 0, sizeof(*p));
}

static size_t binding_of(const Plan *p, uint32_t syntax_id)
{
    for (size_t b = 0; syntax_id != 0 && b < p->binding_count; b++)
        if (p->bindings[b].syntax_id == syntax_id) return b;
    return NONE;
}

static size_t binding_named(const Plan *p, const ASTNode *node)
{
    return node != NULL && node->type == AST_IDENTIFIER
        ? binding_of(p, ast_identifier_binding_syntax_id(node)) : NONE;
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

uint8_t *mir_value_plan_state(const Plan *p, size_t block, size_t value)
{
    return &p->state[block * p->value_count + value];
}
#define state_at mir_value_plan_state

static bool text_value(const Plan *p, size_t v)
{
    return p->bindings[p->values[v].binding].is_text;
}

size_t mir_value_plan_group(Plan *p, size_t v)
{
    while (p->values[v].group != v) v = p->values[v].group = p->values[p->values[v].group].group;
    return v;
}

static void join(Plan *p, size_t a, size_t b)
{
    p->values[a].joined = p->values[b].joined = true;
    p->values[group_of(p, a)].group = group_of(p, b);
}

bool mir_value_plan_owns(Plan *p, size_t v)
{
    const Value *group = &p->values[group_of(p, v)];
    return !group->unknown && (!text_value(p, v) || group->born);
}

bool mir_value_routine_has_plan(const MIRRoutine *r)
{
    return r->kind == MIR_SCOPE_FUNCTION && r->hir_routine != NULL && r->hir_routine->has_cfg &&
        !r->used_non_cfg_body_fallback && r->blocks != NULL && r->has_liveness &&
        r->ast != NULL && r->ast->type == AST_FUNC_DECL;
}

static bool collect_bindings(Plan *p)
{
    const MIRRoutine *r = p->r;
    bool any = false;
    p->bindings = calloc(r->source_local_type_count + r->param_count + 1, sizeof(*p->bindings));
    if (p->bindings == NULL) return false;
    for (size_t l = 0; l < r->source_local_type_count; l++) {
        const MIRSourceLocalType *local = &r->source_local_types[l];
        if (local->type_name == NULL || local->binding_syntax_id == 0 || local->is_callable) continue;
        Binding *b = &p->bindings[p->binding_count];
        *b = (Binding){.syntax_id = local->binding_syntax_id, .type_name = local->type_name, .param = NONE};
        const MIRResourceRuntimeRow *row = mir_value_release_row(local->type_name);
        if (row != NULL) b->release = *row;
        else if (strncmp(local->type_name, "Slice<", 6) == 0) b->is_slice = true;
        else continue;
        b->is_text = strcmp(local->type_name, "String") == 0;
        any |= row != NULL;
        p->binding_count++;
    }
    for (size_t i = 0; i < r->param_count; i++) {
        const MIRResourceRuntimeRow *row = mir_value_release_row(r->param_type_names[i]);
        if (row == NULL || !mir_value_param_is_text(r, i)) continue;
        p->bindings[p->binding_count++] = (Binding){.syntax_id = r->params[i]->stable_id,
            .type_name = r->param_type_names[i], .release = *row, .is_text = true, .param = i};
        any = true;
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
        .looks_at = NONE, .unknown = unknown};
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
    size_t b = use == MIR_VALUE_USE_UNKNOWN ? NONE : binding_named(p, name);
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
        size_t b = binding_named(p, node);
        if (b != NONE) p->bindings[b].named++;
    } else if (node->type == AST_ARRAY_ACCESS) {
        answer(p, ast_array_access_array(node), MIR_VALUE_USE_READ);
    } else if (ast_parallel_is_join_form(node)) {
        answer(p, ast_parallel_join_collection(node), MIR_VALUE_USE_READ);
    } else if (node->type == AST_BINARY) {
        if (mir_value_operand_is_read(p->r, node, 0))
            answer(p, mir_value_text_source(p->r, ast_binary_left(node)), MIR_VALUE_USE_READ);
        if (mir_value_operand_is_read(p->r, node, 1))
            answer(p, mir_value_text_source(p->r, ast_binary_right(node)), MIR_VALUE_USE_READ);
    } else if (node->type == AST_CALL) {
        for (size_t i = 0; i < ast_call_arg_count(node); i++) {
            const ASTNode *argument = mir_value_text_source(p->r, ast_call_argument(node, i));
            size_t b = binding_named(p, argument);
            if (b != NONE) answer(p, argument,
                mir_value_call_use(p->r, p->reading, node, i, p->bindings[b].is_text));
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

/* The instruction reads the text the caller passed, before any assignment
 * to the parameter gave it a value of its own. A parameter that is never
 * assigned has no versions, so its reads are not listed as uses. */
static bool reads_passed_text(const Plan *p, size_t binding)
{
    const char *name = p->r->params[p->bindings[binding].param]->name;
    size_t length = name ? strlen(name) : 0;
    bool assigned = false;
    for (size_t t = 0; t < p->touched_count; t++)
        if (p->values[p->touched[t]].binding == binding) return false;
    for (size_t v = 0; v < p->value_count && !assigned; v++) assigned = p->values[v].binding == binding;
    if (!assigned) return true;
    for (size_t u = 0; name != NULL && u < p->reading->use_count; u++) {
        const char *use = p->reading->uses[u];
        if (strncmp(use, name, length) == 0 && (use[length] == '\0' || strcmp(use + length, ".0") == 0))
            return true;
    }
    return false;
}

static bool reads_loop_source(const MIRInstruction *inst)
{
    return inst->kind == MIR_INST_LOOP_INIT ||
        (inst->kind == MIR_INST_BRANCH && inst->branch_shape == MIR_BRANCH_FOR_IN);
}

static Store *add_store(Plan *p, const MIRInstruction *inst, size_t block)
{
    if (p->store_count == p->store_capacity) {
        size_t next = p->store_capacity ? p->store_capacity * 2 : 16;
        Store *grown = realloc(p->stores, next * sizeof(*grown));
        if (grown == NULL) return NULL;
        p->stores = grown;
        p->store_capacity = next;
    }
    Store *s = &p->stores[p->store_count++];
    *s = (Store){.inst = inst, .block = block, .value = NONE, .from = NONE, .param = NONE};
    return s;
}

/* The expression a new or replaced value takes. Storage that is neither new
 * nor taken over from another value belongs to somebody else. */
static bool read_store(Plan *p, const MIRInstruction *inst, ASTNode *const roots[2], size_t block)
{
    size_t d = inst->kind == MIR_INST_DEF ? value_of(p, inst->result_name) : NONE;
    size_t target = inst->kind == MIR_INST_ASSIGN ? binding_named(p, roots[0]) : NONE;
    bool returns = inst->kind == MIR_INST_RETURN && roots[0] != NULL;
    const ASTNode *source = roots[0];
    const char *type = returns ? p->r->return_type_name : NULL;
    if (target != NONE) {
        d = touched_value(p, target);
        if (d == NONE || roots[1] == NULL || inst->ast == NULL || inst->ast->type != AST_ASSIGNMENT ||
            ast_assignment_operation(inst->ast) != AST_ASSIGN_SET) return true;
        source = roots[1];
        p->bindings[target].answered++;
        p->bindings[target].replaced = true;
    } else if (d != NONE) {
        const Binding *b = &p->bindings[p->values[d].binding];
        if (b->is_slice) {
            const ASTNode *whole = mir_value_slice_source(source);
            size_t at = whole ? binding_of(p, ast_identifier_binding_syntax_id(whole)) : NONE;
            size_t v = at == NONE ? NONE : touched_value(p, at);
            if (v == NONE) return true;
            p->bindings[at].answered++;
            p->values[d].looks_at = v;
            return true;
        }
        if (roots[1] != NULL || inst->abi_type_name == NULL ||
            strcmp(inst->abi_type_name, b->type_name) != 0) {
            p->values[d].unknown = true;
            return true;
        }
    } else if (!returns) {
        return true;
    }
    if (d != NONE) type = p->bindings[p->values[d].binding].type_name;
    Store *s = add_store(p, inst, block);
    if (s == NULL) return false;
    s->source = source;
    s->value = d;
    s->in_place = target != NONE;
    source = mir_value_text_source(p->r, source);
    s->born = type != NULL && mir_value_is_born(p->r, source, type);
    size_t b = binding_named(p, source);
    bool alias = inst->kind == MIR_INST_DEF && inst->ast != NULL &&
        inst->ast->type == AST_LET_DECL && ast_let_is_alias(inst->ast);
    if (b != NONE && !p->bindings[b].is_slice && !alias &&
        (returns || strcmp(p->bindings[b].type_name, type) == 0)) s->from = touched_value(p, b);
    if (b != NONE && p->bindings[b].param != NONE && reads_passed_text(p, b)) {
        s->param = b;
        p->bindings[b].answered++;
    }
    if (returns && b == NONE && type != NULL && strcmp(type, "String") == 0)
        s->born |= (pgy_string_site(p->r->program->string_lifetime, ast_node_stable_id(source)) &
            PGY_STRING_HANDED_ON) != 0;
    if (s->from != NONE) {
        p->bindings[b].answered++;
        if (returns) *state_at(p, block, s->from) |= HANDED_ON;
    } else if (d != NONE && !s->born && !text_value(p, d)) {
        p->values[d].unknown = true;
    }
    return true;
}

static void settle(Plan *p, const MIRInstruction *inst, size_t block)
{
    for (size_t b = 0; b < p->binding_count; b++) {
        Binding *binding = &p->bindings[b];
        if (binding->named == 0) continue;
        if (binding->param != NONE) {
            binding->escapes |= binding->named != binding->answered || p->opaque;
            if (reads_passed_text(p, b)) continue;
        }
        size_t v = touched_value(p, b);
        /* A name the instruction does not list as a use is read at a point
         * liveness knows nothing about. A defer is read by the returns. */
        bool defers = mir_instruction_source_is_defer_stmt(inst);
        bool known = (v != NONE || defers) && binding->named == binding->answered && !p->opaque &&
            !(binding->replaced && binding->changed);
        binding->in_defer |= defers;
        for (size_t at = 0; at < p->value_count; at++) {
            Value *value = &p->values[at];
            if (value->binding != b || (v != NONE && v != at)) continue;
            value->unknown |= !known;
            value->changed |= binding->changed;
            value->kept |= binding->kept;
            value->replaced |= binding->replaced;
        }
    }
    for (size_t t = 0; t < p->touched_count; t++) {
        Value *value = &p->values[p->touched[t]];
        bool named = p->bindings[value->binding].named != 0;
        bool at_exit = inst->kind == MIR_INST_RETURN && p->bindings[value->binding].in_defer;
        if (!named && !at_exit && !reads_loop_source(inst)) value->unknown = true;
        for (size_t k = 0; k < p->store_count; k++)
            if (p->stores[k].from == p->touched[t] && p->stores[k].block == block &&
                p->stores[k].inst != inst) p->stores[k].used_after = true;
    }
    for (size_t b = 0; b < p->binding_count; b++) {
        p->bindings[b].named = p->bindings[b].answered = 0;
        p->bindings[b].changed = p->bindings[b].kept = p->bindings[b].replaced = false;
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

static bool read_instruction(Plan *p, const MIRInstruction *inst, size_t block)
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
        size_t b = binding_named(p, roots[e]);
        if (b != NONE && touched_value(p, b) != NONE && reads_loop_source(inst))
            p->bindings[b].answered++;
    }
    if (!read_store(p, inst, roots, block)) return false;
    settle(p, inst, block);
    if (inst->kind == MIR_INST_BRANCH && inst->branch_shape == MIR_BRANCH_FOR_IN)
        read_element(p, block);
    return true;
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

/* Whether another name reads the storage of v through v, before the store
 * at `k` or after it. */
static bool is_viewed(const Plan *p, size_t k, size_t v)
{
    for (size_t d = 0; d < p->value_count; d++)
        if (p->values[d].looks_at == v) return true;
    for (size_t o = 0; o < p->store_count; o++)
        if (o != k && p->stores[o].from == v && p->stores[o].value != NONE) return true;
    return false;
}

/* `let y = x`: with x done, y takes the storage over; with x still needed,
 * or read by a third name, y may only read it. */
static void settle_lets(Plan *p)
{
    for (size_t k = 0; k < p->store_count; k++) {
        Store *s = &p->stores[k];
        if (s->from == NONE || s->value == NONE) continue;
        uint8_t *at = state_at(p, s->block, s->from);
        if (!s->used_after && !(*at & LIVE_OUT) && s->from != s->value && !is_viewed(p, k, s->from)) {
            join(p, s->value, s->from);
            *at |= HANDED_ON;
        } else if (!s->in_place) {
            p->values[s->value].looks_at = s->from;
        } else if (text_value(p, s->value)) {
            s->alias = true;
        } else {
            p->values[s->value].unknown = p->values[s->from].unknown = true;
        }
    }
}

static bool join_takes(const Plan *p, size_t b, size_t v)
{
    const MIRBasicBlock *block = &p->r->blocks[b];
    for (size_t i = 0; i < block->instruction_count; i++) {
        const MIRInstruction *inst = &block->instructions[i];
        for (size_t k = 0; inst->kind == MIR_INST_PHI && k < inst->phi_incoming_count; k++)
            if (value_of(p, inst->phi_incomings[k].value_name) == v) return true;
    }
    return false;
}

/* A view keeps the value it looks at until both are done. Where it cannot,
 * a text takes a copy, and an Array stops the release of what it sees. */
static void settle_views(Plan *p)
{
    for (size_t d = 0; d < p->value_count; d++) {
        size_t v = p->values[d].looks_at;
        if (v == NONE) continue;
        Value *view = &p->values[d];
        bool sound = !view->unknown && !view->joined && !view->changed && !view->kept &&
            !view->replaced && p->values[v].looks_at == NONE && !p->values[v].replaced;
        bool ends = true;
        for (size_t b = 0; b < p->r->block_count; b++) {
            uint8_t seen = *state_at(p, b, d);
            if (seen & HANDED_ON) ends = false;
            if ((seen & (LIVE_IN | LIVE_OUT)) && (*state_at(p, b, v) & HANDED_ON)) ends = false;
            if ((seen & LIVE_IN) && join_takes(p, b, v)) ends = false;
        }
        if (!sound || !ends) {
            Store *s = NULL;
            for (size_t k = 0; k < p->store_count && s == NULL; k++)
                if (p->stores[k].value == d && !p->stores[k].in_place) s = &p->stores[k];
            if (text_value(p, d) && s != NULL) {
                s->alias = true;
                view->looks_at = NONE;
                continue;
            }
            p->values[v].unknown = true;
        }
        for (size_t b = 0; b < p->r->block_count; b++)
            *state_at(p, b, v) |= *state_at(p, b, d) & (LIVE_IN | LIVE_OUT);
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
        if (value->joined || value->replaced || value->looks_at != NONE) { value->unknown = true; continue; }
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

static void settle_groups(Plan *p)
{
    const MIRRoutine *r = p->r;
    for (size_t b = 0; b < r->block_count; b++) {
        const MIRBasicBlock *block = &r->blocks[b];
        size_t abnormal[3] = {block->has_cleanup_succ ? block->cleanup_succ : NONE,
                              block->has_rollback_succ ? block->rollback_succ : NONE,
                              block->has_invalidation_succ ? block->invalidation_succ : NONE};
        for (size_t v = 0; v < p->value_count; v++) {
            if (b == r->entry_block && (*state_at(p, b, v) & LIVE_IN)) p->values[v].unknown = true;
            /* Still read after a join took it: two holders. */
            if ((*state_at(p, b, v) & LIVE_IN) && join_takes(p, b, v)) p->values[v].unknown = true;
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
    /* A copy of a text that is released here is a birth as well. */
    for (bool changed = true; changed;) {
        changed = false;
        for (size_t k = 0; k < p->store_count; k++) {
            Store *s = &p->stores[k];
            if (s->value == NONE) continue;
            while (s->alias && p->values[s->from].looks_at != NONE) s->from = p->values[s->from].looks_at;
            Value *group = &p->values[group_of(p, s->value)];
            if (group->born || !(s->born || (s->alias && mir_value_plan_owns(p, s->from)))) continue;
            group->born = changed = true;
        }
    }
}

bool mir_value_plan_make(Plan *p, const MIRRoutine *r)
{
    *p = (Plan){.r = r};
    if (!mir_value_routine_has_plan(r)) return true;
    if (!collect_bindings(p)) return false;
    bool makes = mir_value_release_row(r->return_type_name) != NULL;
    if (p->binding_count == 0 && !makes) return true;
    if (!collect_values(p)) return false;
    if (p->value_count == 0 && p->binding_count == 0 && !makes) return true;
    read_liveness(p);
    for (size_t b = 0; b < r->block_count; b++) {
        const MIRBasicBlock *block = &r->blocks[b];
        if (!block->is_reachable) continue;
        for (size_t i = 0; i < block->instruction_count; i++)
            if (block->instructions[i].kind != MIR_INST_PHI &&
                !mir_value_release_planned(&block->instructions[i]) &&
                !read_instruction(p, &block->instructions[i], b)) return false;
        read_joins(p, b);
    }
    settle_lets(p);
    settle_views(p);
    settle_kept(p);
    settle_groups(p);
    return true;
}
