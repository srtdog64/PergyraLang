/* Where the slices that lie in values look.
 *
 * A record may hold a slice of an Array beside storage of its own, or a
 * slice may come out of a call. Such a value is a keeper: the Arrays its
 * slices look at stay until it is done, and nobody can copy them for it. A
 * record made from another one looks where that one looks. */

#include "mir_value_release_internal.h"

#include <stdlib.h>
#include <string.h>

#include "mir_call_fact.h"

#define NONE MIR_VALUE_NONE
#define RESULT MIR_VALUE_RESULT
#define INOUT MIR_VALUE_INOUT
#define HERE MIR_VALUE_KEEPS_HERE
typedef MIRValuePlan Plan;
typedef MIRValueRow Value;
typedef MIRValueLook Look;

static size_t root_of(const Plan *p, size_t v)
{
    while (p->values[v].looks_at != NONE) v = p->values[v].looks_at;
    return v;
}

/* The group that says where the slices in a value look. */
static size_t keeper_of(Plan *p, size_t v)
{
    return HERE(v) ? mir_value_plan_group(p, root_of(p, v)) : v;
}

static MIRParamLooks *params_of(Plan *p, size_t keeper)
{
    return keeper == RESULT ? &p->result_looks : keeper == INOUT ? &p->inout_looks : &p->values[keeper].looks;
}

void mir_value_add_look(Plan *p, size_t value, size_t param, bool whole)
{
    if (!mir_value_grow((void **)&p->looks, p->look_count, &p->look_capacity, sizeof(*p->looks))) p->failed = true;
    else p->looks[p->look_count++] = (Look){p->keeper, value, param, p->reading_block, whole};
}

size_t mir_value_keeper_at(Plan *p, const ASTNode *place)
{
    const ASTNode *root = place;
    while (root != NULL && (root->type == AST_MEMBER_ACCESS || root->type == AST_ARRAY_ACCESS))
        root = root->type == AST_MEMBER_ACCESS ? ast_member_object(root) : ast_array_access_array(root);
    size_t b = mir_value_binding_named(p, root), object = mir_value_object_named(p, root), v = NONE;
    if (b == NONE) return NONE;
    if (b == p->objects) {
        const MIRDeclHeader *whole = mir_object_of(p->r, place);
        const MIRDeclField *field = mir_object_field(p->r, place);
        uint32_t id = ast_identifier_binding_syntax_id(root);
        if (whole != NULL ? !mir_object_keeps_slices(p->r->program, whole) : field == NULL || !field->keeps_slices)
            return NONE;
        if (object != NONE) return mir_value_touched(p, object);
        p->keeper_object = p->keeper_object == 0 || p->keeper_object == id ? id : UINT32_MAX;
        return INOUT;
    }
    if (p->bindings[b].param != NONE && mir_value_touched(p, b) == NONE) return p->bindings[b].in_out ? INOUT : NONE;
    v = mir_value_touched(p, b);
    if (v != NONE) p->values[v].keeps = true;
    return v;
}

size_t mir_value_call_keeper(Plan *p, const ASTNode *call)
{
    const MIRRoutine *callee = mir_direct_callee(p->r, call);
    size_t keeper = NONE;
    if (callee->kind == MIR_SCOPE_METHOD && mir_value_receivers(callee) == 0 &&
        mir_object_declaration(callee->program, callee->owner_name) != NULL) return NONE;
    for (size_t q = 0; q < callee->param_count; q++) {
        const char *type = mir_value_param_type(callee, q);
        const ASTNode *actual = mir_value_call_actual(callee, call, q);
        if (mir_object_declaration(callee->program, type) == NULL && (!mir_storage_has_slices(callee->program, type) ||
                callee->param_abi_facts[q].carriage != MIR_PARAM_CARRIAGE_VALUE_RESULT)) continue;
        size_t at = actual == NULL ? NONE : mir_value_keeper_at(p, actual);
        if (at == NONE || (keeper != NONE && keeper != at)) return NONE;
        keeper = at;
    }
    return keeper;
}

MIRValueStay mir_value_argument_stays(Plan *p, const ASTNode *call, size_t param, const MIRValueLent *how)
{
    const MIRRoutine *callee = mir_direct_callee(p->r, call);
    uint64_t bit = param < 64 ? UINT64_C(1) << param : 0;
    bool kept = how->stay != MIR_VALUE_STAYS_NOT && (callee->result_keeps.any & bit), into = callee->inout_keeps.any & bit;
    uint64_t whole = (kept ? callee->result_keeps.whole : 0) | (into ? callee->inout_keeps.whole : 0);
    if (!kept && !into) return MIR_VALUE_STAYS_NOT;
    p->keeper = into ? mir_value_call_keeper(p, call) : how->keeper;
    if ((kept && into) || p->keeper == NONE || (kept && how->stay == MIR_VALUE_STAYS_ASTRAY)) return MIR_VALUE_STAYS_ASTRAY;
    return (whole & bit) ? MIR_VALUE_STAYS_WHOLE : MIR_VALUE_STAYS_SLICES;
}

static bool add_lead(Plan *p, size_t keeper, size_t value, size_t block)
{
    for (size_t k = 0; k < p->lead_count; k++)
        if (p->leads[k].keeper == keeper && p->leads[k].value == value && p->leads[k].block == block) return false;
    if (HERE(keeper) && mir_value_plan_group(p, value) == keeper) return false;
    if (!mir_value_grow((void **)&p->leads, p->lead_count, &p->lead_capacity, sizeof(*p->leads))) p->failed = true;
    else p->leads[p->lead_count++] = (Look){keeper, value, NONE, block, true};
    return !p->failed;
}

static bool follow(Plan *p, const Look *look)
{
    size_t keeper = keeper_of(p, look->keeper), before = p->lead_count;
    MIRParamLooks *params = params_of(p, keeper), found = *params;
    if (look->value == NONE) {
        uint64_t bit = UINT64_C(1) << p->bindings[look->param].param;
        found.any |= bit;
        if (look->whole) found.whole |= bit;
    } else {
        size_t from = keeper_of(p, look->value), root = root_of(p, look->value);
        uint64_t of = p->values[from].of_params | p->values[look->value].of_params;
        /* A slice of a value looks at storage of that value. */
        bool whole = look->whole || p->bindings[p->values[look->value].binding].is_slice;
        found.any |= p->values[from].looks.any | of;
        found.whole |= p->values[from].looks.whole | (whole ? of : 0);
        for (size_t k = 0; from != keeper && k < before; k++)
            if (p->leads[k].keeper == from) add_lead(p, keeper, p->leads[k].value, look->block);
        if (look->whole || (whole && root != look->value)) add_lead(p, keeper, root, look->block);
    }
    bool grew = found.any != params->any || found.whole != params->whole || p->lead_count != before;
    *params = found;
    return grew;
}

/* The blocks that run after `from`, which is one of them in a loop. */
static bool *blocks_after(const MIRRoutine *r, size_t from)
{
    bool *after = calloc(r->block_count, sizeof(*after)), grew = after != NULL;
    for (size_t at = from; grew; at = 0) {
        grew = false;
        for (size_t b = at; b < r->block_count; b++) {
            const MIRBasicBlock *block = &r->blocks[b];
            size_t next[2] = {block->has_succ_true ? block->succ_true : NONE, block->has_succ_false ? block->succ_false : NONE};
            for (size_t s = 0; (b == from || after[b]) && s < 2; s++) {
                if (next[s] == NONE || after[next[s]]) continue;
                after[next[s]] = grew = true;
            }
        }
    }
    return after;
}

static bool is_joined_in(const Plan *p, size_t v, size_t b)
{
    const MIRBasicBlock *block = &p->r->blocks[b];
    for (size_t i = 0; p->values[v].block == b && i < block->instruction_count; i++)
        if (block->instructions[i].kind == MIR_INST_PHI && block->instructions[i].result_name != NULL &&
            strcmp(block->instructions[i].result_name, p->values[v].name) == 0) return true;
    return false;
}

static bool fits(const Plan *p, size_t object, size_t b, uint8_t needed)
{
    const Value *row = &p->values[object];
    return mir_value_dominates(p->r, row->block, b) &&
        !((needed & MIR_VALUE_LIVE_IN) && (b == row->block || mir_value_join_takes(p, b, object)));
}

/* What is needed in a block is needed on every way there. */
static void reach_back(Plan *p, size_t object)
{
    Value *row = &p->values[object];
    for (bool grew = true; grew && !row->unknown;) {
        grew = false;
        for (size_t b = p->r->block_count; b-- > 0;) {
            const MIRBasicBlock *block = &p->r->blocks[b];
            size_t next[2] = {block->has_succ_true ? block->succ_true : NONE, block->has_succ_false ? block->succ_false : NONE};
            uint8_t *at = mir_value_plan_state(p, b, object), now = *at;
            for (size_t s = 0; block->is_reachable && s < 2; s++)
                if (next[s] != NONE && (*mir_value_plan_state(p, next[s], object) & MIR_VALUE_LIVE_IN)) now |= MIR_VALUE_LIVE_OUT;
            if ((now & MIR_VALUE_LIVE_OUT) && b != row->block) now |= MIR_VALUE_LIVE_IN;
            if (now == *at) continue;
            row->unknown |= !fits(p, object, b, now);
            *at = now;
            grew = true;
        }
    }
}

/* `from`: the block in which the value came to look at the object. */
static void outlive(Plan *p, size_t object, size_t v, size_t from)
{
    size_t group = mir_value_plan_group(p, v);
    Value *row = &p->values[object];
    bool *after = NULL;
    for (size_t u = 0; u < p->value_count; u++) {
        if (mir_value_plan_group(p, u) != group) continue;
        for (size_t b = 0; b < p->r->block_count && !row->unknown; b++) {
            uint8_t needed = *mir_value_plan_state(p, b, u) & (MIR_VALUE_LIVE_IN | MIR_VALUE_LIVE_OUT);
            if (is_joined_in(p, u, b)) needed |= MIR_VALUE_LIVE_IN;
            uint8_t *at = mir_value_plan_state(p, b, object);
            if ((needed & ~*at) == 0) continue;
            if (from != NONE && !fits(p, object, b, needed)) {
                if (after == NULL && (after = blocks_after(p->r, from)) == NULL) p->failed = row->unknown = true;
                else if (!after[b]) needed &= b == from ? MIR_VALUE_LIVE_OUT : 0;
            }
            row->unknown |= needed != 0 && !fits(p, object, b, needed);
            *at |= needed;
        }
    }
    free(after);
    reach_back(p, object);
}

void mir_value_outlive(Plan *p, size_t object, size_t v)
{
    size_t keeper = keeper_of(p, object);
    outlive(p, object, v, NONE);
    for (size_t k = 0; k < p->lead_count; k++)
        if (p->leads[k].keeper == keeper) outlive(p, p->leads[k].value, v, NONE);
}

void mir_value_settle_looks(Plan *p)
{
    for (bool grew = true; grew && !p->failed;) {
        grew = false;
        for (size_t k = 0; k < p->look_count; k++) grew |= follow(p, &p->looks[k]);
    }
    for (size_t k = 0; k < p->lead_count; k++)
        if (HERE(p->leads[k].keeper)) outlive(p, p->leads[k].value, p->leads[k].keeper, p->leads[k].block);
    /* A part of a parameter that is released under a slice. */
    for (size_t k = 0; k < p->look_count; k++) {
        uint64_t params = params_of(p, keeper_of(p, p->looks[k].keeper))->whole;
        for (size_t b = 0; b < p->binding_count; b++)
            if (p->bindings[b].param != NONE && ((params >> p->bindings[b].param) & 1))
                p->bindings[b].looped |= p->bindings[b].loses;
    }
}

bool mir_value_lose_looks(Plan *p)
{
    bool lost = false;
    for (size_t k = 0; k < p->lead_count; k++) {
        size_t keeper = p->leads[k].keeper, v = p->leads[k].value;
        const Value *group = &p->values[mir_value_plan_group(p, v)];
        if (group->unknown && p->values[v].unknown) continue;
        if (!HERE(keeper) ? !group->born
                : !p->values[mir_value_plan_group(p, keeper)].unknown && !group->loses && !group->replaced) continue;
        mir_value_lose(p, v);
        lost = true;
    }
    return lost;
}

bool mir_value_leads_to_local(Plan *p, size_t v, bool owned)
{
    if (v == NONE) return false;
    size_t root = mir_value_plan_group(p, root_of(p, v));
    bool found = mir_value_made_here(p, root) && !(owned && p->values[root].unknown);
    for (size_t k = 0; k < p->lead_count && !found; k++) {
        if (p->leads[k].keeper != root) continue;
        const Value *group = &p->values[mir_value_plan_group(p, p->leads[k].value)];
        found = group->born && !(owned && group->unknown);
    }
    return found;
}

uint64_t mir_value_params_behind(Plan *p, size_t v)
{
    if (v == NONE) return 0;
    const Value *root = &p->values[mir_value_plan_group(p, root_of(p, v))];
    return p->values[mir_value_plan_group(p, v)].of_params | root->of_params | root->looks.any;
}
