/* What the functions of a program promise each other about storage.
 *
 * returns_owned_value: every result is storage of its own, the caller's.
 * params_read:         nothing of this parameter is kept once the call and
 *                      its result are done.
 * result_sees:         the result may look into this parameter.
 * result_keeps:        slices in the result may look at this parameter.
 * inout_keeps:         slices it leaves in inout records and objects may.
 * params_lose:         parts of this inout record are released when they are
 *                      stored over, which needs every caller to own them.
 * params_taken:        every caller gives this away, or a copy of it, and the
 *                      routine releases what is left of it.
 * params_whole:        of those, what the routine changes or hands on whole.
 * params_viewed:       of those, what a result without storage of its own
 *                      could be a view of.
 * params_spent:        no caller releases what it passes here, so a copy
 *                      would only leave the original behind.
 *
 * Each promise starts as if it held and is taken back where a body or a
 * caller does not keep it, until nothing changes. */

#include "mir_value_release_internal.h"

#include <stdlib.h>
#include <string.h>

#include "mir_call_fact.h"
#include "mir_source_emit_predicates.h"

#define NONE MIR_VALUE_NONE
#define owned mir_value_plan_owns
typedef MIRValuePlan Plan;
typedef MIRValueStore Store;
typedef MIRValueCalls CallGraph;
#define add_pair mir_value_add_pair

void mir_value_walk_instruction(const MIRInstruction *inst, void (*visit)(ASTNode *, void *), void *context)
{
    ASTNode *roots[3] = {inst->expr0, inst->expr1, NULL};
    if (mir_instruction_source_is_defer_stmt(inst)) roots[2] = mir_defer_part_statement(inst);
    if (inst->kind == MIR_INST_BRANCH && inst->branch_shape == MIR_BRANCH_MATCH_CASE) roots[2] = inst->match_case_guard;
    for (size_t e = 0; e < 3; e++)
        if (roots[e] != NULL) ast_visit_nodes(roots[e], visit, context);
}

void mir_value_walk(const MIRRoutine *r, void (*visit)(ASTNode *, void *), void *context)
{
    for (size_t b = 0; b < r->block_count; b++)
        for (size_t i = 0; i < r->blocks[b].instruction_count; i++)
            mir_value_walk_instruction(&r->blocks[b].instructions[i], visit, context);
}

void mir_value_walk_body(const MIRRoutine *r, void (*visit)(ASTNode *, void *), void *context)
{
    if (mir_value_routine_has_plan(r)) mir_value_walk(r, visit, context);
    else if (r->ast != NULL) ast_visit_nodes(r->ast, visit, context);
}

static bool result_can_be_made(const MIRRoutine *r)
{
    return mir_value_routine_has_plan(r) && !r->ast->is_async_decl &&
        mir_storage_kind(r->program, r->return_type_name) == MIR_STORAGE_OWNED;
}

/* An Array with elements among the parts a constructor takes. */
static bool has_array(const MIRRoutine *r, const ASTNode *expr, const char *type)
{
    MIRStorageCase made;
    if (mir_value_literal_part(r, expr, type) != NULL) return ast_array_literal_count(expr) != 0;
    if (!mir_value_constructed(r, expr, type, &made)) return false;
    for (size_t i = 0; i < made.count; i++)
        if (has_array(r, ast_call_argument(expr, i), mir_value_argument_part(&made, expr, i))) return true;
    return false;
}

bool mir_value_store_makes_parts(Plan *p, size_t store)
{
    const Store *s = &p->stores[store];
    MIRStorageCase made;
    if (mir_value_holds_nothing(p->r, s->source, s->type)) return false;
    if (!mir_value_constructed(p->r, s->source, s->type, &made) || has_array(p->r, s->source, s->type)) return true;
    for (size_t k = 0; k < p->part_count; k++) {
        const MIRValuePart *part = &p->parts[k];
        if (part->store == store && ((part->born && !mir_value_holds_nothing(p->r, part->site, part->type)) ||
                mir_value_leads_to_local(p, part->from, true))) return true;
    }
    for (size_t k = 0; k < p->sight_count; k++)
        if (p->sights[k].store == store && mir_value_leads_to_local(p, p->sights[k].value, true)) return true;
    return false;
}

/* One result that was made here is enough: the other returns copy theirs. A
 * record made of what the caller passed is a view of that: a copy would cost
 * every caller as much as all it looks at. A result without storage goes
 * with either of them. */
bool mir_value_result_is_made(Plan *p)
{
    bool made = false;
    if (!result_can_be_made(p->r)) return false;
    for (size_t k = 0; k < p->store_count; k++) {
        const Store *s = &p->stores[k];
        if (!mir_value_store_returns(s)) continue;
        if ((s->born && mir_value_store_makes_parts(p, k)) || mir_value_leads_to_local(p, s->from, true) ||
            mir_value_store_sees_local(p, k)) return true;
        made |= s->born;
    }
    for (size_t k = 0; k < p->sight_count; k++) {
        if (!mir_value_store_returns(&p->stores[p->sights[k].store])) continue;
        if (mir_value_leads_to_local(p, p->sights[k].value, true)) return true;
    }
    for (size_t k = 0; k < p->made_count; k++)
        if (p->made[k].store != NONE && mir_value_store_returns(&p->stores[p->made[k].store])) return true;
    return made && mir_value_result_params(p) == 0;
}

/* Every result of a function that returns nothing but empty values is one. */
static void find_empty_results(MIRProgram *mir)
{
    for (size_t i = 0; i < mir->routine_count; i++)
        mir->routines[i].returns_empty = result_can_be_made(&mir->routines[i]);
    for (bool changed = true; changed;) {
        changed = false;
        for (size_t i = 0; i < mir->routine_count; i++) {
            MIRRoutine *r = &mir->routines[i];
            for (size_t b = 0; r->returns_empty && b < r->block_count; b++)
                for (size_t k = 0; k < r->blocks[b].instruction_count; k++) {
                    const MIRInstruction *inst = &r->blocks[b].instructions[k];
                    ASTNode *roots[2] = {NULL, NULL};
                    if (inst->kind != MIR_INST_RETURN || !r->blocks[b].is_reachable ||
                        (mir_instruction_executable_roots(r, inst, roots, NULL, NULL) &&
                         mir_value_holds_nothing(r, roots[0], r->return_type_name))) continue;
                    r->returns_empty = false;
                    changed = true;
                }
        }
    }
}

static void add_call(ASTNode *node, void *context)
{
    CallGraph *g = context;
    const MIRRoutine *callee = node->type == AST_CALL ? mir_direct_callee(g->caller, node) : NULL;
    if (callee != NULL) add_pair(g, callee);
}

/* Records given to a parameter that loses parts, in the whole routine. */
typedef struct
{
    const MIRRoutine *r;
    size_t count;
    bool deny, denied;
} Passes;

static void visit_pass(ASTNode *node, void *context)
{
    Passes *passes = context;
    MIRRoutine *callee = node->type == AST_CALL ? (MIRRoutine *)mir_direct_callee(passes->r, node) : NULL;
    if (callee == NULL || callee->params_lose == 0) return;
    for (size_t i = 0; i < callee->param_count && i < 64; i++)
        passes->count += (callee->params_lose >> i) & 1;
    if (passes->deny) callee->params_lose = 0;
    passes->denied |= passes->deny;
}

static bool pass_is_owned(Plan *p, const MIRValuePassed *passed)
{
    return passed->value != NONE ? owned(p, passed->value)
        : passed->param != NONE && ((p->r->params_lose >> p->bindings[passed->param].param) & 1);
}

bool mir_value_passes_hold(Plan *p)
{
    Passes passes = {.r = p->r};
    size_t held = 0;
    mir_value_walk_body(p->r, visit_pass, &passes);
    for (size_t k = 0; k < p->passed_count; k++) {
        const MIRValuePassed *passed = &p->passed[k];
        if (!((passed->callee->params_lose >> passed->ordinal) & 1)) continue;
        if (!pass_is_owned(p, passed)) return false;
        held++;
    }
    return held == passes.count;
}

typedef struct
{
    MIRProgram *mir;
    size_t *first, *callers;    /* of each routine */
    size_t *work, waiting;
    bool *queued, *passes;
    uint64_t *spends;           /* of each routine, MIRValuePlan.spends */
    bool denied;                /* a field of an object releases nothing now */
} Settle;

/* Look at a routine again that still has a promise to lose, or a caller's
 * part in one. */
static void queue(Settle *t, size_t i)
{
    const MIRRoutine *r = &t->mir->routines[i];
    if (t->queued[i] || !mir_value_routine_has_plan(r) || (!t->passes[i] && !r->returns_owned_value &&
            r->params_read == 0 && r->params_lose == 0 && r->params_taken == 0 && !t->mir->objects_followed)) return;
    t->queued[i] = true;
    t->work[t->waiting++] = i;
}

static void queue_callers(Settle *t, size_t i)
{
    for (size_t k = t->first[i]; k < t->first[i + 1]; k++) queue(t, t->callers[k]);
}

/* A record the caller does not own loses no part: the callee keeps what it
 * stores over, as does whoever else holds it. */
static void deny_passes(Settle *t, Plan *p)
{
    if (mir_value_passes_hold(p)) return;
    for (size_t k = 0; k < p->passed_count; k++) {
        const MIRValuePassed *passed = &p->passed[k];
        MIRRoutine *callee = (MIRRoutine *)passed->callee;
        uint64_t bit = UINT64_C(1) << passed->ordinal;
        if (!(callee->params_lose & bit) || pass_is_owned(p, passed)) continue;
        callee->params_lose &= ~bit;
        queue(t, (size_t)(callee - t->mir->routines));
    }
    if (mir_value_passes_hold(p)) return;
    Passes all = {.r = p->r, .deny = true};
    mir_value_walk(p->r, visit_pass, &all);
    for (size_t i = 0; i < t->mir->routine_count; i++)
        if (t->mir->routines[i].params_lose == 0) queue(t, i);
}

/* A caller that goes on needing what it passes copies what the callee takes
 * whole. Any other parameter the callee borrows again. */
static void deny_take(void *context, MIRRoutine *callee, uint64_t params)
{
    Settle *t = context;
    size_t i = (size_t)(callee - t->mir->routines);
    if ((callee->params_taken & params) == 0) return;
    callee->params_taken &= ~params;
    callee->params_whole &= ~params;
    queue(t, i);
    queue_callers(t, i);
}

static void settle_taken(Settle *t, MIRRoutine *r, Plan *p)
{
    uint64_t whole, taken = mir_value_plan_params_taken(p, &whole);
    uint64_t viewed = mir_value_plan_params_viewed(p, whole & r->params_whole);
    (void)mir_value_takes_hold(p, deny_take, t);
    deny_take(t, r, r->params_taken & ~taken);
    bool same = viewed == r->params_viewed;
    r->params_viewed = viewed;
    if ((r->params_whole & ~whole) == 0 && same) return;
    r->params_whole &= whole;
    queue_callers(t, (size_t)(r - t->mir->routines));
}

/* What a result leads into is known before any caller looks at one that the
 * routine no longer makes. */
static bool settle_sees(Settle *t, size_t i, bool *grew)
{
    MIRRoutine *r = &t->mir->routines[i];
    Plan p;
    bool valid = mir_value_plan_make(&p, r);
    uint64_t sees = valid ? r->result_sees | mir_value_plan_result_sees(&p) : 0;
    if (valid && p.objects != NONE && ((sees >> MIR_VALUE_OBJECTS) & 1)) {
        *grew |= !r->result_sees_objects;
        r->result_sees_objects = true;
        sees &= ~(UINT64_C(1) << MIR_VALUE_OBJECTS);
    }
    mir_value_plan_free(&p);
    if (!valid) return false;
    *grew |= sees != r->result_sees;
    r->result_sees = sees;
    return true;
}

static bool settle_dropped(Settle *t, const bool *dropped)
{
    for (bool grew = true; grew;) {
        grew = false;
        for (size_t i = 0; i < t->mir->routine_count; i++)
            if (dropped[i] && mir_value_routine_has_plan(&t->mir->routines[i]) && !settle_sees(t, i, &grew)) return false;
    }
    return true;
}

static bool settle_routine(Settle *t, size_t i)
{
    MIRRoutine *r = &t->mir->routines[i];
    Plan p;
    bool valid = mir_value_plan_make(&p, r);
    if (valid) {
        bool made = r->returns_owned_value && mir_value_result_is_made(&p);
        uint64_t read = r->params_read & mir_value_plan_params_read(&p);
        uint64_t sees = r->result_sees | mir_value_plan_result_sees(&p);
        bool objects = r->result_sees_objects || (p.objects != NONE && ((sees >> MIR_VALUE_OBJECTS) & 1));
        if (p.objects != NONE) sees &= ~(UINT64_C(1) << MIR_VALUE_OBJECTS);
        MIRParamLooks keeps = {r->result_keeps.any | p.result_looks.any, r->result_keeps.whole | p.result_looks.whole};
        MIRParamLooks into = {r->inout_keeps.any | p.inout_looks.any, r->inout_keeps.whole | p.inout_looks.whole};
        bool changed = made != r->returns_owned_value || read != r->params_read || sees != r->result_sees ||
            objects != r->result_sees_objects || memcmp(&keeps, &r->result_keeps, sizeof(keeps)) != 0 ||
            memcmp(&into, &r->inout_keeps, sizeof(into)) != 0;
        t->denied |= mir_value_apply_denials(&p);
        r->result_sees_objects = objects;
        deny_passes(t, &p);
        settle_taken(t, r, &p);
        t->spends[i] = p.spends;
        /* What a routine returns without a copy is another question. */
        bool again = made != r->returns_owned_value;
        r->returns_owned_value = made;
        r->params_read = read;
        r->result_sees = sees;
        r->result_keeps = keeps;
        r->inout_keeps = into;
        bool grew = false;
        if (again) valid = settle_sees(t, i, &grew);
        if (again) queue(t, i);
        if (changed) queue_callers(t, i);
    }
    mir_value_plan_free(&p);
    return valid;
}

static bool settle_all(Settle *t)
{
    while (t->waiting != 0) {
        size_t i = t->work[--t->waiting];
        t->queued[i] = false;
        if (!settle_routine(t, i)) return false;
    }
    return true;
}

/* A routine may release what an object holds when it stores over it, or
 * calls a routine that may. */
static bool settle_object_losses(Settle *t, const CallGraph *g)
{
    MIRProgram *mir = t->mir;
    if (!mir->objects_followed) return true;
    for (size_t i = 0; i < mir->routine_count; i++) mir->routines[i].objects_lose = false;
    bool *loses = calloc(mir->routine_count + 1, sizeof(*loses));
    bool valid = loses != NULL;
    for (size_t i = 0; valid && i < mir->routine_count; i++) {
        Plan p;
        if (!mir_value_routine_has_plan(&mir->routines[i])) continue;
        valid = mir_value_plan_make(&p, &mir->routines[i]);
        loses[i] = p.stores_over;
        mir_value_plan_free(&p);
    }
    for (bool grew = valid; grew;) {
        grew = false;
        for (size_t k = 0; k < g->count; k++) {
            size_t caller = g->pairs[k * 2], callee = g->pairs[k * 2 + 1];
            if (loses[caller] || !loses[callee] || !mir_value_takes_objects(&mir->routines[callee])) continue;
            loses[caller] = grew = true;
        }
    }
    for (size_t i = 0; valid && i < mir->routine_count; i++) mir->routines[i].objects_lose = loses[i];
    free(loses);
    return valid;
}

static void promise_all(MIRRoutine *r)
{
    r->objects_lose = r->result_sees_objects = false;
    bool planned = mir_value_routine_has_plan(r) && !r->ast->is_async_decl;
    r->returns_owned_value = result_can_be_made(r);
    r->params_read = r->params_lose = r->result_sees = r->params_spent = 0;
    r->params_taken = r->params_whole = mir_value_params_to_take(r);
    r->params_viewed = 0;
    r->result_keeps = r->inout_keeps = (MIRParamLooks){0};
    for (size_t q = 0; planned && q < r->param_count; q++) {
        if (!mir_value_param_is_followed(r, q)) continue;
        r->params_read |= UINT64_C(1) << q;
        if (r->param_abi_facts[q].carriage == MIR_PARAM_CARRIAGE_VALUE_RESULT)
            r->params_lose |= UINT64_C(1) << q;
    }
}

/* A parameter no body stores into loses nothing, whoever calls. */
static bool drop_empty_losses(MIRProgram *mir)
{
    for (bool changed = true; changed;) {
        changed = false;
        for (size_t i = 0; i < mir->routine_count; i++) {
            MIRRoutine *r = &mir->routines[i];
            Plan p;
            if (r->params_lose == 0) continue;
            if (!mir_value_plan_make(&p, r)) { mir_value_plan_free(&p); return false; }
            uint64_t lose = r->params_lose & mir_value_plan_params_lose(&p);
            changed |= lose != r->params_lose;
            r->params_lose = lose;
            mir_value_plan_free(&p);
        }
    }
    return true;
}

static bool index_calls(Settle *t, CallGraph *g)
{
    size_t n = t->mir->routine_count;
    for (size_t i = 0; i < n; i++) {
        g->caller = &t->mir->routines[i];
        if (mir_value_routine_has_plan(g->caller)) mir_value_walk(g->caller, add_call, g);
    }
    t->first = calloc(n + 2, sizeof(*t->first));
    t->callers = calloc(g->count + 1, sizeof(*t->callers));
    t->work = calloc(n + 1, sizeof(*t->work));
    t->queued = calloc(n + 1, sizeof(*t->queued));
    t->passes = calloc(n + 1, sizeof(*t->passes));
    t->spends = calloc(n + 1, sizeof(*t->spends));
    if (g->failed || !t->first || !t->callers || !t->work || !t->queued || !t->passes || !t->spends) return false;
    for (size_t k = 0; k < g->count; k++) t->first[g->pairs[k * 2 + 1] + 2]++;
    for (size_t i = 0; i < n; i++) t->first[i + 2] += t->first[i + 1];
    for (size_t k = 0; k < g->count; k++) {
        size_t callee = g->pairs[k * 2 + 1];
        t->callers[t->first[callee + 1]++] = g->pairs[k * 2];
        t->passes[g->pairs[k * 2]] |= (t->mir->routines[callee].params_lose | t->mir->routines[callee].params_taken) != 0;
    }
    /* Somebody else calls what nobody here does. */
    for (size_t i = 0; i < n; i++)
        if (t->first[i] == t->first[i + 1]) t->mir->routines[i].params_taken = t->mir->routines[i].params_whole = 0;
    return true;
}

bool mir_value_settle_promises(MIRProgram *mir)
{
    size_t n = mir->routine_count;
    Settle t = {.mir = mir};
    CallGraph g = {.mir = mir};
    bool *dropped = calloc(n + 1, sizeof(*dropped));
    for (size_t i = 0; i < n; i++) promise_all(&mir->routines[i]);
    find_empty_results(mir);
    bool valid = dropped != NULL && mir_value_find_touched(mir) && mir_object_fields_start(mir) && drop_empty_losses(mir) && mir_value_deny_unseen(mir) &&
        index_calls(&t, &g) && settle_object_losses(&t, &g);
    for (size_t i = n; valid && i > 0; i--) queue(&t, i - 1);
    while (valid) {
        valid = settle_all(&t) && mir_value_drop_makers(mir, dropped) &&
            mir_value_spend_params(mir, t.spends, dropped) && settle_dropped(&t, dropped);
        for (size_t i = 0; valid && i < n; i++) {
            if (!dropped[i]) continue;
            queue(&t, i);
            queue_callers(&t, i);
        }
        if (t.waiting != 0 || !t.denied) {
            if (t.waiting == 0) break;
            continue;
        }
        t.denied = false;
        valid = valid && settle_object_losses(&t, &g);
        for (size_t i = n; valid && i > 0; i--) queue(&t, i - 1);
    }
    free(g.pairs);
    free(t.first);
    free(t.callers);
    free(t.work);
    free(t.queued);
    free(t.passes);
    free(t.spends);
    free(dropped);
    return valid;
}
