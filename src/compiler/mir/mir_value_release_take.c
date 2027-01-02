/* Storage that changes hands without a copy.
 *
 * A function that changes, keeps or hands back what it is passed takes it
 * over: the caller gives it away, and the function releases what is left of
 * it. A caller that still needs the value copies it for the call when the
 * function needs all of it. Where the function needs parts only, one such
 * caller is enough for it to go on borrowing, and copy those parts. What a
 * caller can give away is in mir_value_release_give.c. */

#include "mir_value_release_internal.h"

#include <stdlib.h>
#include <string.h>

#include "mir_call_fact.h"
#include "mir_decl_headers.h"

#define NONE MIR_VALUE_NONE
#define owned mir_value_plan_owns
#define group_of mir_value_plan_group
#define state_at mir_value_plan_state
typedef MIRValuePlan Plan;
typedef MIRValueRow Value;
typedef MIRValueStore Store;
typedef MIRValuePart Part;

uint64_t mir_value_params_to_take(const MIRRoutine *r)
{
    uint64_t taken = 0;
    if (!mir_value_routine_has_plan(r) || r->kind != MIR_SCOPE_FUNCTION || r->ast->is_async_decl) return 0;
    for (size_t q = 0; q < r->param_count; q++) {
        if (!mir_value_param_is_followed(r, q)) continue;
        const char *type = mir_value_param_type(r, q);
        MIRParamCarriage carriage = r->param_abi_facts[q].carriage;
        if ((carriage == MIR_PARAM_CARRIAGE_VALUE || carriage == MIR_PARAM_CARRIAGE_OWNER_HANDLE) &&
            strcmp(type, "String") != 0 && !mir_storage_has_slices(r->program, type) &&
            mir_storage_kind(r->program, type) == MIR_STORAGE_OWNED) taken |= UINT64_C(1) << q;
    }
    return taken;
}

typedef enum { USED_TO_READ, USED_IN_PART, USED_WHOLE } Used;

/* A place the store leaves empty: all of the value, or a field of it. */
static Used used_by(const Plan *p, const Store *s, const ASTNode *place)
{
    const MIRRoutine *callee = s->given != NULL ? mir_direct_callee(p->r, s->given) : NULL;
    return place == NULL || place->type == AST_MEMBER_ACCESS ||
        (callee != NULL && place == s->source && !((callee->params_whole >> s->given_param) & 1))
        ? USED_IN_PART : USED_WHOLE;
}

/* What happens to what the parameter held at first. */
static Used use_of(Plan *p, size_t v)
{
    const Value *group = &p->values[group_of(p, v)];
    Used used = USED_TO_READ;
    if (group->changed || group->replaced || group->loses || group->kept) return USED_WHOLE;
#define SAME(u) ((u) != NONE && group_of(p, (u)) == group_of(p, v))
#define USE(how) do { Used more = (how); if (more > used) used = more; } while (0)
    for (size_t k = 0; k < p->part_count; k++) {
        const Part *part = &p->parts[k];
        if ((part->gives && SAME(part->giver)) || (part->moves && SAME(part->from)))
            USE(used_by(p, &p->stores[part->store], part->site));
    }
    for (size_t k = 0; k < p->store_count; k++)
        if (p->stores[k].gives && SAME(p->stores[k].giver)) USE(used_by(p, &p->stores[k], p->stores[k].source));
    for (size_t u = 0; u < p->value_count && used != USED_WHOLE; u++) {
        if (!SAME(u)) continue;
        if (p->values[u].joined) return USED_WHOLE;
        for (size_t b = 0; b < p->r->block_count; b++)
            if (*state_at(p, b, u) & MIR_VALUE_HANDED_ON) return USED_WHOLE;
    }
#undef USE
#undef SAME
    return used;
}

typedef struct
{
    size_t (*at)[2], count, capacity;
} Ways;

static bool goes_on(const Plan *p, size_t from, size_t to, size_t v, size_t *as)
{
    const MIRBasicBlock *next = &p->r->blocks[to];
    *as = v;
    for (size_t i = 0; i < next->instruction_count; i++) {
        const MIRInstruction *join = &next->instructions[i];
        for (size_t k = 0; join->kind == MIR_INST_PHI && k < join->phi_incoming_count; k++)
            if (join->phi_incomings[k].predecessor_block == from &&
                strcmp(join->phi_incomings[k].value_name, p->values[v].name) == 0) {
                *as = mir_value_of(p, join->result_name);
                return *as != NONE;
            }
    }
    return (*state_at(p, to, v) & MIR_VALUE_LIVE_IN) != 0;
}

static bool is_taken_in(const Plan *p, size_t block, size_t v)
{
    if ((*state_at(p, block, v) & MIR_VALUE_HANDED_ON) || p->values[v].changed || p->values[v].replaced) return true;
    for (size_t k = 0; k < p->part_count; k++)
        if (p->parts[k].gives && p->parts[k].giver == v && p->stores[p->parts[k].store].block == block) return true;
    for (size_t k = 0; k < p->store_count; k++)
        if (p->stores[k].gives && p->stores[k].giver == v && p->stores[k].block == block) return true;
    return false;
}

/* On some way through the routine the parameter is only read. A copy made
 * for the call is wasted there, where one made in the routine is not. */
static bool may_be_left(Plan *p, size_t v)
{
    Ways ways = {0};
    bool left = false;
    if (p->values[v].changed || p->values[v].replaced || p->values[v].loses || p->values[v].kept) return false;
    for (size_t k = 0; !left && !p->failed && k <= ways.count; k++) {
        size_t block = k == 0 ? p->values[v].block : ways.at[k - 1][0], u = k == 0 ? v : ways.at[k - 1][1];
        const MIRBasicBlock *from = &p->r->blocks[block];
        if (is_taken_in(p, block, u)) continue;
        size_t next[2] = {from->has_succ_true ? from->succ_true : NONE, from->has_succ_false ? from->succ_false : NONE};
        left = next[0] == NONE && next[1] == NONE;
        for (size_t n = 0; n < 2 && !left; n++) {
            size_t as = NONE;
            bool seen = false;
            if (next[n] == NONE) continue;
            left = !goes_on(p, block, next[n], u, &as);
            for (size_t w = 0; w < ways.count && !seen; w++) seen = ways.at[w][0] == next[n] && ways.at[w][1] == as;
            if (left || seen) continue;
            if (!mir_value_grow((void **)&ways.at, ways.count, &ways.capacity, sizeof(*ways.at))) {
                p->failed = true;
                break;
            }
            ways.at[ways.count][0] = next[n];
            ways.at[ways.count++][1] = as;
        }
    }
    free(ways.at);
    return left;
}

static bool is_entry(Plan *p, size_t v)
{
    size_t param = p->bindings[p->values[v].binding].param;
    for (size_t u = 0; param == NONE && u < p->value_count; u++)
        if (p->values[u].entry && group_of(p, u) == group_of(p, v)) return true;
    return param != NONE;
}

/* The parameter goes to the result and nowhere else, as it was passed. */
static bool only_in_result(Plan *p, size_t v)
{
    const Value *group = &p->values[group_of(p, v)];
    bool returned = false;
    if (group->changed || group->replaced || group->loses || group->kept) return false;
#define SAME(u) ((u) != NONE && group_of(p, (u)) == group_of(p, v))
    for (size_t k = 0; k < p->part_count; k++) {
        if (!(p->parts[k].gives && SAME(p->parts[k].giver)) && !SAME(p->parts[k].from)) continue;
        if (!mir_value_store_returns(&p->stores[p->parts[k].store])) return false;
        returned = true;
    }
    for (size_t k = 0; k < p->store_count; k++) {
        const Store *s = &p->stores[k];
        if (!(s->gives && SAME(s->giver)) && !SAME(s->from)) continue;
        if (!mir_value_store_returns(s)) return false;
        returned = true;
    }
#undef SAME
    return returned;
}

/* Something in the result was made here, or changed. */
static bool result_is_own(Plan *p)
{
#define CHANGED(v) (p->values[group_of(p, (v))].changed || p->values[group_of(p, (v))].replaced || \
    p->values[group_of(p, (v))].loses)
    for (size_t k = 0; k < p->store_count; k++) {
        const Store *s = &p->stores[k];
        bool parts = false;
        if (!mir_value_store_returns(s)) continue;
        for (size_t i = 0; i < p->part_count; i++) {
            const Part *part = &p->parts[i];
            if (part->store != k) continue;
            parts = true;
            if (part->from == NONE ? part->born && !mir_value_holds_nothing(p->r, part->site, part->type)
                    : !is_entry(p, part->from) || CHANGED(part->from)) return true;
        }
        if (s->from == NONE ? s->born && !parts && !mir_value_holds_nothing(p->r, s->source, s->type)
                : !is_entry(p, s->from) || CHANGED(s->from)) return true;
    }
#undef CHANGED
    return false;
}

uint64_t mir_value_plan_params_viewed(Plan *p, uint64_t whole)
{
    uint64_t viewed = 0;
    if (whole == 0 || p->r->return_type_name == NULL ||
        mir_storage_kind(p->r->program, p->r->return_type_name) != MIR_STORAGE_OWNED || result_is_own(p)) return 0;
    for (size_t v = 0; v < p->value_count; v++) {
        size_t param = p->bindings[p->values[v].binding].param;
        if (p->values[v].entry && param < 64 && ((whole >> param) & 1) && only_in_result(p, v))
            viewed |= UINT64_C(1) << param;
    }
    /* Put together from several, a result would have to copy the rest of
     * them for every caller as soon as one of them is borrowed. */
    return viewed == whole && (viewed & (viewed - 1)) == 0 && mir_value_result_params(p) == 0 ? viewed : 0;
}

static bool gives_field(size_t giver, const ASTNode *site, size_t v, const char *field)
{
    return giver == v && site != NULL && mir_value_place_depth(site) == 1 && strcmp(ast_member_name(site), field) == 0;
}

/* Every field with storage is given away somewhere, or of no use. */
static bool uses_each_field(Plan *p, size_t v)
{
    const MIRValueBinding *binding = &p->bindings[p->values[v].binding];
    const MIRDeclHeader *record = mir_storage_record(p->r->program, mir_value_param_type(p->r, binding->param));
    size_t count = record != NULL ? mir_decl_header_field_count(record) : 0;
    for (size_t f = 0; f < count; f++) {
        const MIRDeclField *field = mir_decl_header_field(record, f);
        bool given = mir_storage_kind(p->r->program, mir_decl_field_type_name(field)) != MIR_STORAGE_OWNED ||
            !mir_value_field_is_touched(p->r, binding->param, mir_decl_field_name(field));
        for (size_t k = 0; k < p->part_count && !given; k++)
            given = (p->parts[k].gives || p->parts[k].moves) && gives_field(p->parts[k].gives ? p->parts[k].named
                : p->parts[k].from, p->parts[k].site, v, mir_decl_field_name(field));
        for (size_t k = 0; k < p->store_count && !given; k++)
            given = p->stores[k].gives && gives_field(p->stores[k].named, p->stores[k].source, v, mir_decl_field_name(field));
        if (!given) return false;
    }
    return count != 0;
}

/* The routine changes the Array it was passed in place. A caller that goes
 * on with it sees that, and would not in a copy. For a record the checker
 * has asked for a copy already. */
static bool shows_change(Plan *p, size_t v)
{
    if (strncmp(mir_value_param_type(p->r, p->bindings[p->values[v].binding].param), "Array<", 6) != 0) return false;
    for (size_t u = 0; u < p->value_count; u++)
        if (p->values[u].shown && group_of(p, u) == group_of(p, v)) return true;
    return false;
}

uint64_t mir_value_plan_params_taken(Plan *p, uint64_t *whole)
{
    uint64_t taken = 0;
    *whole = 0;
    for (size_t v = 0; v < p->value_count; v++) {
        size_t param = p->bindings[p->values[v].binding].param;
        if (!p->values[v].entry || param >= 64 || !((p->r->params_taken >> param) & 1) || !owned(p, v)) continue;
        Used used = use_of(p, v);
        if (used == USED_TO_READ) continue;
        taken |= UINT64_C(1) << param;
        if (used == USED_WHOLE ? !may_be_left(p, v) && !shows_change(p, v) : uses_each_field(p, v))
            *whole |= UINT64_C(1) << param;
    }
    return taken;
}

/* The call gives the function something of its own, and copies at most parts
 * of what it puts together for it, or all of what the function needs. */
static bool is_given(Plan *p, const ASTNode *call, size_t param, bool whole)
{
    for (size_t k = 0; k < p->store_count; k++) {
        const Store *s = &p->stores[k];
        if (s->given != call || s->given_param != param) continue;
        for (size_t i = 0; !whole && i < p->part_count; i++)
            if (p->parts[i].store == k && p->parts[i].site == s->source && mir_value_part_copies(p, &p->parts[i]))
                return false;
        return true;
    }
    return false;
}

/* The result of the call is only looked at here. */
static bool result_passes_by(Plan *p, const ASTNode *call)
{
    for (size_t k = 0; k < p->part_count; k++)
        if (p->parts[k].site == call) return false;
    for (size_t k = 0; k < p->store_count; k++) {
        const Store *s = &p->stores[k];
        if (s->source == call)
            return s->given == NULL && s->place == NONE && s->value != NONE && !mir_value_store_returns(s) &&
                use_of(p, s->value) == USED_TO_READ;
    }
    return true;
}

/* The result of the call is the result here, and lies in a parameter. */
static bool result_goes_up(const Plan *p, const ASTNode *call, const ASTNode *site)
{
    size_t binding = mir_value_root_binding(p, site);
    for (size_t k = 0; binding != NONE && p->bindings[binding].param != NONE && k < p->store_count; k++)
        if (p->stores[k].source == call) return mir_value_store_returns(&p->stores[k]);
    return false;
}

/* The caller needs a copy of something it then only looks at in the result,
 * or hands on for others to look at. A view would do for that. */
static bool copies_to_look(Plan *p, const ASTNode *call, size_t param)
{
    for (size_t k = 0; k < p->part_count; k++) {
        const Store *s = &p->stores[p->parts[k].store];
        if (s->given == call && s->given_param == param && p->parts[k].site == s->source)
            return mir_value_part_copies(p, &p->parts[k]) &&
                (result_passes_by(p, call) || result_goes_up(p, call, s->source));
    }
    return false;
}

typedef struct
{
    Plan *p;
    void (*deny)(void *context, MIRRoutine *callee, uint64_t params);
    void *context;
    bool hold;
} Takes;

static void visit_take(ASTNode *node, void *context)
{
    Takes *t = context;
    MIRRoutine *callee = node->type == AST_CALL ? (MIRRoutine *)mir_direct_callee(t->p->r, node) : NULL;
    uint64_t denied = 0;
    for (size_t q = 0; callee != NULL && callee->params_taken != 0 && q < callee->param_count && q < 64; q++)
        if (((callee->params_taken >> q) & 1) && !is_given(t->p, node, q, (callee->params_whole >> q) & 1)) denied |= UINT64_C(1) << q;
    t->hold &= denied == 0;
    for (size_t q = 0; t->deny != NULL && callee != NULL && callee->params_viewed != 0 && q < 64; q++)
        if (((callee->params_viewed & callee->params_taken) >> q) & 1)
            denied |= copies_to_look(t->p, node, q) ? UINT64_C(1) << q : 0;
    if (denied != 0 && t->deny != NULL) t->deny(t->context, callee, denied);
}

bool mir_value_takes_hold(Plan *p, void (*deny)(void *context, MIRRoutine *callee, uint64_t params), void *context)
{
    Takes t = {.p = p, .deny = deny, .context = context, .hold = true};
    for (size_t b = 0; mir_value_routine_has_plan(p->r) && b < p->r->block_count; b++)
        for (size_t i = 0; p->r->blocks[b].is_reachable && i < p->r->blocks[b].instruction_count; i++)
            if (!mir_value_release_planned(&p->r->blocks[b].instructions[i]))
                mir_value_walk_instruction(&p->r->blocks[b].instructions[i], visit_take, &t);
    return t.hold;
}
