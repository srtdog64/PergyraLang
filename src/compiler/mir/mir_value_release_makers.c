/* Which functions make what they return, and which change what they are
 * passed in place.
 *
 * Both are questions about the whole program: a function that only hands on
 * what it was given makes nothing, and a parameter that no caller releases
 * is not copied before it is changed. */

#include "mir_value_release_internal.h"

#include <stdlib.h>
#include <string.h>

#include "mir_branch_source_facts.h"
#include "mir_call_fact.h"
#include "mir_decl_headers.h"
#include "mir_source_local_expr_types.h"

#define NONE MIR_VALUE_NONE
#define owned mir_value_plan_owns
#define group_of mir_value_plan_group
#define add_pair mir_value_add_pair
#define add_numbers mir_value_add_numbers
typedef MIRValuePlan Plan;
typedef MIRValueStore Store;
typedef MIRValueCalls CallGraph;

static bool is_text(const char *type)
{
    return type != NULL && strcmp(type, "String") == 0;
}

void add_numbers(CallGraph *g, size_t from, size_t to)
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

void add_pair(CallGraph *g, const MIRRoutine *callee)
{
    add_numbers(g, (size_t)(g->caller - g->mir->routines), (size_t)(callee - g->mir->routines));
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
        /* A result may lead into several values at once. */
        for (size_t k = 0; k < p->sight_count; k++) {
            const Store *s = &p->stores[p->sights[k].store];
            size_t v = p->sights[k].value;
            if (v == NONE || p->sights[k].part != NONE || results[group_of(p, v)] || (s->inst->kind != MIR_INST_RETURN &&
                    (s->value == NONE || !results[group_of(p, s->value)]))) continue;
            results[group_of(p, v)] = grew = true;
        }
        /* What a loop or a case names comes out of its keeper without a store. */
        for (size_t v = 0; v < p->value_count; v++) {
            if (!p->values[v].element || !results[group_of(p, v)]) continue;
            *makes |= p->values[v].copied;
            if (p->values[v].looks_at == NONE || results[group_of(p, p->values[v].looks_at)]) continue;
            results[group_of(p, p->values[v].looks_at)] = grew = true;
        }
    }
    for (size_t k = 0; k < p->store_count; k++) {
        const Store *s = &p->stores[k];
        bool returns = s->inst->kind == MIR_INST_RETURN;
        bool copies = (s->value != NONE || mir_value_store_sees_local(p, k)) && mir_value_store_copies(p, s);
        if ((!s->born && !copies) ||
            (!returns && (s->value == NONE || !results[group_of(p, s->value)]))) continue;
        const MIRRoutine *callee = mir_direct_callee(p->r, mir_value_text_source(p->r, s->source));
        if (copies || callee == NULL) *makes = true;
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

/* The store leads into something that ends with the routine. */
static bool leads_to_local(Plan *p, size_t store)
{
    const Store *s = &p->stores[store];
    bool leads = mir_value_store_sees_local(p, store) || (s->within && mir_value_leads_to_local(p, s->from, true));
    for (size_t k = 0; k < p->sight_count && !leads; k++)
        leads = p->sights[k].store == store && p->sights[k].part == NONE &&
            mir_value_leads_to_local(p, p->sights[k].value, true);
    return leads;
}

/* The functions whose results this routine puts where they are released.
 * What it returns itself is its callers' question. */
static void note_wanted(Plan *p, CallGraph *through, bool *wanted)
{
    for (size_t k = 0; k < p->store_count + p->part_count; k++) {
        const MIRValuePart *part = k >= p->store_count ? &p->parts[k - p->store_count] : NULL;
        const Store *s = &p->stores[part != NULL ? part->store : k];
        const MIRRoutine *callee = mir_direct_callee(p->r, part != NULL ? part->site : s->source);
        /* A part of what ends here leaves as a copy, whoever asks. */
        if (part == NULL && s->inst->kind == MIR_INST_RETURN && mir_value_store_copies(p, s) && leads_to_local(p, k))
            wanted[(size_t)(p->r - p->r->program->routines)] = true;
        if (callee == NULL || !mir_value_store_is_owned(p, s)) continue;
        if (s->inst->kind == MIR_INST_RETURN) add_pair(through, callee);
        else wanted[callee - p->r->program->routines] = true;
    }
    for (size_t k = 0; k < p->made_count; k++) {
        const MIRRoutine *callee = mir_direct_callee(p->r, p->made[k].node);
        if (!mir_value_made_is_released(p, &p->made[k])) continue;
        if (callee != NULL) wanted[callee - p->r->program->routines] = true;
        if (p->made[k].store != NONE && p->stores[p->made[k].store].inst->kind == MIR_INST_RETURN)
            wanted[p->r - p->r->program->routines] = true;
    }
}

/* Which arguments a caller releases after the call, and which ones are names
 * that go on holding what nobody releases. */
typedef struct
{
    Plan *p;
    const MIRInstruction *inst; /* the instruction with the call */
    const MIRRoutine *callee;
    size_t ordinal;
    uint64_t *cared;            /* of each routine, by parameter */
    uint64_t *held;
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

/* A name of this routine that the plan does not follow. */
static bool is_unfollowed(const MIRRoutine *r, const ASTNode *node)
{
    MIRSourceLocalTypeScratch scratch = {0};
    uint32_t id = node->type == AST_IDENTIFIER ? ast_identifier_binding_syntax_id(node) : 0;
    if (id == 0) return false;
    const char *type = mir_source_local_expr_type_name(r->program, r, &scratch, (ASTNode *)node);
    MIRStorageKind kind = type != NULL ? mir_storage_kind(r->program, type) : MIR_STORAGE_NONE;
    if (kind != MIR_STORAGE_OWNED && kind != MIR_STORAGE_OPEN) return false;
    /* The name of a variant holds nothing. */
    const MIRDeclHeader *of = mir_storage_declaration(r->program, type);
    return of == NULL || mir_decl_header_source_syntax_id(of) != id;
}

static void note_care(ASTNode *node, void *context)
{
    Cares *c = context;
    Plan *p = c->p;
    const MIRRoutine *first = p->r->program->routines;
    uint64_t *cared = &c->cared[c->callee - first], bit = UINT64_C(1) << c->ordinal;
    size_t b = mir_value_binding_named(p, node);
    if (b == NONE && is_unfollowed(p->r, node)) c->held[c->callee - first] |= bit;
    if (*cared & bit) return;
    /* An object keeps and releases what it holds. */
    if (b != NONE && b == p->objects) {
        *cared |= bit;
        return;
    }
    for (size_t k = 0; k < p->made_count; k++)
        if (p->made[k].node == node && mir_value_made_is_released(p, &p->made[k])) *cared |= bit;
    for (size_t v = 0; b != NONE && v < p->value_count; v++) {
        if (p->values[v].binding != b || !is_read_here(c->inst, &p->values[v])) continue;
        if (owned(p, v) || mir_value_leads_to_local(p, v, true)) *cared |= bit;
        else if (p->values[v].unknown || p->values[group_of(p, v)].unknown) c->held[c->callee - first] |= bit;
        for (size_t q = 0; q < 64; q++)
            if ((mir_value_params_behind(p, v) >> q) & 1)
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
    for (size_t i = 0; c->callee != NULL && i < c->callee->param_count && i < 64; i++) {
        const ASTNode *actual = mir_value_call_actual(c->callee, node, i);
        c->ordinal = i;
        if (actual == NULL) c->cared[c->callee - c->p->r->program->routines] |= UINT64_C(1) << i;
        else if (mir_value_param_is_followed(c->callee, i) && !is_text(mir_value_param_type(c->callee, i)))
            ast_visit_nodes((ASTNode *)actual, note_care, c);
    }
}

/* What holds for a parameter holds for the one it is given on to. */
static void pass_on(const CallGraph *passed, uint64_t *marks)
{
    for (bool grew = true; grew;) {
        grew = false;
        for (size_t k = 0; k < passed->count; k++) {
            size_t from = passed->pairs[k * 2], to = passed->pairs[k * 2 + 1];
            if (!((marks[from / 64] >> from % 64) & 1) || ((marks[to / 64] >> to % 64) & 1)) continue;
            marks[to / 64] |= UINT64_C(1) << to % 64;
            grew = true;
        }
    }
}

/* A function changes what it was passed in place when a caller holds that
 * under a name and nobody releases it after the call. Elsewhere a copy costs
 * no more than the value it is made from. */
bool mir_value_spend_params(MIRProgram *mir, const uint64_t *spends, bool *dropped)
{
    size_t n = mir->routine_count, asking = 0;
    CallGraph passed = {.mir = mir};
    uint64_t *cared = calloc(n + 1, sizeof(*cared));
    uint64_t *held = calloc(n + 1, sizeof(*held));
    bool valid = cared != NULL && held != NULL;
    for (size_t i = 0; i < n; i++) asking += spends[i] != 0;
    for (size_t i = 0; valid && mir->objects_followed && i < n; i++)
        cared[i] = UINT64_C(1) << MIR_VALUE_OBJECTS;
    for (size_t i = 0; valid && asking != 0 && i < n; i++) {
        Plan p = {.r = &mir->routines[i], .objects = NONE};
        Cares c = {.p = &p, .cared = cared, .held = held, .passed = &passed};
        valid = !mir_value_routine_has_plan(p.r) || mir_value_plan_make(&p, p.r);
        for (size_t b = 0; valid && b < p.r->block_count; b++)
            for (size_t k = 0; k < p.r->blocks[b].instruction_count; k++) {
                c.inst = &p.r->blocks[b].instructions[k];
                mir_value_walk_instruction(c.inst, note_cares, &c);
            }
        valid = valid && !passed.failed;
        mir_value_plan_free(&p);
    }
    if (valid) pass_on(&passed, cared);
    if (valid) pass_on(&passed, held);
    for (size_t i = 0; valid && i < n; i++) {
        MIRRoutine *r = &mir->routines[i];
        uint64_t spent = spends[i] & held[i] & ~cared[i] & ~r->params_spent;
        /* The holders of a text share it. */
        for (size_t q = 0; spent != 0 && q < r->param_count && q < 64; q++)
            if (is_text(mir_value_param_type(r, q))) spent &= ~(UINT64_C(1) << q);
        dropped[i] |= spent != 0;
        r->params_spent |= spent;
    }
    free(passed.pairs);
    free(held);
    free(cared);
    return valid;
}

/* A function that only hands back literals or what it was given makes no
 * text, whatever it calls in turn. Copying those results would give every
 * caller something to release that nobody had to make. Records and Arrays
 * that no caller puts where they are released are not copied either, and
 * neither are parts of a parameter that nobody releases. */
bool mir_value_drop_makers(MIRProgram *mir, bool *dropped)
{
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
