/* Which fields of a record a function may look at.
 *
 * A caller that puts a record together again from its old parts passes the
 * old record along for the rest: `WithRows(table, Rows(table.rows.names))`.
 * The parts it has given away are of no use to a function that reads the
 * other fields only. */

#include "mir_value_release_internal.h"

#include <stdlib.h>
#include <string.h>

#include "mir_call_fact.h"
#include "mir_decl_headers.h"

#define NONE MIR_VALUE_NONE
#define ALL UINT64_MAX

/* A parameter that is passed on by itself. */
typedef struct
{
    size_t from, param, to, ordinal;
} Edge;

typedef struct
{
    const MIRRoutine *r;
    uint64_t touched[64];
    size_t bare[64];        /* occurrences that are neither read for a field nor passed on */
    Edge *edges;            /* none: what the callees touch is known */
    size_t edge_count, edge_capacity;
    bool collects, failed;
} Walk;

static size_t param_named(const MIRRoutine *r, const ASTNode *node)
{
    uint32_t id = node != NULL && node->type == AST_IDENTIFIER ? ast_identifier_binding_syntax_id(node) : 0;
    for (size_t q = 0; id != 0 && q < r->param_count && q < 64; q++)
        if (r->params[q] != NULL && r->params[q]->stable_id == id) return q;
    return NONE;
}

static uint64_t field_bit(const MIRRoutine *r, size_t param, const char *name)
{
    const MIRDeclHeader *record = mir_storage_record(r->program, mir_value_param_type(r, param));
    for (size_t f = 0; record != NULL && name != NULL && f < mir_decl_header_field_count(record); f++)
        if (strcmp(mir_decl_field_name(mir_decl_header_field(record, f)), name) == 0)
            return UINT64_C(1) << (f < 63 ? f : 63);
    return ALL;
}

static void pass_along(Walk *w, const MIRRoutine *callee, size_t ordinal, size_t param)
{
    MIRParamCarriage carriage = callee->param_abi_facts[ordinal].carriage;
    if (callee->fields_touched == NULL || ordinal >= 64 || (carriage != MIR_PARAM_CARRIAGE_VALUE &&
            carriage != MIR_PARAM_CARRIAGE_READONLY_REF && carriage != MIR_PARAM_CARRIAGE_OWNER_HANDLE)) return;
    w->bare[param]--;
    if (!w->collects) {
        w->touched[param] |= callee->fields_touched[ordinal];
        return;
    }
    if (!mir_value_grow((void **)&w->edges, w->edge_count, &w->edge_capacity, sizeof(*w->edges))) {
        w->failed = true;
        return;
    }
    const MIRRoutine *first = w->r->program->routines;
    w->edges[w->edge_count++] = (Edge){(size_t)(w->r - first), param, (size_t)(callee - first), ordinal};
}

static void visit(ASTNode *node, void *context)
{
    Walk *w = context;
    size_t q = param_named(w->r, node);
    if (q != NONE) w->bare[q]++;
    if (node->type == AST_MEMBER_ACCESS && (q = param_named(w->r, ast_member_object(node))) != NONE) {
        w->bare[q]--;
        w->touched[q] |= field_bit(w->r, q, ast_member_name(node));
    }
    bool passes = false;
    for (size_t i = 0; node->type == AST_CALL && i < ast_call_arg_count(node); i++)
        passes |= param_named(w->r, ast_call_argument(node, i)) != NONE;
    const MIRRoutine *callee = passes ? mir_direct_callee(w->r, node) : NULL;
    for (size_t k = 0; callee != NULL && k < callee->param_count; k++) {
        q = param_named(w->r, mir_value_call_actual(callee, node, k));
        if (q != NONE) pass_along(w, callee, k, q);
    }
}

static void walk(Walk *w, const MIRRoutine *r)
{
    w->r = r;
    memset(w->touched, 0, sizeof(w->touched));
    memset(w->bare, 0, sizeof(w->bare));
    mir_value_walk(r, visit, w);
    for (size_t q = 0; q < r->param_count && q < 64; q++)
        if (w->bare[q] != 0 || !mir_value_param_is_followed(r, q)) w->touched[q] = ALL;
}

bool mir_value_find_touched(MIRProgram *mir)
{
    Walk w = {.collects = true};
    for (size_t i = 0; i < mir->routine_count; i++) {
        MIRRoutine *r = &mir->routines[i];
        r->fields_touched = NULL;
        if (r->param_count == 0 || !mir_value_routine_has_plan(r) || r->ast->is_async_decl) continue;
        r->fields_touched = pgy_arena_calloc(&r->scratch, r->param_count * sizeof(*r->fields_touched));
        if (r->fields_touched == NULL) return false;
    }
    for (size_t i = 0; i < mir->routine_count; i++) {
        MIRRoutine *r = &mir->routines[i];
        if (r->fields_touched == NULL) continue;
        walk(&w, r);
        for (size_t q = 0; q < r->param_count; q++) r->fields_touched[q] = q < 64 ? w.touched[q] : ALL;
    }
    for (bool grew = !w.failed; grew;) {
        grew = false;
        for (size_t k = 0; k < w.edge_count; k++) {
            uint64_t *to = &mir->routines[w.edges[k].from].fields_touched[w.edges[k].param];
            uint64_t more = *to | mir->routines[w.edges[k].to].fields_touched[w.edges[k].ordinal];
            grew |= more != *to;
            *to = more;
        }
    }
    free(w.edges);
    return !w.failed;
}

bool mir_value_touched_holds(const MIRRoutine *r)
{
    Walk w = {0};
    if (r->fields_touched == NULL) return true;
    walk(&w, r);
    for (size_t q = 0; q < r->param_count && q < 64; q++)
        if (w.touched[q] & ~r->fields_touched[q]) return false;
    return true;
}

bool mir_value_field_is_touched(const MIRRoutine *r, size_t param, const char *field)
{
    return r->fields_touched == NULL || param >= r->param_count ||
        (r->fields_touched[param] & field_bit(r, param, field)) != 0;
}
