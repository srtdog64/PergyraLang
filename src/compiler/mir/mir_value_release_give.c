/* Places that are done with.
 *
 * Only a value released here gives something away: all of it, or a field.
 * The place holds nothing from then on, so the release of the value skips
 * it. Nobody may read the place again before something else is stored
 * there. A view names places of the value it looks at, so those can go by
 * its name as well. */

#include "mir_value_release_internal.h"

#include <stdlib.h>
#include <string.h>

#include "../../common/arena.h"
#include "mir_call_fact.h"
#include "mir_decl_headers.h"
#include "mir_source_local_expr_types.h"

#define NONE MIR_VALUE_NONE
#define owned mir_value_plan_owns
#define group_of mir_value_plan_group
#define state_at mir_value_plan_state
#define depth_of mir_value_place_depth
#define PASSED_BY 8     /* in a block: the search for reads was there */
#define MAX_FIELDS 6
#define MAX_APART 8
typedef MIRValuePlan Plan;
typedef MIRValueRow Value;
typedef MIRValueStore Store;
typedef MIRValuePart Part;
typedef MIRValueSpot Spot;

static bool is_passed_as(const ASTNode *actual, const ASTNode *place)
{
    return actual == place || (actual != NULL && actual->type == AST_CALL && mir_value_is_clone(actual) &&
        ast_call_argument(actual, 0) == place);
}

void mir_value_note_spot(Plan *p, size_t value, const ASTNode *name, bool changes)
{
    const MIRInstruction *inst = p->reading;
    if (value == NONE) return;
    if (!mir_value_grow((void **)&p->spots, p->spot_count, &p->spot_capacity, sizeof(*p->spots))) {
        p->failed = true;
        return;
    }
    const ASTNode *place = name != NULL && p->chain != NULL ? p->chain : name, *call = NULL;
    const MIRRoutine *callee = NULL;
    size_t ordinal = NONE;
    for (size_t k = p->call_count; place != NULL && call == NULL && k-- > 0;) {
        callee = mir_direct_callee(p->r, p->calls[k]);
        for (size_t q = 0; call == NULL && q < callee->param_count; q++)
            if (is_passed_as(mir_value_call_actual(callee, p->calls[k], q), place)) {
                call = p->calls[k];
                ordinal = q;
            }
    }
    p->spots[p->spot_count++] = (Spot){.call = call, .callee = call != NULL ? callee : NULL, .ordinal = ordinal,
        .value = value, .name = name, .place = place, .inst = inst,
        .block = p->reading_block, .order = p->order, .changes = changes,
        .replaced = place != NULL && inst->kind == MIR_INST_ASSIGN && place == inst->expr0 && inst->ast != NULL &&
            inst->ast->type == AST_ASSIGNMENT && ast_assignment_operation(inst->ast) == AST_ASSIGN_SET};
}

void mir_value_note_call(Plan *p, const ASTNode *call, const MIRRoutine *callee)
{
    if (callee == NULL || callee->fields_touched == NULL) return;
    if (!mir_value_grow((void **)&p->calls, p->call_count, &p->call_capacity, sizeof(*p->calls))) {
        p->failed = true;
        return;
    }
    p->calls[p->call_count++] = call;
}

void mir_value_track_place(Plan *p, const ASTNode *node)
{
    bool below = node == p->below && p->chain != NULL;
    p->below = NULL;
    if (node->type == AST_MEMBER_ACCESS) {
        if (!below) p->chain = node != p->method ? node : NULL;
        p->below = ast_member_object(node);
    } else if (node->type != AST_IDENTIFIER || !below) {
        p->chain = NULL;
    }
    p->method = node->type == AST_CALL ? ast_call_callee(node) : NULL;
}

size_t mir_value_place_depth(const ASTNode *place)
{
    size_t depth = 0;
    for (; place != NULL && place->type == AST_MEMBER_ACCESS; place = ast_member_object(place)) depth++;
    return depth;
}

/* The fields that lead from a value to a place in it. Fewer than that, when
 * not all of them are known: the place lies somewhere below. */
typedef struct
{
    const char *fields[MAX_FIELDS];
    size_t depth;
    bool   known;
} Path;

static Path path_below(Path from, const ASTNode *place)
{
    size_t depth = depth_of(place);
    for (size_t i = 0; i < depth && from.known; i++) {
        const ASTNode *at = place;
        for (size_t up = depth - i - 1; up > 0; up--) at = ast_member_object(at);
        if (from.depth == MAX_FIELDS) from.known = false;
        else from.fields[from.depth++] = ast_member_name(at);
    }
    return from;
}

/* One of two places in a value lies in the other. */
static bool overlaps(const Path *a, const Path *b)
{
    for (size_t i = 0; i < a->depth && i < b->depth; i++)
        if (strcmp(a->fields[i], b->fields[i]) != 0) return false;
    return true;
}

typedef struct
{
    Plan *p;
    size_t *first;          /* spot of each block */
    size_t *maker;          /* the store each value comes from */
    Path *paths;            /* of each spot, from the value it is a place of */
    bool parting;           /* what the call reads beside may be copied for it */
    const ASTNode *apart[MAX_APART];
    size_t apart_count;
    size_t (*work)[2], waiting, capacity;
    size_t (*marks)[2], marked, mark_capacity;
} Search;

typedef enum { PLACE_KEEPS, PLACE_IS_READ, PLACE_IS_REPLACED } PlaceFate;

static const Spot *spot_of(const Search *s, const Store *store, const ASTNode *place)
{
    for (size_t k = s->first[store->block]; place != NULL && k < s->first[store->block + 1]; k++)
        if (s->p->spots[k].inst == store->inst && s->p->spots[k].place == place) return &s->p->spots[k];
    return NULL;
}

static const Path *path_of(const Search *s, const Spot *spot)
{
    return &s->paths[spot - s->p->spots];
}

static size_t root_of(const Search *s, const Spot *spot)
{
    size_t root = s->p->values[spot->value].looks_at;
    return root != NONE ? root : spot->value;
}

/* Where a view looks. */
static Path path_from(const Search *s, size_t v, size_t fuel)
{
    if (s->p->values[v].looks_at == NONE) return (Path){.known = true};
    const Store *store = s->maker[v] != NONE && fuel != 0 ? &s->p->stores[s->maker[v]] : NULL;
    const Spot *from = store != NULL ? spot_of(s, store, store->source) : NULL;
    return from != NULL ? path_below(path_from(s, from->value, fuel - 1), from->place) : (Path){0};
}

static bool search_begin(Search *s, Plan *p)
{
    size_t blocks = p->r->block_count;
    *s = (Search){.p = p, .first = calloc(blocks + 1, sizeof(*s->first)),
        .maker = calloc(p->value_count + 1, sizeof(*s->maker)), .paths = calloc(p->spot_count + 1, sizeof(*s->paths))};
    if (s->first == NULL || s->maker == NULL || s->paths == NULL) return false;
    for (size_t b = 0, k = 0; b <= blocks; b++) {
        while (k < p->spot_count && p->spots[k].block < b) k++;
        s->first[b] = k;
    }
    for (size_t v = 0; v < p->value_count; v++) s->maker[v] = NONE;
    for (size_t k = 0; k < p->store_count; k++)
        if (p->stores[k].value != NONE && !p->stores[k].in_place) s->maker[p->stores[k].value] = k;
    for (size_t k = 0; k < p->spot_count; k++)
        s->paths[k] = path_below(path_from(s, p->spots[k].value, p->value_count), p->spots[k].place);
    return true;
}

static void search_end(Search *s)
{
    free(s->first);
    free(s->maker);
    free(s->paths);
    free(s->work);
    free(s->marks);
}

/* The spot passes more than `place` to a function that does not look at the
 * field it lies in. */
static bool leaves_alone(const Search *s, const Spot *spot, const Path *place)
{
    const Path *of = path_of(s, spot);
    return spot->callee != NULL && of->known && place->depth > of->depth && overlaps(of, place) &&
        !mir_value_field_is_touched(spot->callee, spot->ordinal, place->fields[of->depth]);
}

/* Whether the spot reads `place` of the value, by its name or by that of a
 * view. */
static bool reads(const Search *s, const Spot *spot, size_t v, const Path *place)
{
    return root_of(s, spot) == v && overlaps(path_of(s, spot), place) && !leaves_alone(s, spot, place);
}

static bool replaces(const Search *s, const Spot *spot, size_t v, const Path *place)
{
    const Path *whole = path_of(s, spot);
    return spot->replaced && spot->value == v && whole->depth <= place->depth && overlaps(whole, place);
}

const ASTNode *mir_value_store_taker(const Store *s)
{
    return s->given != NULL ? s->given : s->source;
}

/* What the instructions of the block do with the place, after the one
 * numbered `after` or from the top. Each reads before it stores. */
static PlaceFate look_through(const Search *s, size_t block, size_t after, size_t v, const Path *place)
{
    const Plan *p = s->p;
    PlaceFate fate = PLACE_KEEPS;
    size_t at = NONE;
    for (size_t k = s->first[block]; k < s->first[block + 1]; k++) {
        const Spot *spot = &p->spots[k];
        if (after != NONE && spot->order <= after) continue;
        if (fate == PLACE_IS_REPLACED && spot->order != at) return fate;
        if (!reads(s, spot, v, place)) continue;
        if (!replaces(s, spot, v, place)) return PLACE_IS_READ;
        fate = PLACE_IS_REPLACED;
        at = spot->order;
    }
    return fate;
}

/* The copy is not made: what it would copy is given away. */
static bool is_spared(const Plan *p, const ASTNode *clone)
{
    for (size_t k = 0; k < p->part_count; k++)
        if (p->parts[k].spares == clone) return true;
    for (size_t k = 0; k < p->store_count; k++)
        if (p->stores[k].spares == clone) return true;
    return false;
}

typedef struct
{
    const Plan *p;
    const ASTNode *whole, *name, *giver;
    bool over;
} Over;

static void find_over(ASTNode *node, void *context)
{
    Over *o = context;
    if (o->over || node == o->whole || !mir_value_lies_within(node, o->name) ||
        mir_value_lies_within(node, o->giver) || is_spared(o->p, node)) return;
    MIRSourceLocalTypeScratch scratch = {0};
    const char *type = mir_source_local_expr_type_name(o->p->r->program, o->p->r, &scratch, node);
    o->over = type != NULL && (mir_storage_kind(o->p->r->program, type) == MIR_STORAGE_NONE ||
        mir_value_is_born(o->p->r, node, type));
}

/* What lies there goes on as a copy. Or it is given away as well, and the
 * function that gets the rest does not look for it. */
static bool is_put_down(const Search *s, const Spot *giver, const Spot *spot)
{
    for (size_t k = s->p->part_count; k-- > 0;)
        if (s->p->parts[k].site == spot->place && s->p->stores[s->p->parts[k].store].inst == spot->inst)
            return s->p->parts[k].gives ? leaves_alone(s, giver, path_of(s, spot))
                                        : mir_value_part_copies(s->p, &s->p->parts[k]);
    return false;
}

/* Another argument of the call, which only reads it, holds the name. A copy
 * of that argument does as well, and ends with the instruction. */
static bool stands_apart(Search *s, const ASTNode *call, const Spot *spot)
{
    const Plan *p = s->p;
    const MIRRoutine *callee = call->type == AST_CALL ? mir_direct_callee(p->r, call) : NULL;
    const ASTNode *argument = NULL;
    size_t q = 0;
    for (; callee != NULL && q < callee->param_count && q < 64; q++) {
        argument = mir_value_call_actual(callee, call, q);
        if (argument != NULL && mir_value_lies_within(argument, spot->name)) break;
        argument = NULL;
    }
    if (argument == NULL) return false;
    for (size_t k = p->made_count; k-- > 0;)
        if (p->made[k].node == argument && p->made[k].copied) return true;
    for (size_t k = 0; k < s->apart_count; k++)
        if (s->apart[k] == argument) return true;
    uint64_t bit = UINT64_C(1) << q;
    if (!s->parting || s->apart_count == MAX_APART || ((callee->params_taken | callee->result_keeps.any |
            mir_value_call_sees(p->r, call)) & bit) != 0 ||
        callee->param_abi_facts[q].carriage != MIR_PARAM_CARRIAGE_VALUE ||
        mir_storage_type_name(p->r->program, mir_value_param_type(callee, q)) == NULL ||
        mir_storage_kind(p->r->program, mir_value_param_type(callee, q)) != MIR_STORAGE_OWNED) return false;
    s->apart[s->apart_count++] = argument;
    return true;
}

/* The instruction that gives the place away may read it for something that
 * is complete, and leads nowhere, before the expression `whole` is. It may
 * also pass what the place lies in to the same call, which then reads that
 * after the other arguments. */
static PlaceFate look_beside(Search *s, const Spot *giver, const ASTNode *whole)
{
    const Plan *p = s->p;
    const Path *place = path_of(s, giver);
    size_t v = root_of(s, giver);
    PlaceFate fate = PLACE_KEEPS;
    bool early = false, read = false;
    for (size_t k = s->first[giver->block]; k < s->first[giver->block + 1]; k++) {
        const Spot *spot = &p->spots[k];
        if (spot->inst != giver->inst || spot == giver) continue;
        early |= spot->call == whole && root_of(s, spot) == v && leaves_alone(s, spot, place);
        if (!reads(s, spot, v, place)) continue;
        if (replaces(s, spot, v, place)) {
            fate = PLACE_IS_REPLACED;
            continue;
        }
        Over over = {.p = p, .whole = whole, .name = spot->name, .giver = giver->name};
        if (spot->name == NULL || spot->changes || !mir_value_lies_within(whole, spot->name)) return PLACE_IS_READ;
        ast_visit_nodes((ASTNode *)whole, find_over, &over);
        if (!over.over && !is_put_down(s, giver, spot) && !stands_apart(s, whole, spot)) return PLACE_IS_READ;
        read = true;
    }
    /* It is gone before the call starts, and may be before it is read. */
    return early && read ? PLACE_IS_READ : fate;
}

/* A join makes a value of what it takes, and any other value has to be
 * needed there. */
static bool go_to(Search *s, size_t block, size_t v, bool joined)
{
    uint8_t *at = v != NONE ? state_at(s->p, block, v) : NULL;
    if (at == NULL) return false;
    if ((*at & PASSED_BY) || (!joined && !(*at & MIR_VALUE_LIVE_IN))) return true;
    if (!mir_value_grow((void **)&s->work, s->waiting, &s->capacity, sizeof(*s->work)) ||
        !mir_value_grow((void **)&s->marks, s->marked, &s->mark_capacity, sizeof(*s->marks))) {
        s->p->failed = true;
        return false;
    }
    *at |= PASSED_BY;
    s->work[s->waiting][0] = s->marks[s->marked][0] = block;
    s->work[s->waiting++][1] = s->marks[s->marked++][1] = v;
    return true;
}

/* To the blocks after this one, under the name a join there gives it. */
static bool go_on(Search *s, size_t from, size_t v)
{
    const Plan *p = s->p;
    const MIRBasicBlock *block = &p->r->blocks[from];
    size_t next[2] = {block->has_succ_true ? block->succ_true : NONE, block->has_succ_false ? block->succ_false : NONE};
    for (size_t n = 0; n < 2; n++) {
        const MIRBasicBlock *to = next[n] < p->r->block_count ? &p->r->blocks[next[n]] : NULL;
        for (size_t i = 0; to != NULL && i < to->instruction_count; i++) {
            const MIRInstruction *join = &to->instructions[i];
            for (size_t k = 0; join->kind == MIR_INST_PHI && k < join->phi_incoming_count; k++)
                if (join->phi_incomings[k].predecessor_block == from &&
                    strcmp(join->phi_incomings[k].value_name, p->values[v].name) == 0 &&
                    !go_to(s, next[n], mir_value_of(p, join->result_name), true)) return false;
        }
        if (to != NULL && !go_to(s, next[n], v, false)) return false;
    }
    return true;
}

/* Nobody reads the place again once `whole` is evaluated. */
static bool is_done_with(Search *s, const Spot *giver, const ASTNode *whole)
{
    const Path *place = path_of(s, giver);
    size_t root = root_of(s, giver);
    PlaceFate fate = look_beside(s, giver, whole);
    if (fate == PLACE_KEEPS) fate = look_through(s, giver->block, giver->order, root, place);
    s->waiting = s->marked = 0;
    if (fate == PLACE_KEEPS && !go_on(s, giver->block, root)) fate = PLACE_IS_READ;
    while (s->waiting != 0 && fate != PLACE_IS_READ) {
        size_t block = s->work[--s->waiting][0], v = s->work[s->waiting][1];
        PlaceFate there = look_through(s, block, NONE, v, place);
        if (there == PLACE_IS_READ || (there == PLACE_KEEPS && !go_on(s, block, v))) fate = PLACE_IS_READ;
    }
    for (size_t k = 0; k < s->marked; k++) *state_at(s->p, s->marks[k][0], s->marks[k][1]) &= (uint8_t)~PASSED_BY;
    return fate != PLACE_IS_READ;
}

static bool can_give(Plan *p, size_t v)
{
    const Value *value = &p->values[v];
    const MIRValueBinding *binding = &p->bindings[value->binding];
    if (!owned(p, v) || value->looks_at != NONE || (value->element && !value->copied) ||
        p->values[group_of(p, v)].kept || binding->in_defer || binding->is_object || binding->is_view ||
        binding->is_slice) return false;
    for (size_t k = 0; k < p->lead_count; k++)
        if (group_of(p, p->leads[k].value) == group_of(p, v)) return false;
    return true;
}

/* A view still names the storage it was made from, in the place where that
 * was: nothing was stored there since, and the name means the same value. */
static bool is_steady(Plan *p, size_t v)
{
    const Value *value = &p->values[v], *group = &p->values[group_of(p, v)];
    if (value->changed || value->replaced || value->loses || group->changed || group->replaced || group->loses ||
        value->element) return false;
    for (size_t u = 0; u < p->value_count; u++)
        if (u != v && p->values[u].binding == value->binding) return false;
    return true;
}

/* A backend can name the place on its own: a field of a declared record. */
static bool is_declared(const Plan *p, const ASTNode *place)
{
    MIRSourceLocalTypeScratch scratch = {0};
    for (; place->type == AST_MEMBER_ACCESS; place = ast_member_object(place)) {
        const char *type = mir_source_local_expr_type_name(p->r->program, p->r, &scratch, ast_member_object(place));
        if (type == NULL || mir_storage_declaration(p->r->program, type) == NULL) return false;
    }
    return place->type == AST_IDENTIFIER;
}

static bool is_named(const Search *s, const ASTNode *place, size_t v)
{
    if (!is_declared(s->p, place)) return false;
    return s->p->values[v].looks_at == NONE ||
        is_named(s, s->p->stores[s->maker[v]].source, s->p->stores[s->maker[v]].from);
}

/* The copies of arguments that let the call take the rest. */
static void part_arguments(Search *s, const Store *store)
{
    Plan *p = s->p;
    for (size_t a = 0; a < s->apart_count; a++) {
        const MIRRoutine *callee = mir_direct_callee(p->r, store->given);
        const char *type = NULL;
        size_t at = p->made_count;
        for (size_t q = 0; q < callee->param_count; q++)
            if (mir_value_call_actual(callee, store->given, q) == s->apart[a])
                type = mir_storage_type_name(p->r->program, mir_value_param_type(callee, q));
        /* Those of one instruction stay together. */
        for (size_t k = p->made_count; k-- > 0 && at == p->made_count;)
            if (p->made[k].inst == store->inst) at = k + 1;
        mir_value_add_made(p, (MIRValueMade){store->inst, s->apart[a], type, NONE, NONE, true, false, NULL});
        if (p->failed) return;
        MIRValueMade last = p->made[p->made_count - 1];
        memmove(&p->made[at + 1], &p->made[at], (p->made_count - 1 - at) * sizeof(last));
        p->made[at] = last;
    }
}

static const Spot *giver_of(Search *s, const Store *store, const ASTNode *source)
{
    const Spot *giver = spot_of(s, store, source);
    if (giver == NULL || giver->changes || !path_of(s, giver)->known) return NULL;
    size_t root = root_of(s, giver);
    if (!can_give(s->p, root) || (root != giver->value && !is_steady(s->p, root)) ||
        !is_named(s, source, giver->value)) return NULL;
    s->parting = false;
    s->apart_count = 0;
    if (is_done_with(s, giver, mir_value_store_taker(store))) return giver;
    if (store->given == NULL || !mir_value_keeps_values(store->inst)) return NULL;
    s->parting = true;
    if (!is_done_with(s, giver, mir_value_store_taker(store)) || s->apart_count == 0) return NULL;
    part_arguments(s, store);
    return giver;
}

/* The copy the source asks for is the last use of what it copies. */
static const ASTNode *spared_by(const Plan *p, const ASTNode *source, const char *type)
{
    MIRSourceLocalTypeScratch scratch = {0};
    const ASTNode *copied = source->type == AST_CALL && mir_value_is_clone(source) ? ast_call_argument(source, 0) : NULL;
    return copied != NULL && !mir_storage_has_slices(p->r->program, type) &&
        mir_storage_same_type(mir_source_local_expr_type_name(p->r->program, p->r, &scratch, (ASTNode *)copied), type)
        ? copied : NULL;
}

static void settle_part(Search *s, Part *part)
{
    Plan *p = s->p;
    Store *store = &p->stores[part->store];
    const ASTNode *copied = part->born && mir_value_store_takes_its_own(p, store)
        ? spared_by(p, part->site, part->type) : NULL;
    if (copied == NULL && !mir_value_part_copies(p, part)) return;
    const Spot *giver = giver_of(s, store, copied != NULL ? copied : part->site);
    if (giver == NULL) return;
    part->gives = true;
    part->giver = root_of(s, giver);
    part->named = giver->value;
    if (copied == NULL) return;
    part->spares = part->site;
    if (store->source == part->site) store->source = copied;
    part->site = copied;
}

static void settle_store(Search *s, Store *store)
{
    Plan *p = s->p;
    if (store->source == NULL) return;
    const ASTNode *copied = store->born && store->given == NULL && store->place == NONE &&
        (store->value == NONE ? p->r->returns_owned_value : owned(p, store->value))
        ? spared_by(p, store->source, store->type) : NULL;
    if (copied == NULL && !mir_value_store_copies(p, store)) return;
    const Spot *giver = giver_of(s, store, copied != NULL ? copied : store->source);
    if (giver == NULL) return;
    store->gives = true;
    store->giver = root_of(s, giver);
    store->named = giver->value;
    if (copied == NULL) return;
    store->spares = store->source;
    store->source = copied;
}

/* An argument goes as a whole, and parts of it go in others. The call reads
 * it last, and finds those places empty. */
static void settle_order(const Search *s, Part *whole)
{
    Plan *p = s->p;
    const Store *store = &p->stores[whole->store];
    if (!whole->gives || store->given == NULL || whole->site != store->source) return;
    const Path *all = path_of(s, spot_of(s, store, whole->site));
    for (size_t k = 0; k < p->part_count; k++) {
        Part *part = &p->parts[k];
        const Store *of = &p->stores[part->store];
        if (of->inst != store->inst || part->store == whole->store || !part->gives || part->giver != whole->giver) continue;
        const Path *path = path_of(s, spot_of(s, of, part->site));
        if (path->depth <= all->depth || !overlaps(path, all)) continue;
        whole->late = true;
        part->early = of->given == store->given;
    }
}

void mir_value_settle_gives(Plan *p)
{
    Search s;
    if (p->spot_count == 0) return;
    if (!search_begin(&s, p)) p->failed = true;
    for (size_t k = 0; !p->failed && k < p->part_count; k++) settle_part(&s, &p->parts[k]);
    for (size_t k = 0; !p->failed && k < p->store_count; k++) settle_store(&s, &p->stores[k]);
    for (size_t k = 0; !p->failed && k < p->part_count; k++) settle_order(&s, &p->parts[k]);
    search_end(&s);
}

/* The name of a view, and the fields read from it, become those of the value
 * it looks at. */
const ASTNode *mir_value_given_place(Plan *p, const ASTNode *place, size_t v, const ASTNode *have)
{
    if (p->values[v].looks_at == NONE) return have == NULL || have == place ? place : NULL;
    if (place->type != AST_MEMBER_ACCESS) {
        for (size_t k = 0; k < p->store_count; k++)
            if (p->stores[k].value == v && !p->stores[k].in_place)
                return mir_value_given_place(p, p->stores[k].source, p->stores[k].from, have);
        return NULL;
    }
    if (have != NULL && (have->type != AST_MEMBER_ACCESS || ast_node_stable_id(have) != ast_node_stable_id(place))) return NULL;
    const ASTNode *object = mir_value_given_place(p, ast_member_object(place), v,
        have != NULL ? ast_member_object(have) : NULL);
    if (object == NULL || have != NULL) return object != NULL ? have : NULL;
    ASTNode *named = pgy_arena_calloc(&((MIRRoutine *)p->r)->scratch, sizeof(*named));
    if (named == NULL) return NULL;
    *named = *place;
    named->data.member.object = (ASTNode *)object;
    return named;
}
