/* Who releases the storage of a local value, and where.
 *
 * The type says how storage is released. The flow of the value, in
 * mir_value_release_flow.c, says whether it owns its storage and where it is
 * last needed. Here the answer becomes instructions.
 *
 * A release sits on a control-flow edge: on every edge out of the block that
 * needs the value last, and on each edge that leaves the live range. A
 * return keeps the storage it hands to the caller. An assignment in place
 * evaluates the new value, stores it, and then releases the old one. */

#include "mir_value_release_internal.h"

#include <stdlib.h>
#include <string.h>

#include "mir_abi_layout.h"
#include "mir_base_helpers.h"
#include "mir_call_fact.h"
#include "mir_dce.h"
#include "mir_loop_collection_cleanup.h"
#include "mir_source_emit_predicates.h"

#define NONE MIR_VALUE_NONE
typedef MIRValuePlan Plan;
typedef MIRValueBinding Binding;
typedef MIRValueRow Value;
typedef MIRValueStore Store;
#define state_at mir_value_plan_state
#define owned mir_value_plan_owns
#define group_of mir_value_plan_group

static bool is_text(const char *type)
{
    return type != NULL && strcmp(type, "String") == 0;
}

/* The value a return hands over, or the one it looks at through a view. */
static bool return_hands_over(Plan *p, const Store *s, bool *looks)
{
    size_t v = s->from;
    *looks = false;
    if (v == NONE) return false;
    bool handed = (*state_at(p, s->block, v) & MIR_VALUE_HANDED_ON) && owned(p, v) &&
        strcmp(p->bindings[p->values[v].binding].type_name, p->r->return_type_name) == 0;
    while (p->values[v].looks_at != NONE) v = p->values[v].looks_at;
    *looks = !handed && owned(p, v);
    return handed;
}

/* Every return hands the caller storage nothing else holds. One text that
 * was made here is enough for that: the other returns copy theirs. */
static bool result_is_made(Plan *p)
{
    const MIRRoutine *r = p->r;
    size_t returns = 0, made = 0;
    if (!mir_value_routine_has_plan(r) || mir_value_release_row(r->return_type_name) == NULL) return false;
    for (size_t k = 0; k < p->store_count; k++) {
        const Store *s = &p->stores[k];
        bool looks;
        if (s->value != NONE) continue;
        returns++;
        made += s->born || return_hands_over(p, s, &looks) || looks;
    }
    return is_text(r->return_type_name) ? made != 0 : returns != 0 && made == returns;
}

/* A text somebody else owns is copied where its place is released. */
static bool store_copies(Plan *p, const Store *s, bool made)
{
    bool looks;
    if (s->born) return false;
    if (s->value == NONE)
        return made && is_text(p->r->return_type_name) && !return_hands_over(p, s, &looks);
    if (!p->bindings[p->values[s->value].binding].is_text) return false;
    if (s->alias) return owned(p, s->from) || owned(p, s->value);
    return s->from == NONE && owned(p, s->value);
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

/* What each store does besides storing: copy a text, release what it stores
 * over, and say that its value is released here. */
static bool place_stores(Plan *p, bool issue)
{
    bool made = p->r->returns_owned_value;
    size_t marks = 0, found = 0;
    for (size_t k = 0; k < p->store_count; k++) {
        const Store *s = &p->stores[k];
        MIRInstruction *inst = (MIRInstruction *)s->inst;
        bool owns = s->value != NONE && owned(p, s->value);
        const ASTNode *copy = store_copies(p, s, made) ? s->source : NULL;
        const char *over = owns && s->in_place ? p->values[s->value].name : NULL;
        const char *type = over ? p->bindings[p->values[s->value].binding].type_name : NULL;
        bool released = owns && !s->in_place;
        marks += copy != NULL || over != NULL || released;
        if (issue) {
            inst->value_copy_site = copy;
            inst->replaced_value = over;
            inst->replaced_value_type = type;
            inst->defines_released_value = released;
        } else if (inst->value_copy_site != copy || inst->defines_released_value != released ||
                   (over == NULL) != (inst->replaced_value == NULL) ||
                   (over != NULL && (strcmp(over, inst->replaced_value) != 0 ||
                       inst->replaced_value_type == NULL || strcmp(type, inst->replaced_value_type) != 0))) {
            return false;
        }
    }
    for (size_t b = 0; b < p->r->block_count; b++)
        for (size_t i = 0; i < p->r->blocks[b].instruction_count; i++) {
            const MIRInstruction *inst = &p->r->blocks[b].instructions[i];
            found += inst->value_copy_site != NULL || inst->replaced_value != NULL ||
                inst->defines_released_value;
        }
    return found == marks;
}

/* Put each release on its edge, or count the ones already there. */
static bool place(Plan *p, bool issue, size_t *expected)
{
    MIRRoutine *r = (MIRRoutine *)p->r;
    if (!place_stores(p, issue)) return false;
    for (size_t b = 0; b < r->block_count && p->value_count != 0; b++) {
        if (!r->blocks[b].is_reachable) continue;
        size_t next[2] = {r->blocks[b].has_succ_true ? r->blocks[b].succ_true : NONE,
                          r->blocks[b].has_succ_false ? r->blocks[b].succ_false : NONE};
        bool returns = is_return_block(&r->blocks[b]);
        for (size_t v = 0; v < p->value_count; v++) {
            const Value *value = &p->values[v];
            const Binding *binding = &p->bindings[value->binding];
            uint8_t state = *state_at(p, b, v);
            if (!owned(p, v) || (state & MIR_VALUE_HANDED_ON) ||
                (!(state & MIR_VALUE_LIVE_IN) && value->block != b)) continue;
            if (returns && !mir_record_value_release(r, b, binding->syntax_id, value->name, SIZE_MAX,
                    issue, expected, &binding->release)) return false;
            for (size_t s = 0; s < 2 && !returns; s++) {
                if (next[s] >= r->block_count || (s == 1 && next[1] == next[0]) ||
                    (*state_at(p, next[s], v) & MIR_VALUE_LIVE_IN) ||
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

/* The String parameters nothing of is kept. Storing one in a place that
 * takes a copy only reads it. */
static uint64_t params_read(Plan *p, bool made)
{
    uint64_t read = 0;
    for (size_t b = 0; b < p->binding_count; b++)
        if (p->bindings[b].param != NONE && !p->bindings[b].escapes)
            read |= UINT64_C(1) << p->bindings[b].param;
    for (size_t k = 0; k < p->store_count; k++) {
        const Store *s = &p->stores[k];
        if (s->param != NONE && !store_copies(p, s, made))
            read &= ~(UINT64_C(1) << p->bindings[s->param].param);
    }
    return read;
}

static bool result_holds(Plan *p)
{
    return !p->r->ast->is_async_decl && (!is_text(p->r->return_type_name) || p->r->owner_name == NULL) &&
        result_is_made(p);
}

typedef struct
{
    const MIRProgram *mir;
    const MIRRoutine *caller;
    size_t *pairs, count, capacity; /* caller, callee */
    bool failed;
} CallGraph;

static void add_pair(CallGraph *g, const MIRRoutine *callee)
{
    if (g->failed) return;
    if (g->count == g->capacity) {
        size_t next = g->capacity ? g->capacity * 2 : 256;
        size_t *grown = realloc(g->pairs, next * 2 * sizeof(*grown));
        if (grown == NULL) { g->failed = true; return; }
        g->pairs = grown;
        g->capacity = next;
    }
    g->pairs[g->count * 2] = (size_t)(g->caller - g->mir->routines);
    g->pairs[g->count++ * 2 + 1] = (size_t)(callee - g->mir->routines);
}

static void add_call(ASTNode *node, void *context)
{
    CallGraph *g = context;
    const MIRRoutine *callee = node->type == AST_CALL ? mir_direct_callee(g->caller, node) : NULL;
    if (callee != NULL) add_pair(g, callee);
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
            if (s->from == NONE || (s->value != NONE && !results[group_of(p, s->value)])) continue;
            size_t group = group_of(p, s->from);
            grew |= !results[group];
            results[group] = true;
        }
    }
    for (size_t k = 0; k < p->store_count; k++) {
        const Store *s = &p->stores[k];
        if (!s->born || (s->value != NONE && !results[group_of(p, s->value)])) continue;
        const MIRRoutine *callee = mir_direct_callee(p->r, mir_value_text_source(p->r, s->source));
        if (callee == NULL) *makes = true;
        else add_pair(through, callee);
    }
    free(results);
    return !through->failed;
}

/* A function that only hands back literals or what it was given makes no
 * text, whatever it calls in turn. Copying those results would give every
 * caller something to release that nobody had to make. */
static bool drop_empty_makers(MIRProgram *mir, bool *dropped)
{
    CallGraph through = {.mir = mir};
    bool *makes = calloc(mir->routine_count + 1, sizeof(*makes));
    bool valid = makes != NULL;
    for (size_t i = 0; valid && i < mir->routine_count; i++) {
        MIRRoutine *r = &mir->routines[i];
        makes[i] = !r->returns_owned_value || !is_text(r->return_type_name);
        if (makes[i]) continue;
        Plan p;
        through.caller = r;
        valid = mir_value_plan_make(&p, r) && note_makers(&p, &through, &makes[i]);
        mir_value_plan_free(&p);
    }
    for (bool grew = valid; grew;) {
        grew = false;
        for (size_t k = 0; k < through.count; k++) {
            size_t from = through.pairs[k * 2], to = through.pairs[k * 2 + 1];
            if (makes[from] || !makes[to]) continue;
            makes[from] = grew = true;
        }
    }
    for (size_t i = 0; valid && i < mir->routine_count; i++) {
        dropped[i] = !makes[i];
        if (dropped[i]) mir->routines[i].returns_owned_value = false;
    }
    free(through.pairs);
    free(makes);
    return valid;
}

static void walk_routine(const MIRRoutine *r, void (*visit)(ASTNode *, void *), void *context)
{
    for (size_t b = 0; b < r->block_count; b++)
        for (size_t i = 0; i < r->blocks[b].instruction_count; i++) {
            const MIRInstruction *inst = &r->blocks[b].instructions[i];
            ASTNode *roots[3] = {inst->expr0, inst->expr1, NULL};
            if (mir_instruction_source_is_defer_stmt(inst)) roots[2] = mir_defer_part_statement(inst);
            for (size_t e = 0; e < 3; e++)
                if (roots[e] != NULL) ast_visit_nodes(roots[e], visit, context);
        }
}

/* Look at a routine again that still has an answer to lose. */
static size_t queue(const MIRProgram *mir, size_t i, size_t *work, size_t waiting, bool *queued)
{
    if (queued[i] || (!mir->routines[i].returns_owned_value && mir->routines[i].text_params_read == 0))
        return waiting;
    queued[i] = true;
    work[waiting] = i;
    return waiting + 1;
}

/* A call result is the caller's when the callee makes every one of them,
 * and a text argument stays the caller's when the callee only reads it.
 * Start from every function that could and take away the answers that do not
 * hold up, going back to the callers of each one that changed. */
static bool settle_results(MIRProgram *mir)
{
    size_t n = mir->routine_count, waiting = 0;
    CallGraph g = {.mir = mir};
    for (size_t i = 0; i < n; i++) {
        MIRRoutine *r = &mir->routines[i];
        bool planned = mir_value_routine_has_plan(r);
        r->returns_owned_value = planned && !r->ast->is_async_decl &&
            mir_value_release_row(r->return_type_name) != NULL;
        r->text_params_read = 0;
        for (size_t q = 0; planned && !r->ast->is_async_decl && q < r->param_count; q++)
            if (mir_value_param_is_text(r, q)) r->text_params_read |= UINT64_C(1) << q;
        g.caller = r;
        if (planned) walk_routine(r, add_call, &g);
    }
    size_t *first = calloc(n + 2, sizeof(*first)), *callers = calloc(g.count + 1, sizeof(*callers));
    size_t *work = calloc(n + 1, sizeof(*work));
    bool *queued = calloc(n + 1, sizeof(*queued));
    bool *dropped = calloc(n + 1, sizeof(*dropped));
    bool valid = !g.failed && first && callers && work && queued && dropped;
    if (valid) {
        for (size_t k = 0; k < g.count; k++) first[g.pairs[k * 2 + 1] + 2]++;
        for (size_t i = 0; i < n; i++) first[i + 2] += first[i + 1];
        for (size_t k = 0; k < g.count; k++) callers[first[g.pairs[k * 2 + 1] + 1]++] = g.pairs[k * 2];
        for (size_t i = n; i > 0; i--)
            if (mir->routines[i - 1].returns_owned_value || mir->routines[i - 1].text_params_read != 0) {
                work[waiting++] = i - 1;
                queued[i - 1] = true;
            }
    }
    while (valid) {
        if (waiting == 0) {
            valid = drop_empty_makers(mir, dropped);
            for (size_t i = 0; valid && i < n; i++) {
                if (dropped[i]) waiting = queue(mir, i, work, waiting, queued);
                for (size_t k = first[i]; dropped[i] && k < first[i + 1]; k++)
                    waiting = queue(mir, callers[k], work, waiting, queued);
            }
            if (waiting == 0) break;
        }
        size_t i = work[--waiting];
        MIRRoutine *r = &mir->routines[i];
        Plan p;
        queued[i] = false;
        valid = mir_value_plan_make(&p, r);
        bool made = valid && r->returns_owned_value && result_holds(&p);
        uint64_t read = valid ? r->text_params_read & params_read(&p, made) : 0;
        mir_value_plan_free(&p);
        if (!valid || (made == r->returns_owned_value && read == r->text_params_read)) continue;
        r->returns_owned_value = made;
        r->text_params_read = read;
        for (size_t k = first[i]; k < first[i + 1]; k++)
            waiting = queue(mir, callers[k], work, waiting, queued);
    }
    free(g.pairs);
    free(first);
    free(callers);
    free(work);
    free(queued);
    free(dropped);
    return valid;
}

typedef struct
{
    const MIRRoutine *r;
    PgyStringLifetime *facts;
    bool issue, valid;
} TextCalls;

static bool gives_no_value(const MIRRoutine *callee)
{
    return callee->return_type_name == NULL || strcmp(callee->return_type_name, "Void") == 0 ||
        strcmp(callee->return_type_name, "Never") == 0;
}

/* A call of a function that makes its text is a text made here, and an
 * operator or a call that only reads one releases it afterwards. */
static void visit_text_call(ASTNode *node, void *context)
{
    TextCalls *t = context;
    uint32_t id = ast_node_stable_id(node);
    if (!t->facts || id == 0 || id >= t->facts->count) return;
    if (node->type == AST_CALL) {
        const MIRRoutine *callee = mir_direct_callee(t->r, node);
        if (callee != NULL && is_text(callee->return_type_name)) {
            if (t->issue && callee->returns_owned_value) t->facts->sites[id] |= PGY_STRING_MADE;
            t->valid &= ((t->facts->sites[id] & PGY_STRING_MADE) != 0) == callee->returns_owned_value;
        }
    }
}

static void visit_text_reader(ASTNode *node, void *context)
{
    TextCalls *t = context;
    uint32_t id = ast_node_stable_id(node);
    if (!t->facts || id == 0 || id >= t->facts->count ||
        (node->type != AST_CALL && node->type != AST_BINARY)) return;
    const MIRRoutine *callee = node->type == AST_CALL ? mir_direct_callee(t->r, node) : NULL;
    for (size_t k = 0; callee != NULL && k < PGY_STRING_OPERANDS; k++) {
        if (!mir_value_callee_reads_text(callee, node, k)) continue;
        uint32_t reads = PGY_STRING_READS(k) | (gives_no_value(callee) ? PGY_STRING_VOID : 0);
        if (t->issue) t->facts->sites[id] |= reads;
        t->valid &= (t->facts->sites[id] & reads) == reads;
    }
    for (size_t k = 0; k < PGY_STRING_OPERANDS; k++) {
        const ASTNode *operand = node->type == AST_BINARY
            ? (k == 0 ? ast_binary_left(node) : k == 1 ? ast_binary_right(node) : NULL)
            : k < ast_call_arg_count(node) ? ast_call_argument(node, k) : NULL;
        bool releases = operand != NULL && (t->facts->sites[id] & PGY_STRING_READS(k)) &&
            (pgy_string_site(t->facts, ast_node_stable_id(mir_value_text_source(t->r, operand))) &
             (PGY_STRING_HEAP | PGY_STRING_MADE));
        if (t->issue && releases) t->facts->sites[id] |= 1u << k;
        if (releases) t->valid &= (t->facts->sites[id] & (1u << k)) != 0;
    }
}

bool mir_plan_value_releases(MIRProgram *mir, char **error)
{
    if (mir == NULL || !settle_results(mir)) return fail(NULL, error);
    TextCalls calls = {.facts = (PgyStringLifetime *)mir->string_lifetime, .issue = true, .valid = true};
    for (size_t i = 0; i < mir->routine_count; i++) {
        calls.r = &mir->routines[i];
        walk_routine(calls.r, visit_text_call, &calls);
    }
    for (size_t i = 0; i < mir->routine_count; i++) {
        calls.r = &mir->routines[i];
        walk_routine(calls.r, visit_text_reader, &calls);
    }
    for (size_t i = 0; i < mir->routine_count; i++) {
        MIRRoutine *r = &mir->routines[i];
        size_t expected = 0;
        Plan p = {0};
        bool valid = planned_count(r) == 0 && mir_value_plan_make(&p, r) && place(&p, true, &expected);
        mir_value_plan_free(&p);
        if (!valid || (expected != 0 && !mir_recompute_analysis(r))) return fail(r, error);
    }
    return true;
}

bool mir_validate_value_releases(const MIRRoutine *r, char **error)
{
    size_t expected = 0;
    Plan p;
    if (r == NULL) return fail(r, error);
    bool valid = mir_value_plan_make(&p, r) && place(&p, false, &expected) &&
        expected == planned_count(r) && (!r->returns_owned_value || result_holds(&p)) &&
        (r->text_params_read & ~params_read(&p, r->returns_owned_value)) == 0;
    mir_value_plan_free(&p);
    TextCalls calls = {.r = r, .facts = (PgyStringLifetime *)r->program->string_lifetime, .valid = true};
    walk_routine(r, visit_text_call, &calls);
    walk_routine(r, visit_text_reader, &calls);
    return (valid && calls.valid) || fail(r, error);
}
