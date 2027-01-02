/* Which functions are only ever called where the plan sees it.
 *
 * A function that changes what its caller holds needs every call to be in a
 * planned body. A name that is not the callee of a call, a call in a body
 * without a plan, and a call in the initializer of a field hide one. */

#include "mir_value_release_internal.h"

#include <stdlib.h>
#include <string.h>

#include "mir_call_fact.h"
#include "mir_decl_headers.h"

typedef struct
{
    const MIRRoutine *r;
    bool planned;
    size_t *named;          /* mentions less direct calls, by routine */
    size_t *losers, count;  /* the routines asked about */
    size_t *by_name, *by_id, *next_name, *next_id, mask;
} Mentions;

static size_t hash_of(const char *name)
{
    size_t h = 1469598103934665603u;
    for (; name != NULL && *name; name++) h = (h ^ (unsigned char)*name) * 1099511628211u;
    return h ^ (h >> 17);
}

static void mention(Mentions *m, const char *name, uint32_t id, bool member, size_t by)
{
    if (name == NULL) return;
    const size_t *next = id != 0 ? m->next_id : m->next_name;
    for (size_t k = id != 0 ? m->by_id[id & m->mask] : m->by_name[hash_of(name) & m->mask]; k != 0; k = next[k]) {
        const MIRRoutine *r = &m->r->program->routines[m->losers[k]];
        if ((r->owner_name != NULL) == member && (id != 0 ? id == r->source_syntax_id
                : r->name != NULL && strcmp(r->name, name) == 0)) m->named[m->losers[k]] += by;
    }
}

/* A method is mentioned by the name after the dot, whatever the object is. */
static void mention_node(Mentions *m, const ASTNode *node, size_t by)
{
    if (node->type == AST_IDENTIFIER) {
        mention(m, ast_identifier_name(node), ast_identifier_binding_syntax_id(node), false, by);
        mention(m, ast_identifier_name(node), 0, true, by);
    } else if (node->type == AST_MEMBER_ACCESS) {
        mention(m, ast_member_name(node), 0, true, by);
    }
}

static void visit_mention(ASTNode *node, void *context)
{
    Mentions *m = context;
    if (node->type != AST_CALL) {
        mention_node(m, node, 1);
        return;
    }
    MIRRoutine *callee = (MIRRoutine *)mir_direct_callee(m->r, node);
    if (ast_call_callee(node) == NULL || callee == NULL) return;
    /* This one is known, and it is none of the others of its name. */
    mention_node(m, ast_call_callee(node), SIZE_MAX);
    if (!m->planned) callee->params_lose = callee->params_taken = callee->params_whole = 0;
}

static void visit_fields(Mentions *m, const MIRProgram *mir)
{
    MIRDeclHeaderInventory declared;
    mir_decl_header_inventory_from_program(mir, &declared);
    m->r = &mir->routines[0];
    m->planned = false;
    for (size_t h = 0; h < declared.count; h++)
        for (size_t f = 0; f < mir_decl_header_field_count(&declared.headers[h]); f++) {
            ASTNode *value = mir_decl_field_initializer(mir_decl_header_field(&declared.headers[h], f));
            if (value != NULL) ast_visit_nodes(value, visit_mention, m);
        }
}

static bool index_losers(Mentions *m, const MIRProgram *mir)
{
    size_t slots = 16;
    while (slots < mir->routine_count * 2) slots *= 2;
    m->mask = slots - 1;
    m->named = calloc(mir->routine_count + 1, sizeof(*m->named));
    m->losers = calloc(mir->routine_count + 1, sizeof(*m->losers));
    m->next_name = calloc(mir->routine_count + 1, sizeof(*m->next_name));
    m->next_id = calloc(mir->routine_count + 1, sizeof(*m->next_id));
    m->by_name = calloc(slots, sizeof(*m->by_name));
    m->by_id = calloc(slots, sizeof(*m->by_id));
    if (!m->named || !m->losers || !m->next_name || !m->next_id || !m->by_name || !m->by_id) return false;
    for (size_t i = 0; i < mir->routine_count; i++) {
        const MIRRoutine *r = &mir->routines[i];
        size_t name = hash_of(r->name) & m->mask, id = r->source_syntax_id & m->mask, k;
        if (r->params_lose == 0 && r->params_taken == 0) continue;
        k = ++m->count;
        m->losers[k] = i;
        m->next_name[k] = m->by_name[name];
        m->next_id[k] = m->by_id[id];
        m->by_name[name] = m->by_id[id] = k;
    }
    return true;
}

bool mir_value_deny_unseen(MIRProgram *mir)
{
    Mentions m = {0};
    bool valid = index_losers(&m, mir);
    for (size_t i = 0; valid && m.count != 0 && i < mir->routine_count; i++) {
        m.r = &mir->routines[i];
        m.planned = mir_value_routine_has_plan(m.r);
        mir_value_walk_body(m.r, visit_mention, &m);
    }
    if (valid && m.count != 0) visit_fields(&m, mir);
    for (size_t i = 0; valid && i < mir->routine_count; i++)
        if (m.named[i] != 0)
            mir->routines[i].params_lose = mir->routines[i].params_taken = mir->routines[i].params_whole = 0;
    free(m.named);
    free(m.losers);
    free(m.next_name);
    free(m.next_id);
    free(m.by_name);
    free(m.by_id);
    return valid;
}
