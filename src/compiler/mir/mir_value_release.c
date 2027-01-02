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

#include "../../common/arena.h"
#include "mir_base_helpers.h"
#include "mir_call_fact.h"
#include "mir_dce.h"
#include "mir_loop_collection_cleanup.h"

#define NONE MIR_VALUE_NONE
typedef MIRValuePlan Plan;
typedef MIRValueBinding Binding;
typedef MIRValueRow Value;
typedef MIRValueStore Store;
#define state_at mir_value_plan_state
#define owned mir_value_plan_owns

static bool is_text(const char *type)
{
    return type != NULL && strcmp(type, "String") == 0;
}

bool mir_value_release_planned(const MIRInstruction *inst)
{
    const MIRResourceRuntimeRow *row = mir_collection_retirement_runtime_row(inst);
    return (inst->kind == MIR_INST_CLEANUP_EDGE && inst->collection_cleanup_kind == 4) ||
        (row != NULL && mir_storage_release_row(row->abi_type_name) != NULL);
}

void mir_value_copies_begin(MIRValueCopies *copies, const MIRInstruction *inst)
{
    *copies = (MIRValueCopies){.rows = inst->value_copies, .count = inst->value_copy_count,
        .temps = inst->value_temps, .temp_count = inst->value_temp_count,
        .gives = inst->value_gives, .give_count = inst->value_give_count};
}

const char *mir_value_copies_take(MIRValueCopies *copies, const ASTNode *node)
{
    if (copies->making == node) return NULL;
    for (size_t i = 0; i < copies->count; i++) {
        if (copies->rows[i].site != node) continue;
        copies->made++;
        copies->making = node;
        return copies->rows[i].type_name;
    }
    return NULL;
}

const MIRValueTemp *mir_value_temp_take(MIRValueCopies *copies, const ASTNode *node)
{
    /* A literal may be copied, and its own storage kept as well. */
    for (size_t i = copies->catching == node ? copies->catching_row + 1 : 0; i < copies->temp_count; i++) {
        if (copies->temps[i].site != node) continue;
        copies->caught++;
        copies->catching = node;
        copies->catching_row = i;
        return &copies->temps[i];
    }
    return NULL;
}

const MIRValueTemp *mir_value_temp_of(const MIRValueCopies *copies, const ASTNode *node)
{
    for (size_t i = copies->temp_count; i-- > 0;)
        if (copies->temps[i].site == node) return &copies->temps[i];
    return NULL;
}

const MIRValueGive *mir_value_give_take(MIRValueCopies *copies, const ASTNode *node, size_t *at)
{
    for (; *at < copies->give_count; (*at)++) {
        if (copies->gives[*at].after != node) continue;
        copies->given++;
        return &copies->gives[(*at)++];
    }
    return NULL;
}

bool mir_value_give_is_late(const MIRValueCopies *copies, const ASTNode *argument)
{
    for (size_t k = 0; k < copies->give_count; k++)
        if (copies->gives[k].late && (copies->gives[k].named == argument || copies->gives[k].spares == argument)) return true;
    return false;
}

ASTNode *mir_value_spared(MIRValueCopies *copies, ASTNode *node)
{
    for (size_t k = 0; node != NULL && node->type == AST_CALL && k < copies->give_count; k++) {
        if (copies->gives[k].spares != node) continue;
        copies->spared++;
        return (ASTNode *)copies->gives[k].named;
    }
    return node;
}

bool mir_value_copies_done(const MIRValueCopies *copies)
{
    size_t spared = 0;
    for (size_t k = 0; k < copies->give_count; k++) spared += copies->gives[k].spares != NULL;
    return copies->made == copies->count && copies->caught == copies->temp_count &&
        copies->given == copies->give_count && copies->spared == spared;
}

const char *mir_value_change_released(const MIRInstruction *inst, const ASTNode *call)
{
    if (inst == NULL || (inst->kind != MIR_INST_STMT &&
        (inst->kind != MIR_INST_ASSIGN || inst->replaced_value != NULL || call->type != AST_ARRAY_ACCESS))) return NULL;
    return call == (inst->expr0 != NULL ? inst->expr0 : inst->expr1) ? inst->replaced_value_type : NULL;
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

static bool same_text(const char *a, const char *b)
{
    return a == b || (a != NULL && b != NULL && strcmp(a, b) == 0);
}

/* The copies the stores of one instruction make: of their sources, or of
 * the parts of them. */
static bool place_copies(Plan *p, size_t first, size_t end, bool issue)
{
    MIRInstruction *inst = (MIRInstruction *)p->stores[first].inst;
    size_t count = 0;
    for (size_t k = first; k < end; k++) count += mir_value_store_copies(p, &p->stores[k]);
    for (size_t i = 0; i < p->part_count; i++)
        count += p->parts[i].store >= first && p->parts[i].store < end && mir_value_part_copies(p, &p->parts[i]);
    if (!issue && count != inst->value_copy_count) return false;
    if (count == 0) return true;
    MIRValueCopy *rows = issue ? pgy_arena_calloc(&((MIRRoutine *)p->r)->scratch, count * sizeof(*rows)) : NULL;
    if (issue && rows == NULL) return false;
    size_t at = 0;
    for (size_t i = 0; i < p->part_count + end - first; i++) {
        const MIRValuePart *part = i < p->part_count ? &p->parts[i] : NULL;
        const Store *s = part == NULL ? &p->stores[first + i - p->part_count] : NULL;
        if (part != NULL ? part->store < first || part->store >= end || !mir_value_part_copies(p, part)
                         : !mir_value_store_copies(p, s)) continue;
        MIRValueCopy row = part != NULL ? (MIRValueCopy){part->site, part->type}
                                        : (MIRValueCopy){s->source, s->type};
        if (issue) rows[at] = row;
        else if (inst->value_copies[at].site != row.site ||
                 !same_text(inst->value_copies[at].type_name, row.type_name)) return false;
        at++;
    }
    if (issue) {
        inst->value_copies = rows;
        inst->value_copy_count = count;
    }
    return true;
}

static bool has_no_result(const MIRRoutine *r, const ASTNode *after)
{
    const MIRRoutine *callee = mir_direct_callee(r, after);
    return callee != NULL && (callee->return_type_name == NULL || strcmp(callee->return_type_name, "Void") == 0 ||
        strcmp(callee->return_type_name, "Never") == 0);
}

/* The places the stores of one instruction leave empty. */
static bool place_gives(Plan *p, size_t first, size_t end, bool issue)
{
    MIRInstruction *inst = (MIRInstruction *)p->stores[first].inst;
    size_t count = 0, at = 0;
    for (size_t k = first; k < end; k++) count += p->stores[k].gives;
    for (size_t i = 0; i < p->part_count; i++)
        count += p->parts[i].store >= first && p->parts[i].store < end && p->parts[i].gives;
    if (!issue && count != inst->value_give_count) return false;
    if (count == 0) return true;
    MIRValueGive *rows = issue ? pgy_arena_calloc(&((MIRRoutine *)p->r)->scratch, count * sizeof(*rows)) : NULL;
    if (issue && rows == NULL) return false;
    for (size_t i = 0; i < p->part_count + end - first; i++) {
        const MIRValuePart *part = i < p->part_count ? &p->parts[i] : NULL;
        const Store *s = &p->stores[part != NULL ? part->store : first + i - p->part_count];
        if (part != NULL ? part->store < first || part->store >= end || !part->gives : !s->gives) continue;
        const ASTNode *named = part != NULL ? part->site : s->source, *spares = part != NULL ? part->spares : s->spares;
        const ASTNode *place = mir_value_given_place(p, named, part != NULL ? part->named : s->named,
            issue ? NULL : inst->value_gives[at].place);
        if (place == NULL) return false;
        bool late = part != NULL && part->late;
        const ASTNode *after = late || (part != NULL && part->early) ? named : mir_value_store_taker(s);
        MIRValueGive row = {after, place, part != NULL ? part->type : s->type,
            s->given != NULL && after == s->given && has_no_result(p->r, after), late, named, spares};
        if (issue) rows[at] = row;
        else if (inst->value_gives[at].after != row.after || inst->value_gives[at].named != named ||
                 inst->value_gives[at].spares != spares ||
                 inst->value_gives[at].gives_nothing != row.gives_nothing || inst->value_gives[at].late != row.late ||
                 !same_text(inst->value_gives[at].type_name, row.type_name)) return false;
        at++;
    }
    if (issue) {
        inst->value_gives = rows;
        inst->value_give_count = count;
    }
    return true;
}

/* What each store does besides storing: copy what it may not take, release
 * what it stores over, and say that its value is released here. */
static bool place_stores(Plan *p, bool issue)
{
    size_t marks = 0, found = 0, first = 0;
    uint64_t copied = 0;
    for (; first < p->store_count && p->stores[first].inst == &p->entry; first++)
        if (mir_value_store_copies(p, &p->stores[first]))
            copied |= UINT64_C(1) << p->bindings[p->stores[first].param].param;
    if (issue) ((MIRRoutine *)p->r)->params_copied = copied;
    else if (p->r->params_copied != copied) return false;
    for (size_t k = first, next; k < p->store_count; k = next) {
        MIRInstruction *inst = (MIRInstruction *)p->stores[k].inst;
        bool owns = false, over = false;
        const char *name = NULL, *type = NULL;
        for (next = k; next < p->store_count && p->stores[next].inst == inst; next++) {
            const Store *s = &p->stores[next];
            if (s->given != NULL || (s->inst->kind == MIR_INST_RETURN && s->place == NONE) || !mir_value_store_is_owned(p, s)) continue;
            owns = true;
            if (s->adds || (!s->in_place && s->place == NONE)) continue;
            if (over) return false;
            over = true;
            name = s->in_place ? p->values[s->value].name : NULL;
            type = s->type;
        }
        if (!place_copies(p, k, next, issue) || !place_gives(p, k, next, issue)) return false;
        if (issue) {
            inst->replaced_value = name;
            inst->replaced_value_type = type;
            inst->defines_released_value = owns && !over;
        } else if (inst->defines_released_value != (owns && !over) ||
                   !same_text(name, inst->replaced_value) || !same_text(type, inst->replaced_value_type)) {
            return false;
        }
        marks += inst->value_copy_count != 0 || inst->value_give_count != 0 || owns;
    }
    for (size_t b = 0; b < p->r->block_count; b++)
        for (size_t i = 0; i < p->r->blocks[b].instruction_count; i++) {
            const MIRInstruction *inst = &p->r->blocks[b].instructions[i];
            found += inst->value_copy_count != 0 || inst->value_give_count != 0 || inst->replaced_value_type != NULL ||
                inst->defines_released_value;
        }
    return found == marks;
}

/* The first slot of the type that no value of this instruction waits in. */
static size_t slot_for(const char **types, size_t *count, const MIRValueTemp *rows, size_t row_count,
                       const char *type)
{
    for (size_t slot = 0; slot < *count; slot++) {
        bool taken = strcmp(types[slot], type) != 0;
        for (size_t i = 0; i < row_count && !taken; i++) taken = rows[i].slot == slot;
        if (!taken) return slot;
    }
    types[*count] = type;
    return (*count)++;
}

/* What a loop or a case names is copied where its body starts. */
static bool place_elements(Plan *p, bool issue)
{
    MIRRoutine *r = (MIRRoutine *)p->r;
    size_t count = 0;
    for (size_t v = 0; v < p->value_count; v++) count += p->values[v].copied;
    MIRValueElement *rows = issue && count != 0 ? pgy_arena_calloc(&r->scratch, count * sizeof(*rows)) : NULL;
    if (issue && count != 0 && rows == NULL) return false;
    if (issue) {
        r->value_elements = rows;
        r->value_element_count = count;
    }
    if (r->value_element_count != count) return false;
    for (size_t v = 0, at = 0; v < p->value_count; v++) {
        Value *value = &p->values[v];
        if (!value->copied) continue;
        MIRValueElement row = {value->block, value->taken_by->source_stable_id,
            value->taken_by->branch_shape != MIR_BRANCH_MATCH_CASE, value->label, p->bindings[value->binding].type_name};
        if (rows != NULL) rows[at] = row;
        const MIRValueElement *kept = &r->value_elements[at++];
        value->row = at;
        if (kept->body != row.body || kept->taken_by != row.taken_by || kept->in_loop != row.in_loop ||
            !same_text(kept->name, row.name) ||
            !same_text(kept->type_name, row.type_name)) return false;
    }
    return true;
}

/* A literal may be copied, and its own storage kept as well. The copy is
 * taken of the literal, so its row comes first. */
static void put_copies_first(MIRValueTemp *rows, size_t count)
{
    for (size_t i = 1; i < count; i++)
        for (size_t own = 0; rows[i].copied && own < i; own++)
            if (rows[own].site == rows[i].site && !rows[own].copied) {
                MIRValueTemp copy = rows[i];
                rows[i] = rows[own];
                rows[own] = copy;
                break;
            }
}

/* The values without a name each instruction releases when it is done. */
static bool place_made(Plan *p, bool issue)
{
    MIRRoutine *r = (MIRRoutine *)p->r;
    const char **types = calloc(p->made_count + 1, sizeof(*types));
    MIRValueTemp *rows = calloc(p->made_count + 1, sizeof(*rows));
    size_t slots = 0, found = 0, placed = 0;
    bool valid = types != NULL && rows != NULL;
    for (size_t k = 0, next; valid && k < p->made_count; k = next) {
        MIRInstruction *inst = (MIRInstruction *)p->made[k].inst;
        size_t count = 0;
        for (next = k; next < p->made_count && p->made[next].inst == inst; next++) {
            const MIRValueMade *made = &p->made[next];
            if (!mir_value_made_is_released(p, made)) continue;
            rows[count] = (MIRValueTemp){made->node, made->type,
                slot_for(types, &slots, rows, count, made->type), made->copied, made->backing};
            count++;
        }
        put_copies_first(rows, count);
        placed += count;
        if (issue && count != 0) {
            MIRValueTemp *kept = pgy_arena_calloc(&r->scratch, count * sizeof(*kept));
            valid = kept != NULL;
            if (valid) memcpy(kept, rows, count * sizeof(*kept));
            inst->value_temps = kept;
            inst->value_temp_count = valid ? count : 0;
        }
        valid = valid && count == inst->value_temp_count;
        for (size_t i = 0; valid && i < count; i++)
            valid = inst->value_temps[i].site == rows[i].site && inst->value_temps[i].slot == rows[i].slot &&
                inst->value_temps[i].copied == rows[i].copied && inst->value_temps[i].backing == rows[i].backing &&
                same_text(inst->value_temps[i].type_name, rows[i].type_name);
    }
    valid = valid && place_elements(p, issue);
    for (size_t b = 0; b < r->block_count; b++)
        for (size_t i = 0; i < r->blocks[b].instruction_count; i++)
            found += r->blocks[b].instructions[i].value_temp_count;
    if (issue && valid && slots != 0) {
        const char **kept = pgy_arena_calloc(&r->scratch, slots * sizeof(*kept));
        valid = kept != NULL;
        if (valid) memcpy(kept, types, slots * sizeof(*kept));
        r->value_slot_types = kept;
        r->value_slot_count = valid ? slots : 0;
    }
    valid = valid && found == placed && r->value_slot_count == slots;
    for (size_t s = 0; valid && s < slots; s++) valid = same_text(r->value_slot_types[s], types[s]);
    free(types);
    free(rows);
    return valid;
}

/* Put each release on its edge, or count the ones already there. */
static bool place(Plan *p, bool issue, size_t *expected)
{
    MIRRoutine *r = (MIRRoutine *)p->r;
    if (!place_stores(p, issue) || !place_made(p, issue)) return false;
    for (size_t b = 0; b < r->block_count && p->value_count != 0; b++) {
        if (!r->blocks[b].is_reachable) continue;
        size_t next[2] = {r->blocks[b].has_succ_true ? r->blocks[b].succ_true : NONE,
                          r->blocks[b].has_succ_false ? r->blocks[b].succ_false : NONE};
        bool returns = is_return_block(&r->blocks[b]);
        for (size_t v = 0; v < p->value_count; v++) {
            const Value *value = &p->values[v];
            const Binding *binding = &p->bindings[value->binding];
            uint8_t state = *state_at(p, b, v);
            if (!owned(p, v) || (state & MIR_VALUE_HANDED_ON) || (binding->is_object &&
                    !mir_object_releases(r->program, mir_object_declaration(r->program, binding->type_name))) ||
                (!(state & MIR_VALUE_LIVE_IN) && value->block != b)) continue;
            const char *name = value->copied ? value->label : value->name;
            if (returns && !mir_record_value_release(r, b, binding->syntax_id, value->row, name, SIZE_MAX,
                    issue, expected, binding->type_name)) return false;
            for (size_t s = 0; s < 2 && !returns; s++) {
                if (next[s] >= r->block_count || (s == 1 && next[1] == next[0]) ||
                    (*state_at(p, next[s], v) & MIR_VALUE_LIVE_IN) ||
                    join_takes(&r->blocks[next[s]], b, value->name)) continue;
                if (!mir_record_value_release(r, b, binding->syntax_id, value->row, name, next[s],
                        issue, expected, binding->type_name)) return false;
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
    if (node->type != AST_CALL) return;
    const MIRRoutine *callee = mir_direct_callee(t->r, node);
    bool made = callee != NULL && is_text(callee->return_type_name) && callee->returns_owned_value;
    uint32_t id = ast_node_stable_id(node);
    if (t->issue && made && t->facts && id != 0 && id < t->facts->count) t->facts->sites[id] |= PGY_STRING_MADE;
    /* A call that lost its target must not keep a release issued before. */
    t->valid &= ((pgy_string_site(t->facts, id) & PGY_STRING_MADE) != 0) == made;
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
        t->valid &= ((t->facts->sites[id] & (1u << k)) != 0) == releases;
    }
}

bool mir_plan_value_releases(MIRProgram *mir, char **error)
{
    if (mir == NULL || !mir_storage_index_build(mir) || !mir_value_settle_promises(mir))
        return fail(NULL, error);
    TextCalls calls = {.facts = (PgyStringLifetime *)mir->string_lifetime, .issue = true, .valid = true};
    for (size_t i = 0; i < mir->routine_count; i++) {
        calls.r = &mir->routines[i];
        mir_value_walk(calls.r, visit_text_call, &calls);
    }
    for (size_t i = 0; i < mir->routine_count; i++) {
        calls.r = &mir->routines[i];
        mir_value_walk(calls.r, visit_text_reader, &calls);
        if (!calls.valid) return fail(calls.r, error);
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

static bool promises_hold(Plan *p)
{
    const MIRRoutine *r = p->r;
    bool sees = p->objects != NONE && ((mir_value_plan_result_sees(p) >> MIR_VALUE_OBJECTS) & 1);
    bool loses = p->objects != NONE && p->bindings[p->objects].loses;
    uint64_t whole, taken = mir_value_plan_params_taken(p, &whole);
    return mir_value_denials_hold(p) && (!loses || r->objects_lose) && (!sees || r->result_sees_objects) &&
        (!r->returns_owned_value || mir_value_result_is_made(p)) &&
        (r->params_read & ~mir_value_plan_params_read(p)) == 0 &&
        (p->result_looks.any & ~r->result_keeps.any) == 0 && (p->result_looks.whole & ~r->result_keeps.whole) == 0 &&
        (p->inout_looks.any & ~r->inout_keeps.any) == 0 && (p->inout_looks.whole & ~r->inout_keeps.whole) == 0 &&
        (mir_value_plan_result_sees(p) & r->params_read & ~r->result_sees) == 0 && mir_value_passes_hold(p) &&
        mir_value_touched_holds(r) && (r->params_taken & ~taken) == 0 && (r->params_whole & ~whole) == 0 &&
        (r->params_taken & r->params_spent) == 0 && mir_value_takes_hold(p, NULL, NULL);
}

bool mir_validate_value_releases(const MIRRoutine *r, char **error)
{
    size_t expected = 0;
    Plan p;
    if (r == NULL) return fail(r, error);
    bool valid = mir_value_plan_make(&p, r) && place(&p, false, &expected) &&
        expected == planned_count(r) && promises_hold(&p);
    mir_value_plan_free(&p);
    TextCalls calls = {.r = r, .facts = (PgyStringLifetime *)r->program->string_lifetime, .valid = true};
    mir_value_walk(r, visit_text_call, &calls);
    mir_value_walk(r, visit_text_reader, &calls);
    return (valid && calls.valid) || fail(r, error);
}
