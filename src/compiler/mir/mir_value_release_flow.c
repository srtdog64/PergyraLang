/* Which local values own their storage, and where each is last needed.
 *
 * A value owns its storage when the storage was made for it and every use of
 * that value is known to leave it there. A use nobody can answer for stops
 * the release of that value and of the values joined with it. It never stops
 * another one.
 *
 * A join and `let y = x` after the last use of x hand the storage on, so the
 * values they connect share one answer. `let y = x` with x still in use,
 * `let n = r.name`, and a slice of x only look at it, and it stays until all
 * of them are done.
 *
 * What goes into a place that is released has to be the place's own: it is
 * new, or handed over by a local that is done with it, or copied. What goes
 * into a place nobody releases stays with whoever holds the place. */

#include "mir_value_release_internal.h"

#include <stdlib.h>
#include <string.h>

#include "../hir/hir_cfg.h"

#define NONE MIR_VALUE_NONE
#define group_of mir_value_plan_group
#define state_at mir_value_plan_state
#define owned mir_value_plan_owns
#define LIVE_IN MIR_VALUE_LIVE_IN
#define LIVE_OUT MIR_VALUE_LIVE_OUT
#define HANDED_ON MIR_VALUE_HANDED_ON
typedef MIRValuePlan Plan;
typedef MIRValueBinding Binding;
typedef MIRValueRow Value;
typedef MIRValueStore Store;
typedef MIRValuePart Part;
typedef MIRValueSight Sight;

void mir_value_plan_free(Plan *p)
{
    free(p->bindings);
    free(p->values);
    free(p->slots);
    free(p->state);
    free(p->touched);
    free(p->stores);
    free(p->parts);
    free(p->sights);
    free(p->lent);
    free(p->made);
    free(p->passed);
    memset(p, 0, sizeof(*p));
}

static bool text_value(const Plan *p, size_t v)
{
    return p->bindings[p->values[v].binding].is_text;
}

bool mir_value_plan_owns(Plan *p, size_t v)
{
    const Value *group = &p->values[group_of(p, v)];
    return !group->unknown && !group->shared && group->born;
}

bool mir_value_store_is_owned(Plan *p, const Store *s)
{
    if (s->value != NONE) return owned(p, s->value);
    if (s->place == NONE) return p->r->returns_owned_value;
    return s->place_value != NONE ? owned(p, s->place_value)
        : (p->r->params_lose >> p->bindings[s->place].param) & 1;
}

bool mir_value_store_hands_over(Plan *p, const Store *s)
{
    return s->value == NONE && s->place == NONE && s->from != NONE && !s->within &&
        (*state_at(p, s->block, s->from) & HANDED_ON) && owned(p, s->from) &&
        strcmp(p->bindings[p->values[s->from].binding].type_name, p->r->return_type_name) == 0;
}

bool mir_value_store_copies(Plan *p, const Store *s)
{
    if (s->born || s->place != NONE) return false;
    if (s->value == NONE) return p->r->returns_owned_value && !mir_value_store_hands_over(p, s);
    if (s->alias) return s->from == NONE || owned(p, s->from) || owned(p, s->value);
    return s->from == NONE && owned(p, s->value);
}

bool mir_value_part_copies(Plan *p, const Part *part)
{
    return !part->born && !part->moves && mir_value_store_is_owned(p, &p->stores[part->store]);
}

/* What keeps looking into the value has to take a copy. */
bool mir_value_made_is_released(Plan *p, const MIRValueMade *made)
{
    return made->store == NONE || (made->part != NONE ? mir_value_part_copies(p, &p->parts[made->part])
                                                      : mir_value_store_copies(p, &p->stores[made->store]));
}

void mir_value_leave_whole(Plan *p, const ASTNode *call)
{
    for (size_t k = 0; k < p->passed_count; k++)
        if (p->passed[k].call == call) p->passed[k].value = p->passed[k].param = NONE;
}

/* The value at the far end of the views. */
static size_t root_of(const Plan *p, size_t v)
{
    while (v != NONE && p->values[v].looks_at != NONE) v = p->values[v].looks_at;
    return v;
}

static void lose(Plan *p, size_t v)
{
    if (v == NONE) return;
    p->values[v].unknown = p->values[group_of(p, v)].unknown = true;
    v = root_of(p, v);
    p->values[v].unknown = p->values[group_of(p, v)].unknown = true;
}

static void count_readers(Plan *p)
{
    for (size_t d = 0; d < p->value_count; d++)
        if (p->values[d].looks_at != NONE) p->values[p->values[d].looks_at].readers++;
    for (size_t k = 0; k < p->store_count; k++)
        if (p->stores[k].from != NONE && p->stores[k].value != NONE)
            p->values[p->stores[k].from].readers++;
}

/* `let y = x`: with x done, y takes the storage over; with x still needed,
 * or read by a third name, y may only read it. */
static void settle_lets(Plan *p)
{
    count_readers(p);
    for (size_t v = 0; v < p->value_count; v++) p->values[group_of(p, v)].shared |= p->values[v].shared;
    for (size_t k = 0; k < p->store_count; k++) {
        Store *s = &p->stores[k];
        if (s->from == NONE || s->value == NONE) continue;
        bool done = !s->within && !s->used_after && s->from != s->value && !p->values[group_of(p, s->from)].shared &&
            p->values[s->from].readers == 1 && !(*state_at(p, s->block, s->from) & LIVE_OUT);
        if (done) continue;
        if (s->in_place) s->alias = true;
        else p->values[s->value].looks_at = s->from;
    }
    /* A name made from a view looks where the view looks. */
    for (bool changed = true; changed;) {
        changed = false;
        for (size_t k = 0; k < p->store_count; k++) {
            Store *s = &p->stores[k];
            if (s->from == NONE || s->value == NONE || s->alias ||
                p->values[s->from].looks_at == NONE || p->values[s->value].looks_at != NONE) continue;
            if (s->in_place) s->alias = true;
            else p->values[s->value].looks_at = s->from;
            changed = true;
        }
    }
    for (size_t k = 0; k < p->store_count; k++) {
        Store *s = &p->stores[k];
        if (s->from == NONE || s->value == NONE || s->alias) continue;
        if (p->values[s->value].looks_at != NONE) {
            /* A view that is assigned again takes copies from then on. */
            s->alias = s->in_place;
            continue;
        }
        p->values[s->value].joined = p->values[s->from].joined = true;
        p->values[group_of(p, s->value)].group = group_of(p, s->from);
        *state_at(p, s->block, s->from) |= HANDED_ON;
    }
}

static bool join_takes(const Plan *p, size_t b, size_t v)
{
    const MIRBasicBlock *block = &p->r->blocks[b];
    for (size_t i = 0; i < block->instruction_count; i++) {
        const MIRInstruction *inst = &block->instructions[i];
        for (size_t k = 0; inst->kind == MIR_INST_PHI && k < inst->phi_incoming_count; k++)
            if (strcmp(inst->phi_incomings[k].value_name, p->values[v].name) == 0) return true;
    }
    return false;
}

static Store *store_of(Plan *p, size_t v)
{
    for (size_t k = 0; k < p->store_count; k++)
        if (p->stores[k].value == v && !p->stores[k].in_place) return &p->stores[k];
    return NULL;
}

/* A view keeps the value it looks at until both are done. Where it cannot,
 * it takes a copy, or, kept by somebody else, stops the release of what it
 * sees. Views of views come after the ones they look through. */
static void settle_view(Plan *p, bool *seen, size_t d)
{
    Value *view = &p->values[d];
    if (seen[d] || view->looks_at == NONE) return;
    seen[d] = true;
    settle_view(p, seen, view->looks_at);
    size_t v = root_of(p, view->looks_at);
    view->looks_at = v;
    bool sound = !view->unknown && !view->joined && !view->changed && !view->kept &&
        !view->replaced && !view->loses && !p->values[v].replaced && !p->values[v].loses;
    for (size_t b = 0; sound && b < p->r->block_count; b++)
        if ((*state_at(p, b, d) & LIVE_IN) && join_takes(p, b, v)) sound = false;
    Store *s = sound ? NULL : store_of(p, d);
    if (s != NULL && (!view->unknown || text_value(p, d))) {
        s->alias = true;
        s->from = v;
        view->looks_at = NONE;
        return;
    }
    if (!sound) p->values[v].unknown = true;
    for (size_t b = 0; b < p->r->block_count; b++)
        *state_at(p, b, v) |= *state_at(p, b, d) & (LIVE_IN | LIVE_OUT);
}

static bool settle_views(Plan *p)
{
    bool *seen = calloc(p->value_count + 1, sizeof(*seen));
    if (seen == NULL) return false;
    for (size_t d = 0; d < p->value_count; d++) settle_view(p, seen, d);
    free(seen);
    for (size_t k = 0; k < p->store_count; k++) {
        const Store *s = &p->stores[k];
        if (s->inst->kind == MIR_INST_RETURN && s->from != NONE && !s->within &&
            p->values[s->from].looks_at == NONE) *state_at(p, s->block, s->from) |= HANDED_ON;
    }
    return true;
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

/* The flags of a group are those of all its values. */
static void gather_groups(Plan *p)
{
    const MIRRoutine *r = p->r;
    for (size_t b = 0; b < r->block_count; b++) {
        const MIRBasicBlock *block = &r->blocks[b];
        size_t abnormal[3] = {block->has_cleanup_succ ? block->cleanup_succ : NONE,
                              block->has_rollback_succ ? block->rollback_succ : NONE,
                              block->has_invalidation_succ ? block->invalidation_succ : NONE};
        for (size_t v = 0; v < p->value_count; v++) {
            bool entry = b == r->entry_block && (*state_at(p, b, v) & LIVE_IN);
            /* Still read after a join took it: two holders. */
            entry |= (*state_at(p, b, v) & LIVE_IN) && join_takes(p, b, v);
            for (size_t a = 0; a < 3; a++)
                entry |= abnormal[a] < r->block_count && (*state_at(p, abnormal[a], v) & LIVE_IN);
            p->values[v].unknown |= entry;
        }
    }
    for (size_t v = 0; v < p->value_count; v++) {
        const Value *value = &p->values[v];
        const Binding *binding = &p->bindings[value->binding];
        Value *group = &p->values[group_of(p, v)];
        /* A place of the caller's that is assigned whole goes back to it. */
        if (binding->in_out) lose(p, v);
        group->shared |= value->shared;
        group->unknown |= value->unknown || (binding->is_slice && value->looks_at == NONE);
        group->changed |= value->changed;
        group->kept |= value->kept;
        group->replaced |= value->replaced;
        group->loses |= value->loses;
        group->of_params |= value->of_params;
    }
    /* What is changed or kept in the caller's storage is not followed. */
    for (size_t v = 0; v < p->value_count; v++) {
        Value *group = &p->values[v];
        group->unknown |= group->shared && (group->changed || group->kept || group->replaced || group->loses);
    }
}

static bool param_loses(const Plan *p, uint64_t params)
{
    for (size_t b = 0; b < p->binding_count; b++)
        if (p->bindings[b].param != NONE && p->bindings[b].loses &&
            ((params >> p->bindings[b].param) & 1)) return true;
    return false;
}

/* Storage a place needs is made for it, or copied into it. A copy of what
 * is released elsewhere is a birth as well. */
static void settle_births(Plan *p)
{
    for (size_t k = 0; k < p->store_count; k++) {
        Store *s = &p->stores[k];
        if (s->value == NONE || s->born || s->alias || s->from != NONE || !p->values[s->value].of_params) continue;
        Value *group = &p->values[group_of(p, s->value)];
        uint64_t params = p->values[s->value].of_params;
        if (group->unknown || !(group->changed || group->kept || group->replaced || group->loses ||
                param_loses(p, params))) continue;
        /* What a caller still releases is not changed in place. */
        s->alias = (params & ~p->r->params_spent) != 0;
        if (s->alias) p->spends |= params;
        else group->unknown = true;
    }
    for (bool changed = true; changed;) {
        changed = false;
        for (size_t k = 0; k < p->store_count; k++) {
            const Store *s = &p->stores[k];
            if (s->value == NONE) continue;
            Value *group = &p->values[group_of(p, s->value)];
            if (group->born || !(s->born || (s->alias &&
                    (s->from == NONE || p->values[group_of(p, s->from)].born ||
                     p->values[group_of(p, s->from)].of_params != 0)))) continue;
            group->born = changed = true;
        }
    }
}

static bool made_here(Plan *p, size_t v)
{
    const Value *group = &p->values[group_of(p, v)];
    return group->born && !group->shared;
}

/* A result that looks into what a caller holds is the caller's view of it.
 * There is nothing here to keep. */
static bool returns_a_view(Plan *p, const Store *s, size_t v)
{
    return s->inst->kind == MIR_INST_RETURN && v != NONE && !made_here(p, v) && !made_here(p, root_of(p, v));
}

/* What goes into a place nobody releases stays there. */
static void settle_places(Plan *p)
{
    for (size_t k = 0; k < p->store_count; k++) {
        const Store *s = &p->stores[k];
        if (s->inst->kind == MIR_INST_RETURN && !p->r->returns_owned_value && s->from != NONE &&
            (s->within || p->values[s->from].looks_at != NONE) && !returns_a_view(p, s, s->from))
            lose(p, s->from);
    }
    for (bool changed = true; changed;) {
        changed = false;
        for (size_t k = 0; k < p->part_count + p->sight_count; k++) {
            const Part *part = k < p->part_count ? &p->parts[k] : NULL;
            const Sight *sight = part == NULL ? &p->sights[k - p->part_count] : NULL;
            const Store *s = &p->stores[part ? part->store : sight->store];
            size_t v = part ? part->from : sight->value;
            bool leaves = part != NULL || sight->part != NONE || s->inst->kind == MIR_INST_RETURN;
            if (v == NONE || !leaves || mir_value_store_is_owned(p, s) || returns_a_view(p, s, v) ||
                (p->values[v].unknown && p->values[root_of(p, v)].unknown)) continue;
            lose(p, v);
            changed = true;
        }
        for (size_t d = 0; d < p->value_count; d++) {
            size_t v = root_of(p, d);
            if (v == d || !p->values[d].unknown || p->values[v].unknown) continue;
            lose(p, v);
            changed = true;
        }
    }
}

/* A local that is done with its storage gives it to the place. */
static void settle_moves(Plan *p)
{
    for (size_t k = 0; k < p->part_count; k++) {
        Part *part = &p->parts[k];
        const Store *s = &p->stores[part->store];
        if (part->born || part->from == NONE || part->used_after || !mir_value_store_is_owned(p, s) ||
            !owned(p, part->from) || p->values[part->from].readers != 0) continue;
        uint8_t *at = state_at(p, s->block, part->from);
        if (*at & (LIVE_OUT | HANDED_ON)) continue;
        part->moves = true;
        *at |= HANDED_ON;
    }
}

bool mir_value_plan_make(Plan *p, const MIRRoutine *r)
{
    *p = (Plan){.r = r, .open = NONE};
    if (!mir_value_routine_has_plan(r)) return true;
    if (!mir_value_plan_read(p, r)) return false;
    if (p->value_count == 0 && p->store_count == 0) return true;
    settle_lets(p);
    if (!settle_views(p)) return false;
    settle_kept(p);
    gather_groups(p);
    settle_births(p);
    settle_places(p);
    settle_moves(p);
    for (size_t k = 0; k < p->made_count; k++)
        if (p->made[k].call != NULL && !mir_value_made_is_released(p, &p->made[k]))
            mir_value_leave_whole(p, p->made[k].call);
    return true;
}

static uint64_t param_bit(const Plan *p, size_t binding)
{
    return binding != NONE ? UINT64_C(1) << p->bindings[binding].param : 0;
}

/* The parameters a value may look into, itself or through what it sees. */
static uint64_t value_params(Plan *p, size_t v)
{
    return v == NONE ? 0 : p->values[group_of(p, v)].of_params |
        p->values[group_of(p, root_of(p, v))].of_params;
}

uint64_t mir_value_plan_params_read(Plan *p)
{
    uint64_t read = 0;
    for (size_t b = 0; b < p->binding_count; b++) {
        const Binding *binding = &p->bindings[b];
        if (binding->param == NONE || binding->escapes) continue;
        /* What it stores into a part nobody owns is not the caller's to release. */
        if (!binding->loses || (p->r->params_lose & param_bit(p, b))) read |= param_bit(p, b);
    }
    for (size_t k = 0; k < p->store_count; k++) {
        const Store *s = &p->stores[k];
        if (s->value == NONE || mir_value_store_copies(p, s)) continue;
        const Value *value = &p->values[s->value];
        if (value->unknown || (value->looks_at == NONE && p->values[group_of(p, s->value)].unknown))
            read &= ~value->of_params;
    }
    for (size_t v = 0; v < p->value_count; v++)
        if (p->values[v].shared && p->values[group_of(p, v)].unknown) read &= ~p->values[v].of_params;
    for (size_t k = 0; k < p->sight_count; k++) {
        const Sight *sight = &p->sights[k];
        const Store *s = &p->stores[sight->store];
        if (sight->part != NONE && s->inst->kind != MIR_INST_RETURN && !mir_value_store_is_owned(p, s))
            read &= ~param_bit(p, sight->param);
    }
    for (size_t v = 0; v < p->value_count; v++)
        if (p->bindings[p->values[v].binding].in_out)
            read &= ~param_bit(p, p->values[v].binding);
    return read;
}

static uint64_t result_params(Plan *p)
{
    uint64_t sees = 0;
    for (size_t k = 0; k < p->store_count; k++)
        if (p->stores[k].inst->kind == MIR_INST_RETURN)
            sees |= param_bit(p, p->stores[k].param) | value_params(p, p->stores[k].from);
    for (size_t k = 0; k < p->sight_count; k++) {
        const Sight *sight = &p->sights[k];
        if (p->stores[sight->store].inst->kind != MIR_INST_RETURN) continue;
        sees |= param_bit(p, sight->param) | value_params(p, sight->value);
    }
    for (size_t k = 0; k < p->part_count; k++)
        if (p->stores[p->parts[k].store].inst->kind == MIR_INST_RETURN)
            sees |= value_params(p, p->parts[k].from);
    return sees;
}

uint64_t mir_value_plan_result_sees(Plan *p)
{
    return p->r->returns_owned_value ? 0 : result_params(p);
}

/* The value is made here, on one of the ways to it at least. */
static bool makes_some(Plan *p, size_t v)
{
    const Value *group = v != NONE ? &p->values[group_of(p, v)] : NULL;
    return group != NULL && (owned(p, v) || (group->shared && group->born));
}

bool mir_value_result_is_spent(Plan *p)
{
    uint64_t sees = result_params(p);
    for (size_t k = 0; k < p->store_count; k++) {
        const Store *s = &p->stores[k];
        bool parts = false;
        if (s->inst->kind != MIR_INST_RETURN) continue;
        for (size_t i = 0; i < p->part_count; i++) {
            const Part *part = &p->parts[i];
            if (part->store != k) continue;
            parts = true;
            bool empty = part->site->type == AST_ARRAY_LITERAL && ast_array_literal_count(part->site) == 0;
            if ((part->born && !empty) || makes_some(p, part->from)) return false;
        }
        if ((s->born && !parts) || makes_some(p, s->from)) return false;
    }
    return sees != 0 && (sees & ~p->r->params_spent) == 0;
}

uint64_t mir_value_plan_params_lose(const Plan *p)
{
    uint64_t lose = 0;
    for (size_t b = 0; b < p->binding_count; b++)
        if (p->bindings[b].in_out && p->bindings[b].loses) lose |= param_bit(p, b);
    return lose;
}
