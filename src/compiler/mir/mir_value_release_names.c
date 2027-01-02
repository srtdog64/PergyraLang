/* The names a release plan follows, the values they have in the blocks of a
 * routine, and where each of those lives. */

#include "mir_value_release_internal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mir_decl_headers.h"

#define NONE MIR_VALUE_NONE
#define state_at mir_value_plan_state
#define LIVE_IN MIR_VALUE_LIVE_IN
#define LIVE_OUT MIR_VALUE_LIVE_OUT
typedef MIRValuePlan Plan;
typedef MIRValueBinding Binding;
typedef MIRValueRow Value;

static size_t row_of(const Plan *p, uint32_t syntax_id)
{
    for (size_t b = 0; syntax_id != 0 && b < p->binding_count; b++)
        if (p->bindings[b].syntax_id == syntax_id) return b;
    return NONE;
}

static size_t binding_of(const Plan *p, uint32_t syntax_id)
{
    size_t b = row_of(p, syntax_id);
    return b != NONE && p->bindings[b].is_object ? p->objects : b;
}

size_t mir_value_binding_named(const Plan *p, const ASTNode *node)
{
    return node != NULL && node->type == AST_IDENTIFIER
        ? binding_of(p, ast_identifier_binding_syntax_id(node)) : NONE;
}

size_t mir_value_object_named(const Plan *p, const ASTNode *node)
{
    size_t b = node != NULL && node->type == AST_IDENTIFIER
        ? row_of(p, ast_identifier_binding_syntax_id(node)) : NONE;
    return b != NONE && p->bindings[b].is_object ? b : NONE;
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
    return (r->kind == MIR_SCOPE_FUNCTION || r->kind == MIR_SCOPE_METHOD) && r->hir_routine != NULL && r->hir_routine->has_cfg &&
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

/* A zone and a world name the objects that lie in them without a receiver. */
static const MIRDeclHeader *bare_host(const MIRRoutine *r)
{
    const MIRDeclHeader *host = r->kind == MIR_SCOPE_METHOD ? mir_object_declaration(r->program, r->owner_name) : NULL;
    return host != NULL && mir_decl_header_ast_type_or(host, AST_PROGRAM) != AST_CLASS_DECL ? host : NULL;
}

/* The names of objects, and the one binding they share. */
static void collect_objects(Plan *p)
{
    const MIRRoutine *r = p->r;
    const MIRDeclHeader *host = bare_host(r);
    for (size_t f = 0; host != NULL && f < host->field_metadata_count; f++)
        if (host->field_metadata[f].source_syntax_id != 0 &&
            mir_object_declaration(r->program, host->field_metadata[f].type_name) != NULL)
            p->bindings[p->binding_count++] = (Binding){.syntax_id = host->field_metadata[f].source_syntax_id,
                .type_name = host->field_metadata[f].type_name, .param = NONE, .element = NONE, .is_object = true};
    for (size_t l = 0; l < r->source_local_type_count; l++) {
        const MIRSourceLocalType *local = &r->source_local_types[l];
        if (local->binding_syntax_id != 0 && mir_object_declaration(r->program, local->type_name) != NULL)
            p->bindings[p->binding_count++] = (Binding){.syntax_id = local->binding_syntax_id,
                .type_name = local->type_name, .param = NONE, .element = NONE, .is_object = true};
    }
    for (size_t i = 0; r->params != NULL && r->param_type_names != NULL && i < r->param_count; i++)
        if (r->params[i] != NULL && r->params[i]->stable_id != 0 &&
            mir_object_declaration(r->program, mir_value_param_type(r, i)) != NULL)
            p->bindings[p->binding_count++] = (Binding){.syntax_id = r->params[i]->stable_id,
                .type_name = mir_value_param_type(r, i), .param = NONE, .element = NONE, .is_object = true};
    p->objects = p->binding_count;
    p->bindings[p->binding_count++] = (Binding){.type_name = "", .param = MIR_VALUE_OBJECTS, .element = NONE,
        .has_parts = true, .in_out = true};
}

/* The keys of a map that only reads follow have a release of their own. */
static bool keys_are_released(const MIRRoutine *r, uint32_t binding)
{
    for (size_t b = 0; b < r->block_count; b++)
        for (size_t i = 0; i < r->blocks[b].instruction_count; i++) {
            const MIRInstruction *inst = &r->blocks[b].instructions[i];
            if (inst->kind == MIR_INST_CLEANUP_EDGE && inst->collection_cleanup_kind == 2 &&
                inst->binding_syntax_id == binding) return true;
        }
    return false;
}

static bool collect_bindings(Plan *p)
{
    const MIRRoutine *r = p->r;
    bool any = r->program->objects_followed;
    const MIRDeclHeader *host = bare_host(r);
    size_t room = (r->source_local_type_count + r->param_count + r->match_binding_type_fact_count + 1) * 2;
    p->bindings = calloc(room + (host != NULL ? host->field_metadata_count : 0), sizeof(*p->bindings));
    if (p->bindings == NULL) return false;
    if (any) collect_objects(p);
    for (size_t l = 0; l < r->source_local_type_count; l++) {
        const MIRSourceLocalType *local = &r->source_local_types[l];
        if (local->type_name == NULL || local->binding_syntax_id == 0 || local->is_callable) continue;
        if (local->initializer_collection_producer == 1 && keys_are_released(r, local->binding_syntax_id)) continue;
        bool owned = mir_storage_kind(r->program, local->type_name) == MIR_STORAGE_OWNED;
        bool slice = mir_value_is_slice(local->type_name);
        bool view = mir_storage_kind(r->program, local->type_name) == MIR_STORAGE_VIEW;
        if (!owned && !view) continue;
        p->bindings[p->binding_count++] = (Binding){.syntax_id = local->binding_syntax_id,
            .type_name = local->type_name, .param = NONE, .element = NONE, .is_slice = slice, .is_view = view,
            .is_text = strcmp(local->type_name, "String") == 0,
            .has_parts = mir_storage_has_parts(r->program, local->type_name)};
        any |= owned;
    }
    for (size_t m = 0; m < r->match_binding_type_fact_count; m++) {
        const MIRMatchBindingTypeFact *bound = &r->match_binding_type_facts[m];
        if (bound->binding_syntax_id == 0 || row_of(p, bound->binding_syntax_id) != NONE ||
            mir_storage_kind(r->program, bound->binding_type_name) != MIR_STORAGE_OWNED) continue;
        p->bindings[p->binding_count++] = (Binding){.syntax_id = bound->binding_syntax_id,
            .type_name = bound->binding_type_name, .param = NONE, .element = NONE,
            .is_text = strcmp(bound->binding_type_name, "String") == 0,
            .has_parts = mir_storage_has_parts(r->program, bound->binding_type_name)};
        any = true;
    }
    for (size_t i = 0; i < r->param_count; i++) {
        if (!mir_value_param_is_followed(r, i)) continue;
        p->bindings[p->binding_count++] = (Binding){.syntax_id = r->params[i]->stable_id,
            .type_name = mir_value_param_type(r, i), .param = i, .element = NONE,
            .is_text = strcmp(mir_value_param_type(r, i), "String") == 0,
            .has_parts = mir_storage_has_parts(r->program, mir_value_param_type(r, i)),
            .is_slice = mir_value_is_slice(mir_value_param_type(r, i)),
            .is_view = mir_storage_kind(r->program, mir_value_param_type(r, i)) == MIR_STORAGE_VIEW,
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

static const char *entry_name(const MIRRoutine *routine, size_t param)
{
    MIRRoutine *r = (MIRRoutine *)routine;
    const char *name = r->params[param]->name;
    if (r->entry_value_names == NULL)
        r->entry_value_names = pgy_arena_calloc(&r->scratch, r->param_count * sizeof(*r->entry_value_names));
    if (name == NULL || r->entry_value_names == NULL) return NULL;
    if (r->entry_value_names[param] == NULL) {
        size_t size = strlen(name) + sizeof(".0");
        char *made = pgy_arena_calloc(&r->scratch, size);
        if (made != NULL) snprintf(made, size, "%s.0", name);
        r->entry_value_names[param] = made;
    }
    return r->entry_value_names[param];
}

/* A parameter that is assigned has a value before that, which lies in what
 * the caller passed. What an inout one holds is the routine's until it goes
 * back, and what the routine takes over is its own. */
static bool collect_entries(Plan *p, size_t *capacity)
{
    size_t assigned = p->value_count;
    for (size_t b = 0; b < p->binding_count; b++) {
        bool any = false;
        if (p->bindings[b].param == NONE || b == p->objects || (p->bindings[b].in_out && p->bindings[b].is_view)) continue;
        bool taken = (p->r->params_taken >> p->bindings[b].param) & 1;
        for (size_t v = 0; v < assigned && !any; v++) any = p->values[v].binding == b;
        if (!any && !taken) continue;
        const char *name = entry_name(p->r, p->bindings[b].param);
        if (name == NULL || !add_value(p, capacity, name, b, p->r->entry_block,
                p->r->blocks[p->r->entry_block].predecessor_count != 0)) return false;
        p->bindings[b].loses |= p->bindings[b].in_out;
        p->values[p->value_count - 1].entry = true;
        p->values[p->value_count - 1].unlisted = !any;
        if (!any) p->bindings[b].element = p->value_count - 1;
        if (!taken) p->values[p->value_count - 1].of_params = UINT64_C(1) << p->bindings[b].param;
    }
    return true;
}

/* A loop takes its element at the top of the body, and a case what it gives
 * a name to. That name has no version of its own, and looks at what the loop
 * goes over or the case takes apart, which may be such a name itself. */
static bool collect_element(Plan *p, size_t *capacity, const MIRInstruction *loop, uint32_t id, size_t body,
                            size_t index)
{
    size_t binding = binding_of(p, id);
    size_t over = mir_value_binding_named(p, loop->expr0), whole = NONE;
    if (binding == NONE || over == NONE || over == p->objects || binding == p->objects || body >= p->r->block_count ||
        p->r->blocks[body].predecessor_count != 1 || p->bindings[binding].element != NONE) return true;
    bool passed = p->bindings[over].param != NONE && !((p->r->params_taken >> p->bindings[over].param) & 1);
    whole = p->bindings[over].element;
    for (size_t v = 0; v < p->value_count && p->bindings[over].element == NONE; v++) {
        if (p->values[v].binding != over) continue;
        passed = false;
        for (size_t u = 0; u < loop->use_count; u++) {
            if (strcmp(p->values[v].name, loop->uses[u]) != 0 || whole == v) continue;
            if (whole != NONE) return true;
            whole = v;
        }
    }
    if (whole == NONE && !passed) return true;
    if (!add_value(p, capacity, "", binding, body, false)) return false;
    p->values[p->value_count - 1].looks_at = whole;
    p->values[p->value_count - 1].element = p->values[p->value_count - 1].unlisted = true;
    p->values[p->value_count - 1].taken_by = loop;
    bool is_case = loop->branch_shape == MIR_BRANCH_MATCH_CASE;
    const ASTNode *pattern = is_case ? mir_instruction_match_pattern_at(loop, 0) : NULL;
    const ASTNode *named = pattern != NULL && pattern->type == AST_CALL && index < ast_call_arg_count(pattern)
        ? ast_call_argument(pattern, index) : NULL;
    p->values[p->value_count - 1].label = !is_case ? loop->arg0
        : named != NULL && named->type == AST_IDENTIFIER ? ast_identifier_name(named) : NULL;
    if (passed) p->values[p->value_count - 1].of_params = UINT64_C(1) << p->bindings[over].param;
    p->bindings[binding].element = p->value_count - 1;
    return true;
}

/* A binding written without a name of its own has no value to follow. */
/* Each pass finds the names whose loop or case goes over one found before. */
static bool collect_elements(Plan *p, size_t *capacity)
{
    const MIRRoutine *r = p->r;
    size_t before = p->value_count;
    for (size_t b = 0; b < r->block_count; b++) {
        const MIRBasicBlock *block = &r->blocks[b];
        for (size_t i = 0; block->is_reachable && block->has_succ_true && i < block->instruction_count; i++) {
            const MIRInstruction *inst = &block->instructions[i];
            if (inst->kind != MIR_INST_BRANCH) continue;
            if (inst->branch_shape == MIR_BRANCH_FOR_IN &&
                !collect_element(p, capacity, inst, inst->source_stable_id, block->succ_true, 0)) return false;
            for (size_t m = 0; inst->branch_shape == MIR_BRANCH_MATCH_CASE && m < r->match_binding_type_fact_count; m++)
                if (r->match_binding_type_facts[m].match_case_syntax_id == inst->source_stable_id &&
                    !collect_element(p, capacity, inst, r->match_binding_type_facts[m].binding_syntax_id,
                        block->succ_true, r->match_binding_type_facts[m].binding_index)) return false;
        }
    }
    return p->value_count == before || collect_elements(p, capacity);
}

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
                size_t binding = row_of(p, inst->binding_syntax_id);
                if (binding != NONE && inst->result_name != NULL &&
                    !add_value(p, &capacity, inst->result_name, binding, b, false)) return false;
            }
            if (inst->kind == MIR_INST_DESTRUCTURE && inst->destructure_result_names != NULL)
                for (size_t d = 0; d < inst->destructure_binding_count; d++) {
                    size_t binding = row_of(p, inst->destructure_binding_ids[d]);
                    if (binding != NONE && inst->destructure_result_names[d] != NULL &&
                        !add_value(p, &capacity, inst->destructure_result_names[d], binding, b, true))
                        return false;
                }
        }
    }
    if (!collect_entries(p, &capacity) || !collect_elements(p, &capacity)) return false;
    size_t slots = 16;
    while (slots < p->value_count * 2) slots *= 2;
    p->slots = calloc(slots, sizeof(*p->slots));
    p->slot_mask = slots - 1;
    p->state = calloc(r->block_count * p->value_count + 1, sizeof(*p->state));
    p->touched = calloc(p->value_count + 1, sizeof(*p->touched));
    if (p->slots == NULL || p->state == NULL || p->touched == NULL) return false;
    for (size_t v = 0; v < p->value_count; v++) {
        if (p->values[v].element) continue;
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
            if (v != NONE && !(p->values[v].entry && b == r->entry_block)) *state_at(p, b, v) |= LIVE_IN;
        }
        for (size_t i = 0; i < block->live_out_name_count; i++) {
            size_t v = mir_value_of(p, block->live_out_names[i]);
            if (v != NONE) *state_at(p, b, v) |= LIVE_OUT;
        }
    }
}

bool mir_value_loop_is_followed(const Plan *p, const MIRInstruction *loop)
{
    size_t b = loop->branch_shape == MIR_BRANCH_MATCH_CASE ? NONE : binding_of(p, loop->source_stable_id);
    bool followed = b == NONE || p->bindings[b].element != NONE;
    for (size_t m = 0; loop->branch_shape == MIR_BRANCH_MATCH_CASE && m < p->r->match_binding_type_fact_count; m++) {
        if (p->r->match_binding_type_facts[m].match_case_syntax_id != loop->source_stable_id) continue;
        b = binding_of(p, p->r->match_binding_type_facts[m].binding_syntax_id);
        followed &= b == NONE || p->bindings[b].element != NONE;
    }
    return followed;
}

size_t mir_value_touched(const Plan *p, size_t binding)
{
    size_t found = NONE;
    if (p->bindings[binding].element != NONE) return p->bindings[binding].element;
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
    if (binding == p->objects) return true;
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
    return p->bindings[binding].param != NONE && !((p->r->params_taken >> p->bindings[binding].param) & 1) &&
        reads_passed(p, binding);
}

bool mir_value_plan_collect(Plan *p)
{
    if (!collect_bindings(p) || !collect_values(p)) return false;
    read_liveness(p);
    return true;
}
