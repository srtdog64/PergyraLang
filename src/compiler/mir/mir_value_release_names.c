/* The names a release plan follows, the values they have in the blocks of a
 * routine, and where each of those lives. */

#include "mir_value_release_internal.h"

#include <stdlib.h>
#include <string.h>

#define NONE MIR_VALUE_NONE
#define state_at mir_value_plan_state
#define LIVE_IN MIR_VALUE_LIVE_IN
#define LIVE_OUT MIR_VALUE_LIVE_OUT
typedef MIRValuePlan Plan;
typedef MIRValueBinding Binding;
typedef MIRValueRow Value;

static size_t binding_of(const Plan *p, uint32_t syntax_id)
{
    for (size_t b = 0; syntax_id != 0 && b < p->binding_count; b++)
        if (p->bindings[b].syntax_id == syntax_id) return b;
    return NONE;
}

size_t mir_value_binding_named(const Plan *p, const ASTNode *node)
{
    return node != NULL && node->type == AST_IDENTIFIER
        ? binding_of(p, ast_identifier_binding_syntax_id(node)) : NONE;
}

static size_t name_hash(const char *name)
{
    size_t h = 1469598103934665603u;
    for (; *name; name++) h = (h ^ (unsigned char)*name) * 1099511628211u;
    return h;
}

size_t mir_value_of(const Plan *p, const char *name)
{
    if (name == NULL || p->value_count == 0) return NONE;
    for (size_t s = name_hash(name) & p->slot_mask; p->slots[s] != 0; s = (s + 1) & p->slot_mask)
        if (strcmp(p->values[p->slots[s] - 1].name, name) == 0) return p->slots[s] - 1;
    return NONE;
}

uint8_t *mir_value_plan_state(const Plan *p, size_t block, size_t value)
{
    return &p->state[block * p->value_count + value];
}

size_t mir_value_plan_group(Plan *p, size_t v)
{
    while (p->values[v].group != v) v = p->values[v].group = p->values[p->values[v].group].group;
    return v;
}

bool mir_value_routine_has_plan(const MIRRoutine *r)
{
    return r->kind == MIR_SCOPE_FUNCTION && r->hir_routine != NULL && r->hir_routine->has_cfg &&
        !r->used_non_cfg_body_fallback && r->blocks != NULL && r->has_liveness &&
        r->ast != NULL && r->ast->type == AST_FUNC_DECL;
}

bool mir_value_grow(void **rows, size_t count, size_t *capacity, size_t size)
{
    if (count < *capacity) return true;
    size_t next = *capacity ? *capacity * 2 : 16;
    void *grown = realloc(*rows, next * size);
    if (grown == NULL) return false;
    *rows = grown;
    *capacity = next;
    return true;
}

static bool is_record_type(const char *type)
{
    return strcmp(type, "String") != 0 && strncmp(type, "Array<", 6) != 0;
}

static bool collect_bindings(Plan *p)
{
    const MIRRoutine *r = p->r;
    bool any = false;
    p->bindings = calloc(r->source_local_type_count + r->param_count + 1, sizeof(*p->bindings));
    if (p->bindings == NULL) return false;
    for (size_t l = 0; l < r->source_local_type_count; l++) {
        const MIRSourceLocalType *local = &r->source_local_types[l];
        if (local->type_name == NULL || local->binding_syntax_id == 0 || local->is_callable) continue;
        bool owned = mir_storage_kind(r->program, local->type_name) == MIR_STORAGE_OWNED;
        bool slice = strncmp(local->type_name, "Slice<", 6) == 0;
        if (!owned && !slice) continue;
        p->bindings[p->binding_count++] = (Binding){.syntax_id = local->binding_syntax_id,
            .type_name = local->type_name, .param = NONE, .is_slice = slice,
            .is_text = strcmp(local->type_name, "String") == 0,
            .is_record = owned && is_record_type(local->type_name)};
        any |= owned;
    }
    for (size_t i = 0; i < r->param_count; i++) {
        if (!mir_value_param_is_followed(r, i)) continue;
        p->bindings[p->binding_count++] = (Binding){.syntax_id = r->params[i]->stable_id,
            .type_name = r->param_type_names[i], .param = i,
            .is_text = strcmp(r->param_type_names[i], "String") == 0,
            .is_record = is_record_type(r->param_type_names[i]),
            .in_out = r->param_abi_facts[i].carriage == MIR_PARAM_CARRIAGE_VALUE_RESULT};
        any = true;
    }
    if (!any) p->binding_count = 0;
    return true;
}

static bool add_value(Plan *p, size_t *capacity, const char *name, size_t binding, size_t block, bool unknown)
{
    if (!mir_value_grow((void **)&p->values, p->value_count, capacity, sizeof(*p->values))) return false;
    size_t v = p->value_count++;
    p->values[v] = (Value){.name = name, .binding = binding, .block = block, .group = v,
        .looks_at = NONE, .unknown = unknown};
    return true;
}

/* A binding written without a name of its own has no value to follow. */
static bool collect_values(Plan *p)
{
    const MIRRoutine *r = p->r;
    size_t capacity = 0;
    for (size_t b = 0; b < r->block_count; b++) {
        const MIRBasicBlock *block = &r->blocks[b];
        if (!block->is_reachable) continue;
        for (size_t i = 0; i < block->instruction_count; i++) {
            const MIRInstruction *inst = &block->instructions[i];
            if (inst->kind == MIR_INST_DEF || inst->kind == MIR_INST_PHI) {
                size_t binding = binding_of(p, inst->binding_syntax_id);
                if (binding != NONE && inst->result_name != NULL &&
                    !add_value(p, &capacity, inst->result_name, binding, b, false)) return false;
            }
            if (inst->kind == MIR_INST_DESTRUCTURE && inst->destructure_result_names != NULL)
                for (size_t d = 0; d < inst->destructure_binding_count; d++) {
                    size_t binding = binding_of(p, inst->destructure_binding_ids[d]);
                    if (binding != NONE && inst->destructure_result_names[d] != NULL &&
                        !add_value(p, &capacity, inst->destructure_result_names[d], binding, b, true))
                        return false;
                }
        }
    }
    size_t slots = 16;
    while (slots < p->value_count * 2) slots *= 2;
    p->slots = calloc(slots, sizeof(*p->slots));
    p->slot_mask = slots - 1;
    p->state = calloc(r->block_count * p->value_count + 1, sizeof(*p->state));
    p->touched = calloc(p->value_count + 1, sizeof(*p->touched));
    if (p->slots == NULL || p->state == NULL || p->touched == NULL) return false;
    for (size_t v = 0; v < p->value_count; v++) {
        size_t twin = mir_value_of(p, p->values[v].name);
        if (twin != NONE) {
            p->values[twin].unknown = p->values[v].unknown = true;
            continue;
        }
        size_t s = name_hash(p->values[v].name) & p->slot_mask;
        while (p->slots[s] != 0) s = (s + 1) & p->slot_mask;
        p->slots[s] = v + 1;
    }
    return true;
}

static void read_liveness(Plan *p)
{
    const MIRRoutine *r = p->r;
    for (size_t b = 0; b < r->block_count; b++) {
        const MIRBasicBlock *block = &r->blocks[b];
        for (size_t i = 0; i < block->live_in_name_count; i++) {
            size_t v = mir_value_of(p, block->live_in_names[i]);
            if (v != NONE) *state_at(p, b, v) |= LIVE_IN;
        }
        for (size_t i = 0; i < block->live_out_name_count; i++) {
            size_t v = mir_value_of(p, block->live_out_names[i]);
            if (v != NONE) *state_at(p, b, v) |= LIVE_OUT;
        }
    }
}

size_t mir_value_touched(const Plan *p, size_t binding)
{
    size_t found = NONE;
    for (size_t t = 0; t < p->touched_count; t++)
        if (p->values[p->touched[t]].binding == binding) {
            if (found != NONE) return NONE;
            found = p->touched[t];
        }
    return found;
}

/* The instruction reads what the caller passed, before any assignment to
 * the parameter gave it a value of its own. A parameter that is never
 * assigned has no versions, so its reads are not listed as uses. */
static bool reads_passed(const Plan *p, size_t binding)
{
    const char *name = p->r->params[p->bindings[binding].param]->name;
    size_t length = name ? strlen(name) : 0;
    bool assigned = false;
    for (size_t t = 0; t < p->touched_count; t++)
        if (p->values[p->touched[t]].binding == binding) return false;
    for (size_t v = 0; v < p->value_count && !assigned; v++) assigned = p->values[v].binding == binding;
    if (!assigned) return true;
    for (size_t u = 0; name != NULL && u < p->reading->use_count; u++) {
        const char *use = p->reading->uses[u];
        if (strncmp(use, name, length) == 0 && (use[length] == '\0' || strcmp(use + length, ".0") == 0))
            return true;
    }
    return false;
}

bool mir_value_is_passed(const Plan *p, size_t binding)
{
    return p->bindings[binding].param != NONE && reads_passed(p, binding);
}

bool mir_value_plan_collect(Plan *p)
{
    if (!collect_bindings(p) || !collect_values(p)) return false;
    read_liveness(p);
    return true;
}
