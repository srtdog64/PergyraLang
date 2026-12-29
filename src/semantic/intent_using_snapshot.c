/* Private, lossless dependencies for the ordinary intent using join.
 * Syntax pointers identify the source epoch. Saved strings own their bytes.
 * The public event array is never the authority for its own validation. */
#include "semantic.h"
#include "type_checker.h"
#include "../common/string_compat.h"
#include "../parser/ast_api.h"
#include <stdlib.h>
#include <stdatomic.h>
#include <string.h>

typedef struct {
    const ASTNode *node;
    uint32_t id;
    int kind;
    size_t value;
    char *text;
} UsingDependency;

struct PgyUsingSnapshot {
    /* One live analysis identity, shared only by checked clones. */
    atomic_size_t *epoch;
    bool outside_scope;
    ASTNode *program;
    PgyIntentUsingFact *rows;
    PgyIntentParticipant *participants;
    size_t participant_count;
    size_t count;
    UsingDependency *dependencies;
    size_t used, capacity;
};

typedef struct {
    const PgyUsingSnapshot *expected;
    PgyUsingSnapshot *building;
    size_t next;
    size_t participant;
} UsingWalk;

static bool
mark(UsingWalk *walk, const ASTNode *node, const char *text, size_t value)
{
    uint32_t id = node ? ast_node_stable_id(node) : 0;
    int kind = node ? (int)node->type : -1;
    if (walk->expected) {
        if (walk->next >= walk->expected->used) return false;
        const UsingDependency *d = &walk->expected->dependencies[walk->next++];
        return d->node == node && d->id == id && d->kind == kind &&
            d->value == value && (text ? d->text && !strcmp(d->text, text) : !d->text);
    }
    PgyUsingSnapshot *snap = walk->building;
    if (snap->used == snap->capacity) {
        if (snap->used > SIZE_MAX / sizeof(UsingDependency) / 2) return false;
        size_t cap = snap->used ? 2 * snap->used : 16;
        UsingDependency *next = realloc(snap->dependencies, cap * sizeof(*next));
        if (!next) return false;
        snap->dependencies = next;
        snap->capacity = cap;
    }
    char *copy = text ? pergyra_strdup(text) : NULL;
    if (text && !copy) return false;
    snap->dependencies[snap->used++] = (UsingDependency){ node, id, kind, value, copy };
    return true;
}

static bool
type_dependency(UsingWalk *w, ASTNode *type)
{
    if (!type) return mark(w, NULL, NULL, 0);
    if (type->type != AST_TYPE) return false;
    GenericParams *args = ast_type_generic_args(type);
    size_t n = args ? args->count : 0;
    if (!mark(w, type, ast_type_name(type), n)) return false;
    for (size_t i = 0; i < n; ++i) {
        GenericParam *arg = args->params ? args->params[i] : NULL;
        if (!arg || !mark(w, type, arg->name, i) ||
            !type_dependency(w, arg->constraint) ||
            !type_dependency(w, arg->default_type)) return false;
    }
    n = ast_type_tuple_element_count(type);
    if (!mark(w, type, NULL, n)) return false;
    for (size_t i = 0; i < n; ++i)
        if (!type_dependency(w, ast_type_tuple_element(type, i))) return false;
    return true;
}

bool
pgy_using_same(const PgyIntentUsingFact *a, const PgyIntentUsingFact *b)
{
    return a && b && a->program_id == b->program_id &&
        a->intent_id == b->intent_id && a->step_id == b->step_id &&
        a->step_index == b->step_index && a->step_count == b->step_count &&
        a->participant_count == b->participant_count && a->kind == b->kind &&
        a->expression_id == b->expression_id && a->zone_decl_id == b->zone_decl_id &&
        a->participant_index == b->participant_index &&
        a->participant_decl_id == b->participant_decl_id;
}

const PgyIntentParticipant *
pgy_using_participant(const PgyUsingSnapshot *s, uint32_t intent_id, size_t ordinal)
{
    for (size_t i = 0; s && i < s->participant_count; ++i) {
        const PgyIntentParticipant *p = &s->participants[i];
        if (p->intent_id == intent_id && p->ordinal == ordinal) return p;
    }
    return NULL;
}

static bool
participant_current(UsingWalk *w, const PgyUsingSnapshot *s,
                    ASTNode *intent, ASTNode *param, size_t ordinal)
{
    if (w->participant >= s->participant_count) return false;
    const PgyIntentParticipant *p = &s->participants[w->participant++];
    ASTNode *type = ast_intent_involves_subject_type(param);
    if (p->program_id != ast_node_stable_id(s->program) || !p->intent_id ||
        p->intent_id != ast_node_stable_id(intent) || p->ordinal != ordinal ||
        !p->declaration_id || p->declaration_id != ast_node_stable_id(param) ||
        !type || !p->type_ref_id || p->type_ref_id != ast_node_stable_id(type) ||
        (p->classification != PGY_INVOLVES_ZONE && p->classification != PGY_INVOLVES_NONZONE))
        return false;
    for (size_t i = 0; i + 1 < w->participant; ++i) {
        const PgyIntentParticipant *old = &s->participants[i];
        if (old->declaration_id == p->declaration_id ||
            (old->intent_id == p->intent_id && old->ordinal == ordinal)) return false;
    }
    if (!p->target_decl_id) return !p->target && p->classification == PGY_INVOLVES_NONZONE;
    ASTNode *target = NULL;
    for (size_t i = 0; i < ast_program_statement_count(s->program); ++i) {
        ASTNode *node = ast_program_statement(s->program, i);
        if (!node || ast_node_stable_id(node) != p->target_decl_id) continue;
        if (target || (node->type == AST_ZONE_DECL) != (p->classification == PGY_INVOLVES_ZONE))
            return false;
        target = node;
    }
    return target && target == p->target &&
        mark(w, target, ast_declaration_name(target), p->classification);
}

static bool
explicit_current(ASTNode *expr, ASTNode **params,
                 size_t n, const PgyIntentUsingFact *row)
{
    if (!expr || expr->type != AST_IDENTIFIER || !row->expression_id ||
        row->expression_id != ast_node_stable_id(expr) ||
        !row->participant_decl_id || !row->zone_decl_id || row->participant_index >= n ||
        ast_identifier_binding_syntax_id(expr) != row->participant_decl_id ||
        ast_node_stable_id(params[row->participant_index]) != row->participant_decl_id)
        return false;
    return true;
}

static bool
ordinary(UsingWalk *w, const PgyUsingSnapshot *s, ASTNode *intent, size_t *cursor)
{
    size_t n = 0, count = 0;
    ASTNode **params = ast_intent_decl_involves(intent, &n);
    ASTNode **steps = ast_intent_decl_steps(intent, &count);
    if ((n && !params) || (count && !steps) || !mark(w, intent, NULL, n) ||
        !type_dependency(w, ast_intent_decl_default_where_type(intent))) return false;
    for (size_t j = 0; j < n; ++j) {
        ASTNode *p = params[j];
        if (!p || p->type != AST_INTENT_INVOLVES ||
            !participant_current(w, s, intent, p, j) ||
            !mark(w, p, ast_intent_involves_alias(p), j) ||
            !type_dependency(w, ast_intent_involves_subject_type(p))) return false;
    }
    for (size_t i = 0; i < count; ++i) {
        if (*cursor >= s->count) return false;
        const PgyIntentUsingFact *row = &s->rows[(*cursor)++];
        ASTNode *step = steps[i];
        if (!step || step->type != AST_INTENT_STEP ||
            row->program_id != ast_node_stable_id(s->program) ||
            row->intent_id != ast_node_stable_id(intent) || row->step_index != i ||
            row->step_count != count || row->participant_count != n ||
            row->step_id != ast_node_stable_id(step)) return false;
        ASTNode *expr = ast_intent_step_using_expr(step);
        unsigned derived = ast_intent_step_derived_using_from_where(step) |
            (ast_intent_step_derived_using_from_transfer(step) << 1);
        if (!mark(w, step, ast_intent_step_name(step), derived) ||
            !type_dependency(w, ast_intent_step_where_type(step)) ||
            !mark(w, expr, expr ? ast_identifier_name(expr) : NULL,
                  expr ? ast_identifier_binding_syntax_id(expr) : 0)) return false;
        if (row->kind == PGY_USING_EXPLICIT_ZONE_READ) {
            const PgyIntentParticipant *p =
                pgy_using_participant(s, row->intent_id, row->participant_index);
            if (!p || p->classification != PGY_INVOLVES_ZONE ||
                p->target_decl_id != row->zone_decl_id ||
                p->declaration_id != row->participant_decl_id ||
                derived || !explicit_current(expr, params, n, row)) return false;
        }
    }
    return true;
}

static bool
walk_program(UsingWalk *w, const PgyUsingSnapshot *s)
{
    ASTNode *program = s->program;
    size_t cursor = 0;
    if (!program || program->type != AST_PROGRAM ||
        !mark(w, program, NULL, ast_program_statement_count(program))) return false;
    for (size_t i = 0; i < ast_program_statement_count(program); ++i) {
        ASTNode *node = ast_program_statement(program, i);
        if (!node) continue;
        if (node->type == AST_ZONE_DECL) {
            if (!mark(w, node, ast_zone_name(node), i)) return false;
        } else if (node->type == AST_TYPE_ALIAS) {
            if (!mark(w, node, ast_type_alias_name(node), i) ||
                !type_dependency(w, ast_type_alias_target_type(node))) return false;
        } else if (node->type == AST_INTENT_DECL) {
            bool typed = ast_intent_decl_has_typed_result(node);
            if (w->building) {
                size_t steps = 0;
                if (!typed) ast_intent_decl_steps(node, &steps);
                if (typed || !steps) w->building->outside_scope = true;
            }
            if (!mark(w, node, ast_intent_decl_name(node), i) ||
                !mark(w, node, NULL, typed) ||
                (!typed && !ordinary(w, s, node, &cursor))) return false;
        }
    }
    return cursor == s->count && w->participant == s->participant_count &&
        (!w->expected || w->next == s->used);
}

void
pgy_using_drop(PgyUsingSnapshot *s)
{
    if (!s) return;
    for (size_t i = 0; i < s->used; ++i) free(s->dependencies[i].text);
    free(s->dependencies);
    free(s->rows);
    free(s->participants);
    if (s->epoch && atomic_fetch_sub(s->epoch, 1) == 1) free(s->epoch);
    free(s);
}

static PgyUsingSnapshot *
seal(ASTNode *program, const PgyIntentUsingFact *rows, size_t count,
     const PgyIntentParticipant *participants, size_t n, atomic_size_t *epoch)
{
    if (count && (!rows || count > SIZE_MAX / sizeof(*rows))) return NULL;
    if (n && (!participants || n > SIZE_MAX / sizeof(*participants))) return NULL;
    PgyUsingSnapshot *s = calloc(1, sizeof(*s));
    if (!s) return NULL;
    s->program = program;
    s->count = count;
    if (count) {
        s->rows = malloc(count * sizeof(*rows));
        if (!s->rows) { free(s); return NULL; }
        memcpy(s->rows, rows, count * sizeof(*rows));
    }
    if (n) {
        s->participants = malloc(n * sizeof(*participants));
        if (!s->participants) { pgy_using_drop(s); return NULL; }
        memcpy(s->participants, participants, n * sizeof(*participants));
        s->participant_count = n;
    }
    UsingWalk w = {.building = s};
    if (walk_program(&w, s)) {
        if (epoch) {
            atomic_fetch_add(epoch, 1);
            s->epoch = epoch;
        } else {
            s->epoch = malloc(sizeof(*s->epoch));
            if (!s->epoch) { pgy_using_drop(s); return NULL; }
            atomic_init(s->epoch, 1);
        }
        return s;
    }
    pgy_using_drop(s);
    return NULL;
}

PgyUsingSnapshot *
pgy_using_seal(ASTNode *program, const SemanticContext *ctx)
{
    if (!ctx || ctx->program_root != program ||
        ctx->intent_participant_count > ctx->intent_participant_capacity) return NULL;
    return seal(program, ctx->intent_using_facts, ctx->intent_using_count,
                ctx->intent_participants, ctx->intent_participant_count, NULL);
}

bool
pgy_using_current(const PgyUsingSnapshot *s, const ASTNode *program)
{
    UsingWalk w = {.expected = s};
    return s && (!program || program == s->program) && walk_program(&w, s);
}

const PgyIntentUsingFact *
pgy_using_rows(const PgyUsingSnapshot *s, size_t *count)
{
    *count = s ? s->count : 0;
    return s ? s->rows : NULL;
}

bool
pgy_using_semantic_current(const SemanticResult *sem)
{
    if (!sem || !sem->success || !sem->annotated_ast ||
        !pgy_using_current(sem->intent_using_snapshot, sem->annotated_ast)) return false;
    const PgyUsingSnapshot *s = sem->intent_using_snapshot;
    if (s->count != sem->intent_using_count || (s->count && !sem->intent_using_facts))
        return false;
    for (size_t i = 0; i < s->count; ++i)
        if (!pgy_using_same(&s->rows[i], &sem->intent_using_facts[i])) return false;
    return true;
}

PgyUsingSnapshot *
pgy_using_clone_current(const PgyUsingSnapshot *s, const ASTNode *program)
{
    if (!pgy_using_current(s, program)) return NULL;
    return seal(s->program, s->rows, s->count, s->participants, s->participant_count, s->epoch);
}

PgyUsingSnapshot *
pgy_using_clone_checked(const SemanticResult *sem)
{
    if (!pgy_using_semantic_current(sem)) return NULL;
    const PgyUsingSnapshot *s = sem->intent_using_snapshot;
    return seal(s->program, s->rows, s->count, s->participants, s->participant_count, s->epoch);
}

bool
pgy_using_snapshots_match(const PgyUsingSnapshot *a, const PgyUsingSnapshot *b,
                         const ASTNode *program)
{
    if (!program || !pgy_using_current(a, program) || !pgy_using_current(b, program) ||
        a->count != b->count) return false;
    if (a->participant_count != b->participant_count) return false;
    for (size_t i = 0; i < a->participant_count; ++i) {
        const PgyIntentParticipant *x = &a->participants[i], *y = &b->participants[i];
        if (x->program_id != y->program_id || x->intent_id != y->intent_id ||
            x->ordinal != y->ordinal || x->declaration_id != y->declaration_id ||
            x->type_ref_id != y->type_ref_id || x->classification != y->classification ||
            x->target_decl_id != y->target_decl_id || x->target != y->target) return false;
    }
    for (size_t i = 0; i < a->count; ++i)
        if (!pgy_using_same(&a->rows[i], &b->rows[i])) return false;
    return true;
}

bool
pgy_using_explicit_scope(const PgyUsingSnapshot *s)
{
    if (!s || !s->epoch || s->outside_scope || !s->count) return false;
    for (size_t i = 0; i < s->count; ++i)
        if (s->rows[i].kind != PGY_USING_EXPLICIT_ZONE_READ) return false;
    return true;
}

bool
pgy_using_same_epoch(const PgyUsingSnapshot *a, const PgyUsingSnapshot *b)
{
    return a && b && a->epoch && a->epoch == b->epoch;
}

size_t
pgy_using_dependency_count(const PgyUsingSnapshot *s)
{
    return s ? s->used : 0;
}

bool
pgy_using_dependency(const PgyUsingSnapshot *s, size_t index, PgyUsingDependency *out)
{
    if (!s || !out || index >= s->used) return false;
    const UsingDependency *d = &s->dependencies[index];
    *out = (PgyUsingDependency){ d->id, d->kind, d->value, d->text };
    return true;
}
