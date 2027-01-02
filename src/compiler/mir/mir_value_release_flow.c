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
    free(p->moments);
    free(p->sliced);
    free(p->reached);
    free(p->denied);
    free(p->losing);
    free(p->held);
    free(p->looks);
    free(p->leads);
    free(p->drops);
    free(p->spots);
    free(p->calls);
    memset(p, 0, sizeof(*p));
}

static bool text_value(const Plan *p, size_t v)
{
    return p->bindings[p->values[v].binding].is_text;
}

bool mir_value_plan_owns(Plan *p, size_t v)
{
    const Value *group = &p->values[group_of(p, v)];
    return !group->unknown && group->born;
}

bool mir_value_store_is_owned(Plan *p, const Store *s)
{
    if (s->value != NONE) return owned(p, s->value);
    if (s->given != NULL) return true;
    if (s->place == NONE) return p->r->returns_owned_value;
    if (s->field != NULL) return s->field->releases_storage;
    if (s->whole != NULL) return mir_object_releases(p->r->program, s->whole);
    return s->place_value != NONE ? owned(p, s->place_value)
        : (p->r->params_lose >> p->bindings[s->place].param) & 1;
}

bool mir_value_store_returns(const Store *s)
{
    return s->inst->kind == MIR_INST_RETURN && s->given == NULL;
}

bool mir_value_store_hands_over(Plan *p, const Store *s)
{
    return s->value == NONE && s->given == NULL && s->place == NONE && s->from != NONE && !s->within &&
        !p->bindings[p->values[s->from].binding].in_out &&
        (*state_at(p, s->block, s->from) & HANDED_ON) && owned(p, s->from) &&
        mir_storage_same_type(p->bindings[p->values[s->from].binding].type_name, p->r->return_type_name);
}

bool mir_value_store_copies(Plan *p, const Store *s)
{
    if (s->born || s->gives || s->given != NULL || s->place != NONE) return false;
    if (s->value == NONE) return p->r->returns_owned_value && !mir_value_store_hands_over(p, s);
    if (s->alias) return s->from == NONE || owned(p, s->from) || owned(p, s->value);
    return s->from == NONE && owned(p, s->value);
}

bool mir_value_store_takes_its_own(Plan *p, const Store *s)
{
    return s->field != NULL || mir_value_store_is_owned(p, s);
}

bool mir_value_part_copies(Plan *p, const Part *part)
{
    const Store *s = &p->stores[part->store];
    return !part->born && !part->moves && !part->gives && mir_value_store_takes_its_own(p, s) &&
        (part->held || part->from != NONE || mir_value_store_is_owned(p, s));
}

/* What keeps looking into the value has to take a copy. */
bool mir_value_made_is_released(Plan *p, const MIRValueMade *made)
{
    return made->store == NONE || (made->part != NONE ? mir_value_part_copies(p, &p->parts[made->part])
                                                      : mir_value_store_copies(p, &p->stores[made->store]));
}

void mir_value_leave_whole(Plan *p, const ASTNode *call, const ASTNode *argument)
{
    for (size_t k = 0; k < p->passed_count; k++)
        if (p->passed[k].call == call) p->passed[k].value = p->passed[k].param = NONE;
    if (p->objects != NONE) mir_value_deny_within(p, argument);
}

/* The value at the far end of the views. */
static size_t root_of(const Plan *p, size_t v)
{
    while (v != NONE && p->values[v].looks_at != NONE) v = p->values[v].looks_at;
    return v;
}

#define lose mir_value_lose
void lose(Plan *p, size_t v)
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
    for (size_t k = 0; k < p->look_count; k++)
        if (p->looks[k].whole && p->looks[k].value != NONE) p->values[p->looks[k].value].readers++;
}

/* `let y = x`: with x done, y takes the storage over; with x still needed,
 * or read by a third name, y may only read it. */
static void settle_lets(Plan *p)
{
    count_readers(p);
    for (size_t k = 0; k < p->store_count; k++) {
        Store *s = &p->stores[k];
        if (s->from == NONE || s->value == NONE) continue;
        bool done = !s->within && !s->used_after && s->from != s->value && !p->values[s->from].element &&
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

bool mir_value_join_takes(const Plan *p, size_t b, size_t v)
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

/* Whether something is released while the element of a loop or a case still
 * needs it. */
static bool is_released_early(const Plan *p, size_t element, size_t whole)
{
    for (size_t l = 0; l < p->moment_count; l++) {
        const MIRValueMoment *loss = &p->moments[l];
        if (!loss->loses || (loss->value != NONE ? loss->value != whole
                : ((p->values[element].of_params >> p->bindings[loss->param].param) & 1) == 0)) continue;
        if (*state_at(p, loss->block, element) & LIVE_OUT) return true;
        for (size_t k = 0; k < p->moment_count; k++)
            if (!p->moments[k].loses && p->moments[k].value == element &&
                p->moments[k].block == loss->block && (p->moments[k].early
                    ? p->moments[k].order == loss->order : p->moments[k].order >= loss->order)) return true;
    }
    return false;
}

/* What a loop or a case gives a name to is a value of its own, so a copy at
 * the top of the body serves as well as the storage it lies in. The body
 * changes only such a copy: growth would free what the storage it lies in
 * still names. */
static bool copy_element(Plan *p, size_t d)
{
    Value *element = &p->values[d];
    if (!element->element || element->label == NULL || element->unknown || element->joined ||
        element->kept || element->replaced || element->given_back) return false;
    element->copied = element->born = true;
    element->looks_at = NONE;
    element->of_params = 0;
    return true;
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
        !view->replaced && !view->loses && !view->given_back && (view->element ? !is_released_early(p, d, v)
            : !p->values[v].replaced && !p->values[v].loses);
    for (size_t b = 0; sound && b < p->r->block_count; b++)
        if ((*state_at(p, b, d) & LIVE_IN) && mir_value_join_takes(p, b, v)) sound = false;
    Store *s = sound ? NULL : store_of(p, d);
    if (s != NULL && (!view->unknown || text_value(p, d))) {
        s->alias = true;
        s->from = v;
        view->looks_at = NONE;
        return;
    }
    if (!sound && copy_element(p, d)) return;
    if (!sound) p->values[v].unknown = true;
    for (size_t b = 0; b < p->r->block_count; b++)
        *state_at(p, b, v) |= *state_at(p, b, d) & (LIVE_IN | LIVE_OUT);
}

static bool settle_views(Plan *p)
{
    bool *seen = calloc(p->value_count + 1, sizeof(*seen));
    if (seen == NULL) return false;
    for (size_t d = 0; d < p->value_count; d++) {
        Value *value = &p->values[d];
        if (!value->element || value->looks_at != NONE) continue;
        /* It lies in what the caller passed. */
        bool early = is_released_early(p, d, NONE), changed = value->changed || value->loses;
        if ((early || changed) && copy_element(p, d)) continue;
        value->unknown |= changed;
        for (size_t b = 0; b < p->binding_count; b++) {
            Binding *binding = &p->bindings[b];
            if (binding->param == NONE || !((value->of_params >> binding->param) & 1)) continue;
            binding->looped |= early;
            value->loses |= binding->loses;
        }
    }
    for (size_t d = 0; d < p->value_count; d++) settle_view(p, seen, d);
    free(seen);
    for (size_t k = 0; k < p->store_count; k++) {
        const Store *s = &p->stores[k];
        if (mir_value_store_returns(s) && s->from != NONE && !s->within &&
            p->values[s->from].looks_at == NONE) *state_at(p, s->block, s->from) |= HANDED_ON;
    }
    return true;
}

bool mir_value_dominates(const MIRRoutine *r, size_t dom, size_t block)
{
    const HIRRoutine *hir = r->hir_routine;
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
            if (!block->is_reachable || !mir_value_dominates(r, value->block, b)) continue;
            size_t next[2] = {block->has_succ_true ? block->succ_true : NONE,
                              block->has_succ_false ? block->succ_false : NONE};
            for (size_t s = 0; s < 2; s++) {
                if (next[s] == NONE) continue;
                if (next[s] == value->block || !mir_value_dominates(r, value->block, next[s]))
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
            entry |= (*state_at(p, b, v) & LIVE_IN) && mir_value_join_takes(p, b, v);
            for (size_t a = 0; a < 3; a++)
                entry |= abnormal[a] < r->block_count && (*state_at(p, abnormal[a], v) & LIVE_IN);
            p->values[v].unknown |= entry;
        }
    }
    for (size_t v = 0; v < p->value_count; v++) {
        const Value *value = &p->values[v];
        const Binding *binding = &p->bindings[value->binding];
        Value *group = &p->values[group_of(p, v)];
        /* A place of a caller who does not own what it passes. */
        if (binding->in_out && (binding->is_view || !((r->params_lose >> binding->param) & 1))) lose(p, v);
        group->unknown |= value->unknown ||
            (binding->is_view && value->looks_at == NONE && value->of_params == 0 && !value->keeps && !value->joined);
        group->changed |= value->changed;
        group->kept |= value->kept;
        group->replaced |= value->replaced;
        group->loses |= value->loses;
        group->given_back |= value->given_back;
        group->of_params |= value->of_params;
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
                group->given_back || param_loses(p, params))) continue;
        /* What a caller still releases is not changed in place. */
        s->alias = (params & ~p->r->params_spent) != 0;
        if (s->alias) p->spends |= params;
        else group->unknown = true;
    }
    /* A caller releases what it gets back, and a callee what it stores over,
     * so neither is ever storage of somebody else, such as a text of the
     * program itself. What a loop or a case names lies in such a value. */
    for (size_t v = 0; v < p->value_count; v++)
        p->values[v].born |= (p->values[v].given_back || p->values[v].loses) && p->values[v].group == v &&
            !p->values[v].element;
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

bool mir_value_made_here(Plan *p, size_t v)
{
    return p->values[group_of(p, v)].born;
}

/* A result that looks into what a caller holds is the caller's view of it.
 * There is nothing here to keep. */
static bool returns_a_view(Plan *p, const Store *s, size_t v)
{
    size_t root = root_of(p, v);
    if (!mir_value_store_returns(s)) return false;
    if (root != NONE && p->bindings[p->values[root].binding].in_out &&
        (*state_at(p, s->block, root) & HANDED_ON)) return true;
    return v != NONE && !mir_value_made_here(p, v) &&
        !mir_value_leads_to_local(p, v, false);
}

/* What goes into a place nobody releases stays there. */
static void settle_places(Plan *p)
{
    for (size_t k = 0; k < p->store_count; k++) {
        const Store *s = &p->stores[k];
        if (mir_value_store_returns(s) && !p->r->returns_owned_value && s->from != NONE &&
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
            bool leaves = part != NULL || sight->part != NONE || mir_value_store_returns(s);
            if (v == NONE || !leaves || mir_value_store_takes_its_own(p, s) || returns_a_view(p, s, v) ||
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
        changed |= mir_value_lose_looks(p);
    }
}

/* A local that is done with its storage gives it to the place. */
static void settle_moves(Plan *p)
{
    for (size_t k = 0; k < p->part_count; k++) {
        Part *part = &p->parts[k];
        const Store *s = &p->stores[part->store];
        /* What a call takes is gone for the rest of the instruction. */
        if (part->born || part->from == NONE || part->used_after || s->given != NULL || !mir_value_store_takes_its_own(p, s) ||
            !owned(p, part->from) || p->values[part->from].readers != 0) continue;
        uint8_t *at = state_at(p, s->block, part->from);
        if (*at & (LIVE_OUT | HANDED_ON)) continue;
        part->moves = true;
        *at |= HANDED_ON;
    }
}

bool mir_value_plan_make(Plan *p, const MIRRoutine *r)
{
    *p = (Plan){.r = r, .open = NONE, .objects = NONE};
    if (!mir_value_routine_has_plan(r)) return true;
    if (!mir_value_plan_read(p, r)) return false;
    if (p->value_count == 0 && p->store_count == 0 && p->look_count == 0) return true;
    settle_lets(p);
    if (!settle_views(p)) return false;
    settle_kept(p);
    mir_value_settle_looks(p);
    gather_groups(p);
    settle_births(p);
    settle_places(p);
    settle_moves(p);
    for (size_t k = 0; k < p->made_count; k++)
        if (p->made[k].call != NULL && !mir_value_made_is_released(p, &p->made[k]))
            mir_value_leave_whole(p, p->made[k].call, p->made[k].node);
    mir_value_settle_ends(p);
    if (mir_value_lose_looks(p)) settle_places(p);
    mir_value_deny_objects(p);
    mir_value_settle_gives(p);
    return !p->failed;
}

static uint64_t param_bit(const Plan *p, size_t binding)
{
    return binding != NONE ? UINT64_C(1) << p->bindings[binding].param : 0;
}

#define value_params mir_value_params_behind

uint64_t mir_value_plan_params_read(Plan *p)
{
    uint64_t read = 0;
    for (size_t b = 0; b < p->binding_count; b++) {
        const Binding *binding = &p->bindings[b];
        if (binding->param == NONE || b == p->objects || binding->escapes || binding->looped) continue;
        /* What it stores into a part nobody owns is not the caller's to release. */
        if (!binding->loses || (p->r->params_lose & param_bit(p, b))) read |= param_bit(p, b);
    }
    for (size_t k = 0; k < p->store_count; k++) {
        const Store *s = &p->stores[k];
        if (s->value == NONE || mir_value_store_copies(p, s)) continue;
        const Value *value = &p->values[s->value];
        if (value->unknown || (value->looks_at == NONE && p->values[group_of(p, s->value)].unknown))
            read &= ~(value->of_params | (s->from != NONE ? value_params(p, s->from) : 0));
    }
    for (size_t v = 0; v < p->value_count; v++)
        if ((p->values[v].element || p->bindings[p->values[v].binding].is_view || p->values[v].keeps) &&
            p->values[group_of(p, v)].unknown) read &= ~value_params(p, v);
    for (size_t k = 0; k < p->sight_count; k++) {
        const Sight *sight = &p->sights[k];
        const Store *s = &p->stores[sight->store];
        if (sight->part != NONE && s->inst->kind != MIR_INST_RETURN && !mir_value_store_takes_its_own(p, s))
            read &= ~param_bit(p, sight->param);
    }
    for (size_t v = 0; v < p->value_count; v++)
        if (p->bindings[p->values[v].binding].in_out && p->values[group_of(p, v)].unknown)
            read &= ~param_bit(p, p->values[v].binding);
    return read | p->r->params_taken;
}

uint64_t mir_value_result_params(Plan *p)
{
    uint64_t sees = 0;
    for (size_t k = 0; k < p->store_count; k++)
        if (mir_value_store_returns(&p->stores[k]))
            sees |= param_bit(p, p->stores[k].param) | value_params(p, p->stores[k].from);
    for (size_t k = 0; k < p->sight_count; k++) {
        const Sight *sight = &p->sights[k];
        if (!mir_value_store_returns(&p->stores[sight->store])) continue;
        sees |= param_bit(p, sight->param) | value_params(p, sight->value);
    }
    for (size_t k = 0; k < p->part_count; k++)
        if (mir_value_store_returns(&p->stores[p->parts[k].store]))
            sees |= value_params(p, p->parts[k].from);
    return sees;
}

uint64_t mir_value_plan_result_sees(Plan *p)
{
    return p->r->returns_owned_value ? 0 : mir_value_result_params(p);
}

/* The value is made here, on one of the ways to it at least. */
static bool makes_some(Plan *p, size_t v)
{
    const Value *group = v != NONE ? &p->values[group_of(p, v)] : NULL;
    return group != NULL && (mir_value_leads_to_local(p, v, true) || (group->of_params != 0 && group->born));
}

bool mir_value_result_is_spent(Plan *p)
{
    uint64_t sees = mir_value_result_params(p);
    for (size_t k = 0; k < p->store_count; k++) {
        const Store *s = &p->stores[k];
        bool parts = false;
        if (!mir_value_store_returns(s)) continue;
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
        if (p->bindings[b].in_out && b != p->objects && p->bindings[b].loses && !p->bindings[b].looped) lose |= param_bit(p, b);
    return lose;
}
