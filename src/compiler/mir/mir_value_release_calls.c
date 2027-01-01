/* What the functions of a program promise each other about storage.
 *
 * returns_owned_value: every result is storage of its own, the caller's.
 * params_read:         nothing of this parameter is kept once the call and
 *                      its result are done.
 * result_sees:         the result may look into this parameter.
 * params_lose:         parts of this inout record are released when they are
 *                      stored over, which needs every caller to own them.
 * params_spent:        no caller releases what it passes here, so a copy
 *                      would only leave the original behind.
 *
 * Each promise starts as if it held and is taken back where a body or a
 * caller does not keep it, until nothing changes. */

#include "mir_value_release_internal.h"

#include <stdlib.h>
#include <string.h>

#include "mir_branch_source_facts.h"
#include "mir_call_fact.h"
#include "mir_source_emit_predicates.h"

#define NONE MIR_VALUE_NONE
#define owned mir_value_plan_owns
#define group_of mir_value_plan_group
typedef MIRValuePlan Plan;
typedef MIRValueStore Store;

static bool is_text(const char *type)
{
    return type != NULL && strcmp(type, "String") == 0;
}

static void walk_instruction(const MIRInstruction *inst, void (*visit)(ASTNode *, void *), void *context)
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
            walk_instruction(&r->blocks[b].instructions[i], visit, context);
}

/* The same for a routine without a plan, whose body may have no blocks. */
static void walk_body(const MIRRoutine *r, void (*visit)(ASTNode *, void *), void *context)
{
    if (mir_value_routine_has_plan(r)) mir_value_walk(r, visit, context);
    else if (r->ast != NULL) ast_visit_nodes(r->ast, visit, context);
}

static bool result_can_be_made(const MIRRoutine *r)
{
    return mir_value_routine_has_plan(r) && !r->ast->is_async_decl &&
        mir_storage_kind(r->program, r->return_type_name) == MIR_STORAGE_OWNED &&
        (r->owner_name == NULL || strncmp(r->return_type_name, "Array<", 6) == 0);
}

/* The case that binds the name, when it takes apart what a call returned. */
static bool comes_out_of_a_call(const MIRRoutine *r, const ASTNode *node)
{
    while (node != NULL && node->type == AST_MEMBER_ACCESS) node = ast_member_object(node);
    const MIRMatchBindingTypeFact *fact = node == NULL || node->type != AST_IDENTIFIER ? NULL
        : mir_routine_match_binding_type_fact_by_binding_syntax_id(r, ast_identifier_binding_syntax_id(node));
    uint32_t subject = 0;
    for (size_t b = 0; fact != NULL && subject == 0 && b < r->block_count; b++)
        for (size_t i = 0; i < r->blocks[b].instruction_count; i++) {
            const MIRInstruction *test = &r->blocks[b].instructions[i];
            if (test->kind == MIR_INST_BRANCH && test->branch_shape == MIR_BRANCH_MATCH_CASE &&
                test->source_stable_id == fact->match_case_syntax_id && test->expr0 != NULL &&
                test->expr0->type == AST_IDENTIFIER) subject = ast_identifier_binding_syntax_id(test->expr0);
        }
    for (size_t b = 0; subject != 0 && b < r->block_count; b++)
        for (size_t i = 0; i < r->blocks[b].instruction_count; i++) {
            const MIRInstruction *def = &r->blocks[b].instructions[i];
            if (def->kind == MIR_INST_DEF && def->binding_syntax_id == subject)
                return def->expr0 != NULL && def->expr0->type == AST_CALL;
        }
    return false;
}

/* The texts in the Option or Result of a call follow the string planner
 * (mir_string_result.c), which hands them on with what the routine returns.
 * A copy for the caller would leave them behind. */
static bool returns_a_payload(const Plan *p)
{
    for (size_t k = 0; k < p->store_count; k++)
        if (p->stores[k].inst->kind == MIR_INST_RETURN && !p->stores[k].born && p->stores[k].from == NONE &&
            comes_out_of_a_call(p->r, mir_value_text_source(p->r, p->stores[k].source))) return true;
    for (size_t k = 0; k < p->part_count; k++)
        if (p->stores[p->parts[k].store].inst->kind == MIR_INST_RETURN && !p->parts[k].born &&
            p->parts[k].from == NONE &&
            comes_out_of_a_call(p->r, mir_value_text_source(p->r, p->parts[k].site))) return true;
    return false;
}

/* One result that was made here is enough: the other returns copy theirs. */
bool mir_value_result_is_made(Plan *p)
{
    if (!result_can_be_made(p->r) || returns_a_payload(p)) return false;
    for (size_t k = 0; k < p->store_count; k++) {
        const Store *s = &p->stores[k];
        if (s->inst->kind != MIR_INST_RETURN) continue;
        size_t v = s->from;
        while (v != NONE && p->values[v].looks_at != NONE) v = p->values[v].looks_at;
        if (s->born || (v != NONE && owned(p, v))) return true;
    }
    for (size_t k = 0; k < p->sight_count; k++) {
        size_t v = p->sights[k].value;
        if (p->stores[p->sights[k].store].inst->kind != MIR_INST_RETURN) continue;
        while (v != NONE && p->values[v].looks_at != NONE) v = p->values[v].looks_at;
        if (v != NONE && owned(p, v)) return true;
    }
    for (size_t k = 0; k < p->made_count; k++)
        if (p->made[k].store != NONE && p->made[k].inst->kind == MIR_INST_RETURN) return true;
    return false;
}

typedef struct
{
    const MIRProgram *mir;
    const MIRRoutine *caller;
    size_t *pairs, count, capacity; /* caller, callee */
    bool failed;
} CallGraph;

static void add_numbers(CallGraph *g, size_t from, size_t to)
{
    if (g->failed) return;
    if (g->count == g->capacity) {
        size_t next = g->capacity ? g->capacity * 2 : 256;
        size_t *grown = realloc(g->pairs, next * 2 * sizeof(*grown));
        if (grown == NULL) { g->failed = true; return; }
        g->pairs = grown;
        g->capacity = next;
    }
    g->pairs[g->count * 2] = from;
    g->pairs[g->count++ * 2 + 1] = to;
}

static void add_pair(CallGraph *g, const MIRRoutine *callee)
{
    add_numbers(g, (size_t)(g->caller - g->mir->routines), (size_t)(callee - g->mir->routines));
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
    walk_body(p->r, visit_pass, &passes);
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
} Settle;

/* Look at a routine again that still has a promise to lose, or a caller's
 * part in one. */
static void queue(Settle *t, size_t i)
{
    const MIRRoutine *r = &t->mir->routines[i];
    if (t->queued[i] || !mir_value_routine_has_plan(r) || (!t->passes[i] && !r->returns_owned_value &&
            r->params_read == 0 && r->params_lose == 0)) return;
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

static bool settle_routine(Settle *t, size_t i)
{
    MIRRoutine *r = &t->mir->routines[i];
    Plan p;
    bool valid = mir_value_plan_make(&p, r);
    if (valid) {
        bool made = r->returns_owned_value && mir_value_result_is_made(&p);
        uint64_t read = r->params_read & mir_value_plan_params_read(&p);
        uint64_t sees = r->result_sees | mir_value_plan_result_sees(&p);
        bool changed = made != r->returns_owned_value || read != r->params_read || sees != r->result_sees;
        deny_passes(t, &p);
        t->spends[i] = p.spends;
        /* What a routine returns without a copy is another question. */
        bool again = made != r->returns_owned_value;
        r->returns_owned_value = made;
        r->params_read = read;
        r->result_sees = sees;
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

/* Where the text a routine returns is made: in the routine, or in the
 * functions whose results it passes on. */
static bool note_makers(Plan *p, CallGraph *through, bool *makes)
{
    bool *results = calloc(p->value_count + 1, sizeof(*results));
    if (results == NULL) return false;
    for (bool grew = true; grew;) {
        grew = false;
        for (size_t k = 0; k < p->store_count; k++) {
            const Store *s = &p->stores[k];
            bool returns = s->inst->kind == MIR_INST_RETURN;
            if (s->from == NONE || (!returns && (s->value == NONE || !results[group_of(p, s->value)]))) continue;
            size_t group = group_of(p, s->from);
            grew |= !results[group];
            results[group] = true;
        }
    }
    for (size_t k = 0; k < p->store_count; k++) {
        const Store *s = &p->stores[k];
        bool returns = s->inst->kind == MIR_INST_RETURN;
        if (!s->born || (!returns && (s->value == NONE || !results[group_of(p, s->value)]))) continue;
        const MIRRoutine *callee = mir_direct_callee(p->r, mir_value_text_source(p->r, s->source));
        if (callee == NULL) *makes = true;
        else add_pair(through, callee);
    }
    for (size_t k = 0; k < p->made_count; k++) {
        const Store *s = p->made[k].store != NONE ? &p->stores[p->made[k].store] : NULL;
        *makes |= s != NULL && (s->inst->kind == MIR_INST_RETURN ||
            (s->value != NONE && results[group_of(p, s->value)]));
    }
    free(results);
    return !through->failed;
}

/* The functions whose results this routine puts where they are released.
 * What it returns itself is its callers' question. */
static void note_wanted(Plan *p, CallGraph *through, bool *wanted)
{
    for (size_t k = 0; k < p->store_count + p->part_count; k++) {
        const MIRValuePart *part = k >= p->store_count ? &p->parts[k - p->store_count] : NULL;
        const Store *s = &p->stores[part != NULL ? part->store : k];
        const MIRRoutine *callee = mir_direct_callee(p->r, part != NULL ? part->site : s->source);
        if (callee == NULL || !mir_value_store_is_owned(p, s)) continue;
        if (s->inst->kind == MIR_INST_RETURN) add_pair(through, callee);
        else wanted[callee - p->r->program->routines] = true;
    }
    for (size_t k = 0; k < p->made_count; k++) {
        const MIRRoutine *callee = mir_direct_callee(p->r, p->made[k].node);
        if (callee != NULL && mir_value_made_is_released(p, &p->made[k]))
            wanted[callee - p->r->program->routines] = true;
    }
}

/* Which arguments a caller releases after the call. */
typedef struct
{
    Plan *p;
    const MIRInstruction *inst; /* the instruction with the call */
    const MIRRoutine *callee;
    size_t ordinal;
    uint64_t *cared;            /* of each routine, by parameter */
    CallGraph *passed;          /* a parameter given on: routine * 64 + ordinal */
} Cares;

/* `rows = F(rows)` passes the value from before. A deferred call says
 * nothing about which value it reads. */
static bool is_read_here(const MIRInstruction *inst, const MIRValueRow *value)
{
    bool read = mir_instruction_source_is_defer_stmt(inst);
    for (size_t u = 0; u < inst->use_count && !read; u++) read = strcmp(inst->uses[u], value->name) == 0;
    return read;
}

static void note_care(ASTNode *node, void *context)
{
    Cares *c = context;
    Plan *p = c->p;
    const MIRRoutine *first = p->r->program->routines;
    uint64_t *cared = &c->cared[c->callee - first], bit = UINT64_C(1) << c->ordinal;
    size_t b = mir_value_binding_named(p, node);
    if (*cared & bit) return;
    for (size_t k = 0; k < p->made_count; k++)
        if (p->made[k].node == node && mir_value_made_is_released(p, &p->made[k])) *cared |= bit;
    for (size_t v = 0; b != NONE && v < p->value_count; v++) {
        size_t root = v;
        if (p->values[v].binding != b || !is_read_here(c->inst, &p->values[v])) continue;
        while (p->values[root].looks_at != NONE) root = p->values[root].looks_at;
        if (owned(p, v) || owned(p, root)) *cared |= bit;
        for (size_t q = 0; q < 64; q++)
            if ((p->values[group_of(p, root)].of_params >> q) & 1)
                add_numbers(c->passed, (size_t)(p->r - first) * 64 + q,
                    (size_t)(c->callee - first) * 64 + c->ordinal);
    }
    if (b != NONE && p->bindings[b].param != NONE)
        add_numbers(c->passed, (size_t)(p->r - first) * 64 + p->bindings[b].param,
            (size_t)(c->callee - first) * 64 + c->ordinal);
}

static void note_cares(ASTNode *node, void *context)
{
    Cares *c = context;
    c->callee = node->type == AST_CALL ? mir_direct_callee(c->p->r, node) : NULL;
    for (size_t i = 0; c->callee != NULL && i < ast_call_arg_count(node) && i < 64; i++) {
        c->ordinal = i;
        if (i >= c->callee->param_count) c->cared[c->callee - c->p->r->program->routines] = UINT64_MAX;
        else if (mir_value_param_is_followed(c->callee, i) && !is_text(c->callee->param_type_names[i]))
            ast_visit_nodes(ast_call_argument(node, i), note_care, c);
    }
}

/* A function changes what it was passed in place when nobody releases that
 * after the call. */
static bool spend_params(Settle *t, bool *dropped)
{
    MIRProgram *mir = t->mir;
    size_t n = mir->routine_count, asking = 0;
    CallGraph passed = {.mir = mir};
    uint64_t *cared = calloc(n + 1, sizeof(*cared));
    bool valid = cared != NULL;
    for (size_t i = 0; i < n; i++) asking += t->spends[i] != 0;
    for (size_t i = 0; valid && asking != 0 && i < n; i++) {
        Plan p;
        Cares c = {.p = &p, .cared = cared, .passed = &passed};
        if (!mir_value_routine_has_plan(&mir->routines[i])) continue;
        valid = mir_value_plan_make(&p, &mir->routines[i]);
        for (size_t b = 0; valid && b < p.r->block_count; b++)
            for (size_t k = 0; k < p.r->blocks[b].instruction_count; k++) {
                c.inst = &p.r->blocks[b].instructions[k];
                walk_instruction(c.inst, note_cares, &c);
            }
        valid = valid && !passed.failed;
        mir_value_plan_free(&p);
    }
    for (bool grew = valid; grew;) {
        grew = false;
        for (size_t k = 0; k < passed.count; k++) {
            size_t from = passed.pairs[k * 2], to = passed.pairs[k * 2 + 1];
            if (!((cared[from / 64] >> from % 64) & 1) || ((cared[to / 64] >> to % 64) & 1)) continue;
            cared[to / 64] |= UINT64_C(1) << to % 64;
            grew = true;
        }
    }
    for (size_t i = 0; valid && i < n; i++) {
        MIRRoutine *r = &mir->routines[i];
        uint64_t spent = t->spends[i] & ~cared[i] & ~r->params_spent;
        /* The holders of a text share it. */
        for (size_t q = 0; spent != 0 && q < r->param_count && q < 64; q++)
            if (is_text(r->param_type_names[q])) spent &= ~(UINT64_C(1) << q);
        dropped[i] |= spent != 0;
        r->params_spent |= spent;
    }
    free(passed.pairs);
    free(cared);
    return valid;
}

/* A function that only hands back literals or what it was given makes no
 * text, whatever it calls in turn. Copying those results would give every
 * caller something to release that nobody had to make. Records and Arrays
 * that no caller puts where they are released are not copied either, and
 * neither are parts of a parameter that nobody releases. */
static bool drop_makers(Settle *t, bool *dropped)
{
    MIRProgram *mir = t->mir;
    size_t n = mir->routine_count;
    CallGraph through = {.mir = mir}, asked = {.mir = mir};
    bool *makes = calloc(n + 1, sizeof(*makes)), *wanted = calloc(n + 1, sizeof(*wanted));
    bool valid = makes != NULL && wanted != NULL;
    for (size_t i = 0; valid && i < n; i++) {
        MIRRoutine *r = &mir->routines[i];
        bool text = is_text(r->return_type_name);
        Plan p;
        makes[i] = !r->returns_owned_value || !text;
        if (text || !r->returns_owned_value) wanted[i] |= text;
        if (!mir_value_routine_has_plan(r)) continue;
        through.caller = asked.caller = r;
        valid = mir_value_plan_make(&p, r) && (makes[i] || note_makers(&p, &through, &makes[i]));
        if (valid && !text && r->returns_owned_value) makes[i] = !mir_value_result_is_spent(&p);
        if (valid) note_wanted(&p, &asked, wanted);
        valid = valid && !asked.failed;
        mir_value_plan_free(&p);
    }
    for (bool grew = valid; grew;) {
        grew = false;
        for (size_t k = 0; k < through.count; k++) {
            size_t from = through.pairs[k * 2], to = through.pairs[k * 2 + 1];
            if (makes[from] || !makes[to]) continue;
            makes[from] = grew = true;
        }
        for (size_t k = 0; k < asked.count; k++) {
            size_t from = asked.pairs[k * 2], to = asked.pairs[k * 2 + 1];
            if (wanted[to] || !wanted[from]) continue;
            wanted[to] = grew = true;
        }
    }
    for (size_t i = 0; valid && i < n; i++) {
        MIRRoutine *r = &mir->routines[i];
        dropped[i] = r->returns_owned_value && (!makes[i] || !wanted[i]);
        if (dropped[i]) r->returns_owned_value = false;
    }
    free(through.pairs);
    free(asked.pairs);
    free(makes);
    free(wanted);
    return valid;
}

/* Names of functions that are not the callee of a call: somebody may call
 * such a function without being seen here. */
typedef struct
{
    const MIRRoutine *r;
    size_t *named;          /* mentions less direct calls, by routine */
} Mentions;

static void visit_mention(ASTNode *node, void *context)
{
    Mentions *m = context;
    if (node->type == AST_CALL) {
        const MIRRoutine *callee = mir_direct_callee(m->r, node);
        const ASTNode *name = ast_call_callee(node);
        if (callee != NULL && name != NULL && name->type == AST_IDENTIFIER)
            m->named[callee - m->r->program->routines]--;
        return;
    }
    if (node->type != AST_IDENTIFIER) return;
    const MIRProgram *mir = m->r->program;
    uint32_t id = ast_identifier_binding_syntax_id(node);
    for (size_t i = 0; i < mir->routine_count; i++)
        if (mir->routines[i].params_lose != 0 && (id != 0 ? id == mir->routines[i].source_syntax_id
                : mir->routines[i].name != NULL &&
                  strcmp(mir->routines[i].name, ast_identifier_name(node)) == 0)) m->named[i]++;
}

/* Only a function whose every call is in a planned body can lose parts. */
static bool deny_unseen(MIRProgram *mir)
{
    Mentions m = {.named = calloc(mir->routine_count + 1, sizeof(*m.named))};
    if (m.named == NULL) return false;
    for (size_t i = 0; i < mir->routine_count; i++) {
        m.r = &mir->routines[i];
        walk_body(m.r, visit_mention, &m);
    }
    for (size_t i = 0; i < mir->routine_count; i++)
        if (m.named[i] != 0) mir->routines[i].params_lose = 0;
    for (size_t i = 0; i < mir->routine_count; i++) {
        Passes all = {.r = &mir->routines[i], .deny = true};
        if (!mir_value_routine_has_plan(all.r)) walk_body(all.r, visit_pass, &all);
    }
    free(m.named);
    return true;
}

static void promise_all(MIRRoutine *r)
{
    bool planned = mir_value_routine_has_plan(r) && !r->ast->is_async_decl;
    r->returns_owned_value = result_can_be_made(r);
    r->params_read = r->params_lose = r->result_sees = r->params_spent = 0;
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
        t->passes[g->pairs[k * 2]] |= t->mir->routines[callee].params_lose != 0;
    }
    return true;
}

bool mir_value_settle_promises(MIRProgram *mir)
{
    size_t n = mir->routine_count;
    Settle t = {.mir = mir};
    CallGraph g = {.mir = mir};
    bool *dropped = calloc(n + 1, sizeof(*dropped));
    for (size_t i = 0; i < n; i++) promise_all(&mir->routines[i]);
    bool valid = dropped != NULL && drop_empty_losses(mir) && deny_unseen(mir) && index_calls(&t, &g);
    for (size_t i = n; valid && i > 0; i--) queue(&t, i - 1);
    while (valid) {
        valid = settle_all(&t) && drop_makers(&t, dropped) && spend_params(&t, dropped);
        for (size_t i = 0; valid && i < n; i++) {
            if (!dropped[i]) continue;
            queue(&t, i);
            queue_callers(&t, i);
        }
        if (t.waiting == 0) break;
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
