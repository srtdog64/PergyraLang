/* Reads a routine for the release plan: its local values, what each
 * instruction stores where, and how long the values live. What happens to a
 * name inside an expression is read in mir_value_release_expr.c. */

#include "mir_value_release_internal.h"

#include <stdlib.h>
#include <string.h>

#include "mir_base_helpers.h"
#include "mir_branch_source_facts.h"
#include "mir_call_fact.h"
#include "mir_decl_headers.h"
#include "mir_source_emit_predicates.h"
#include "mir_source_local_expr_types.h"

#define NONE MIR_VALUE_NONE
#define group_of mir_value_plan_group
#define LIVE_IN MIR_VALUE_LIVE_IN
#define state_at mir_value_plan_state
#define LIVE_OUT MIR_VALUE_LIVE_OUT
#define HANDED_ON MIR_VALUE_HANDED_ON
typedef MIRValuePlan Plan;
typedef MIRValueBinding Binding;
typedef MIRValueRow Value;
typedef MIRValueStore Store;
#define binding_named mir_value_binding_named
#define value_of mir_value_of
#define grow mir_value_grow
#define touched_value mir_value_touched
#define is_passed mir_value_is_passed
#define lend mir_value_lend
#define note_moment mir_value_note_moment
#define root_binding mir_value_root_binding
#define part_kind mir_value_part_kind
#define visit mir_value_visit
#define place_part mir_value_place_part
#define lend_staying mir_value_lend_staying

static bool tests_a_case(const MIRInstruction *inst)
{
    return inst->kind == MIR_INST_BRANCH && inst->branch_shape == MIR_BRANCH_MATCH_CASE;
}

static bool reads_loop_source(const MIRInstruction *inst)
{
    return inst->kind == MIR_INST_LOOP_INIT ||
        (inst->kind == MIR_INST_BRANCH && inst->branch_shape == MIR_BRANCH_FOR_IN);
}

static bool names_whole(const Plan *p, const ASTNode *source, const char *type)
{
    size_t b = binding_named(p, mir_value_text_source(p->r, source));
    return b != NONE && !p->bindings[b].is_slice && mir_storage_same_type(p->bindings[b].type_name, type);
}

/* `UnwrapOption(o).name` and `r.name` lead into what a name holds. */
static bool leads_into_name(const Plan *p, const ASTNode *node)
{
    while (node != NULL && (node->type == AST_MEMBER_ACCESS || node->type == AST_ARRAY_ACCESS || mir_value_opens(node) == 1))
        node = node->type == AST_MEMBER_ACCESS ? ast_member_object(node)
            : node->type == AST_ARRAY_ACCESS ? ast_array_access_array(node) : mir_value_opened(node, 0);
    return binding_named(p, node) != NONE;
}

void place_part(Plan *p, const ASTNode *source, const char *type, MIRValueStay stay)
{
    MIRStorageCase made;
    if (!mir_storage_has_slices(p->r->program, type)) stay = MIR_VALUE_STAYS_NOT;
    if (mir_value_constructed(p->r, source, type, &made)) {
        for (size_t f = made.count; f-- > 0;) {
            const char *field = mir_value_argument_part(&made, source, f);
            MIRStorageKind kind = mir_storage_kind(p->r->program, field);
            if (kind == MIR_STORAGE_OWNED) place_part(p, ast_call_argument(source, f), field, stay);
            if (kind == MIR_STORAGE_VIEW)
                lend_staying(p, ast_call_argument(source, f), MIR_VALUE_USE_READ, NONE, stay);
        }
        lend(p, source, MIR_VALUE_USE_PLACED, NONE);
        return;
    }
    const char *element = mir_value_literal_part(p->r, source, type);
    if (element != NULL) {
        for (size_t i = ast_array_literal_count(source); i-- > 0;)
            place_part(p, ast_array_literal_element(source, i), element, stay);
        lend(p, source, MIR_VALUE_USE_PLACED, NONE);
        return;
    }
    if (!grow((void **)&p->parts, p->part_count, &p->part_capacity, sizeof(*p->parts))) {
        p->failed = true;
        return;
    }
    bool born = mir_value_is_born(p->r, mir_value_text_source(p->r, source), type);
    p->parts[p->part_count] = (MIRValuePart){.store = p->open, .site = source, .type = type,
        .from = NONE, .born = born};
    if (born) lend_staying(p, source, MIR_VALUE_USE_UNKNOWN, NONE, stay);
    else lend_staying(p, source, names_whole(p, source, type) ? MIR_VALUE_USE_TAKEN : MIR_VALUE_USE_SEEN,
        p->part_count, stay);
    p->part_count++;
}

/* What the store changes lies in a value of its own that the plan follows. */
static bool open_place(Plan *p, Store *s, const ASTNode *place)
{
    size_t b = root_binding(p, place);
    if (b == NONE || !p->bindings[b].has_parts) return false;
    bool passed = is_passed(p, b);
    s->place = b;
    s->place_value = passed ? NONE : touched_value(p, b);
    if (b == p->objects) s->field = mir_object_field(p->r, place);
    if (b == p->objects && s->field == NULL) return false;
    return passed ? p->bindings[b].in_out : s->place_value != NONE;
}

/* The instruction puts slices into the value, or into what the routine
 * returns. Nobody else keeps them. */
static void keep_slices(Plan *p, size_t keeper, const ASTNode *source, MIRValueUse use)
{
    p->keeper = keeper;
    if (MIR_VALUE_KEEPS_HERE(keeper)) p->values[keeper].keeps = true;
    lend_staying(p, source, use, NONE, MIR_VALUE_STAYS_SLICES);
}

/* `t.words = source`, where no storage changes hands. */
static void keep_part(Plan *p, const ASTNode *place, const ASTNode *source)
{
    size_t keeper = mir_value_keeper_at(p, place);
    lend(p, place, MIR_VALUE_USE_HOLD, NONE);
    if (keeper != NONE) keep_slices(p, keeper, source, MIR_VALUE_USE_READ);
}

/* `r.a.b = source` and `xs[i] = source`. */
static bool open_part(Plan *p, Store *s, const ASTNode *target)
{
    MIRSourceLocalTypeScratch scratch = {0};
    if (target == NULL || (target->type != AST_MEMBER_ACCESS && target->type != AST_ARRAY_ACCESS) ||
        !mir_value_place_is_quiet(p->r, target)) return false;
    s->type = mir_storage_type_name(p->r->program,
        mir_source_local_expr_type_name(p->r->program, p->r, &scratch, (ASTNode *)target));
    return s->type != NULL && open_place(p, s, target);
}

/* The value the place lies in loses what the store releases. */
static void note_loss(Plan *p, const Store *s)
{
    if (s->field != NULL) {
        if (s->adds || !s->field->releases_storage) return;
        p->stores_over = p->bindings[p->objects].loses = true;
        return;
    }
    if (s->place_value == NONE) p->bindings[s->place].loses = true;
    else if (!s->adds) p->values[s->place_value].loses = true;
    if (!s->adds) note_moment(p, s->place_value, s->place, true, true);
}

/* `ArrayPush(xs, e)` puts a part into a new place, `ArraySet(xs, i, e)` into
 * one that has its value released, and `ArrayPop` releases what it takes
 * out. `ArrayDropOwnedStrings(xs)` releases the texts with the Array and
 * leaves an empty one. */
static bool open_change(Plan *p, Store *s, const ASTNode *call)
{
    MIRArrayChange change = mir_value_array_change(call);
    const ASTNode *array = change != MIR_ARRAY_KEPT ? ast_call_argument(call, 0) : NULL;
    MIRSourceLocalTypeScratch scratch = {0};
    const char *type = array == NULL ? NULL : mir_storage_type_name(p->r->program,
        mir_source_local_expr_type_name(p->r->program, p->r, &scratch, (ASTNode *)array));
    const char *element = mir_storage_element(p->r->program, type);
    MIRStorageKind kind = mir_storage_kind(p->r->program, element);
    s->source = change == MIR_ARRAY_PUSH ? ast_call_argument(call, 1)
        : change == MIR_ARRAY_SET ? ast_call_argument(call, 2) : NULL;
    if (kind == MIR_STORAGE_VIEW && change != MIR_ARRAY_DROP && mir_value_place_is_quiet(p->r, array)) {
        keep_part(p, array, s->source);
        p->changing = call;
        return false;
    }
    if (kind != MIR_STORAGE_OWNED ||
        !mir_value_place_is_quiet(p->r, array) || !open_place(p, s, array)) return false;
    s->type = element;
    s->adds = change == MIR_ARRAY_PUSH;
    p->changing = call;
    if (change != MIR_ARRAY_DROP) return true;
    note_loss(p, s);
    return false;
}

/* The expression a new or replaced value takes, a part of one takes, or a
 * return hands out. */
static void open_store(Plan *p, const MIRInstruction *inst, ASTNode *const roots[2], size_t block)
{
    Store s = {.inst = inst, .block = block, .value = NONE, .place = NONE, .place_value = NONE,
        .from = NONE, .param = NONE, .source = roots[0]};
    bool alias = false;
    if (inst->kind == MIR_INST_RETURN) {
        s.type = p->r->return_type_name;
    } else if (inst->kind == MIR_INST_ASSIGN) {
        size_t target = binding_named(p, roots[0]);
        bool sets = inst->ast != NULL && inst->ast->type == AST_ASSIGNMENT &&
            ast_assignment_operation(inst->ast) == AST_ASSIGN_SET;
        s.source = roots[1];
        if (target != NONE) {
            s.value = touched_value(p, target);
            if (s.value == NONE || !sets) return;
            s.type = p->bindings[target].type_name;
            s.in_place = p->bindings[target].replaced = true;
            note_moment(p, s.value, target, true, true);
            lend(p, roots[0], MIR_VALUE_USE_SCALAR, NONE);
        } else if (sets && p->objects != NONE && root_binding(p, roots[0]) == p->objects &&
                   mir_object_of(p->r, roots[0]) != NULL && mir_value_object_is_new(p->r, roots[1])) {
            /* Another object in the place of one, which ends here. */
            lend(p, roots[0], MIR_VALUE_USE_SCALAR, NONE);
            s.source = NULL;
            s.place = p->objects;
            s.whole = mir_object_of(p->r, roots[0]);
            s.type = s.whole->name;
            if (!mir_object_releases(p->r->program, s.whole)) return;
            p->stores_over = p->bindings[p->objects].loses = true;
            if (!grow((void **)&p->stores, p->store_count, &p->store_capacity, sizeof(*p->stores))) p->failed = true;
            else p->stores[p->store_count++] = s;
            return;
        } else if (roots[0] != NULL && roots[0]->type == AST_IDENTIFIER) {
            mir_value_read_bare(p, roots[0]);
            return;
        } else if (!sets || !open_part(p, &s, roots[0])) {
            /* A number in the record, or a place nobody follows. */
            MIRStorageKind kind = part_kind(p, roots[0]);
            if (root_binding(p, roots[0]) != NONE && kind == MIR_STORAGE_NONE)
                lend(p, roots[0], MIR_VALUE_USE_HOLD, NONE);
            if (sets && kind == MIR_STORAGE_VIEW) keep_part(p, roots[0], roots[1]);
            return;
        } else {
            lend(p, roots[0], MIR_VALUE_USE_HOLD, NONE);
            note_loss(p, &s);
        }
    } else if (inst->kind == MIR_INST_STMT) {
        if (!open_change(p, &s, roots[0])) return;
        note_loss(p, &s);
    } else if (inst->kind == MIR_INST_DEF) {
        s.value = value_of(p, inst->result_name);
        if (s.value == NONE) {
            const ASTNode *target = inst->ast != NULL && inst->ast->type == AST_ASSIGNMENT
                ? ast_assignment_target(inst->ast) : NULL;
            if (target != NULL && target->type == AST_IDENTIFIER) mir_value_read_bare(p, target);
            return;
        }
        const Binding *b = &p->bindings[p->values[s.value].binding];
        if (b->is_object) {
            const MIRDeclHeader *object = mir_object_declaration(p->r->program, b->type_name);
            bool slices = object != NULL && mir_object_keeps_slices(p->r->program, object);
            p->values[s.value].unknown |= roots[1] != NULL || object == NULL ||
                !(slices || mir_object_releases(p->r->program, object)) || !mir_value_object_is_new(p->r, roots[0]);
            if (slices) keep_slices(p, s.value, roots[0], MIR_VALUE_USE_UNKNOWN);
            s.type = b->type_name;
            s.born = true;
            if (!grow((void **)&p->stores, p->store_count, &p->store_capacity, sizeof(*p->stores))) p->failed = true;
            else p->stores[p->store_count++] = s;
            return;
        }
        if (b->is_slice) {
            keep_slices(p, s.value, roots[0], MIR_VALUE_USE_READ);
            return;
        }
        s.type = b->type_name;
        alias = inst->ast != NULL && inst->ast->type == AST_LET_DECL && ast_let_is_alias(inst->ast);
        if (roots[0] == NULL || roots[1] != NULL || !mir_storage_same_type(inst->abi_type_name, s.type)) {
            p->values[s.value].unknown = true;
            return;
        }
        if (b->is_view && alias) p->values[s.value].unknown = true;
    }
    size_t keeper = inst->kind == MIR_INST_RETURN ? MIR_VALUE_RESULT : s.value;
    bool slices = mir_storage_has_slices(p->r->program, s.type);
    if (slices && s.place != NONE)
        keeper = mir_value_keeper_at(p, inst->kind == MIR_INST_ASSIGN ? roots[0] : ast_call_argument(roots[0], 0));
    if (mir_storage_kind(p->r->program, s.type) == MIR_STORAGE_VIEW && s.source != NULL && !alias)
        keep_slices(p, keeper, s.source, MIR_VALUE_USE_READ);
    if (inst->kind == MIR_INST_RETURN && p->objects != NONE && mir_object_declaration(p->r->program, s.type) != NULL)
        keep_slices(p, keeper, s.source, MIR_VALUE_USE_UNKNOWN);
    if ((s.source == NULL && s.place == NONE) ||
        mir_storage_kind(p->r->program, s.type) != MIR_STORAGE_OWNED) return;
    if (!grow((void **)&p->stores, p->store_count, &p->store_capacity, sizeof(*p->stores))) {
        p->failed = true;
        return;
    }
    p->open = p->store_count;
    p->stores[p->store_count++] = s;
    if (s.source == NULL) return;
    MIRValueStay stay = slices && !alias ? MIR_VALUE_STAYS_SLICES : MIR_VALUE_STAYS_NOT;
    if (slices) p->keeper = keeper;
    const ASTNode *text = mir_value_text_source(p->r, s.source);
    MIRStorageCase made;
    if (s.place != NONE || mir_value_constructed(p->r, s.source, s.type, &made) ||
        mir_value_literal_part(p->r, s.source, s.type) != NULL) {
        p->stores[p->open].born = s.place == NONE;
        place_part(p, s.source, s.type, stay);
        return;
    }
    bool born = mir_value_is_born(p->r, text, s.type);
    if (inst->kind == MIR_INST_RETURN && !leads_into_name(p, text) && strcmp(s.type, "String") == 0)
        born |= (pgy_string_site(p->r->program->string_lifetime, ast_node_stable_id(s.source)) &
            PGY_STRING_HANDED_ON) != 0;
    p->stores[p->open].born = born;
    if (born || alias) {
        lend_staying(p, s.source, MIR_VALUE_USE_UNKNOWN, NONE, stay);
        return;
    }
    lend_staying(p, s.source, names_whole(p, s.source, s.type) ? MIR_VALUE_USE_TAKEN
        : binding_named(p, text) == NONE ? MIR_VALUE_USE_SEEN : MIR_VALUE_USE_UNKNOWN, NONE, stay);
}

/* What the source of the open store turned out to lead into. */
static void close_store(Plan *p)
{
    if (p->open == NONE) return;
    Store *s = &p->stores[p->open];
    uint64_t params = s->param != NONE ? UINT64_C(1) << p->bindings[s->param].param : 0;
    bool many = false;
    for (size_t k = p->sight_count; k-- > p->sights_before;) {
        const MIRValueSight *sight = &p->sights[k];
        if (sight->part != NONE || sight->store != p->open) continue;
        if (sight->param != NONE) {
            params |= UINT64_C(1) << p->bindings[sight->param].param;
            continue;
        }
        many |= s->from != NONE && s->from != sight->value;
        s->from = sight->value;
        s->within = true;
    }
    for (size_t k = p->made_count; k-- > 0 && p->made[k].inst == s->inst;)
        many |= p->made[k].store == p->open && p->made[k].part == NONE;
    /* What looks into two values, a value and a parameter, or a value that
     * ends here, looks like a view of none of them, so a name for it takes a
     * copy. */
    if (many || (s->from != NONE && params != 0)) {
        s->from = NONE;
        s->within = false;
        s->alias = s->value != NONE;
    }
    if (s->value != NONE) p->values[s->value].of_params |= params;
}

static void note_later_use(Plan *p, size_t v, const MIRInstruction *inst, size_t block)
{
    for (size_t k = p->store_count; k-- > 0 && p->stores[k].block == block;)
        if (p->stores[k].from == v && p->stores[k].inst != inst) p->stores[k].used_after = true;
    for (size_t k = p->part_count; k-- > 0 && p->stores[p->parts[k].store].block == block;)
        if (p->parts[k].from == v && p->stores[p->parts[k].store].inst != inst) p->parts[k].used_after = true;
}

static void settle(Plan *p, const MIRInstruction *inst, ASTNode *const roots[2], size_t block)
{
    for (size_t b = 0; b < p->binding_count; b++) {
        Binding *binding = &p->bindings[b];
        if (binding->named == 0 || b == p->objects) continue;
        if (binding->element != NONE) note_later_use(p, binding->element, inst, block);
        if (binding->dropped)
            note_moment(p, is_passed(p, b) ? NONE : touched_value(p, b), b, true, false);
        bool known = binding->named == binding->answered && !p->opaque &&
            !(binding->dropped && (binding->exposed || mir_value_drops_beside(p, roots, b)));
        /* Any other value of a parameter answers for itself, down to what it
         * may still have from the caller. */
        if (binding->param != NONE && (binding->in_out || is_passed(p, b) || touched_value(p, b) == NONE)) {
            /* What the routine drops is gone when the caller looks again. */
            binding->escapes |= !known || (binding->dropped && !binding->in_out);
            binding->loses |= binding->dropped;
            if (is_passed(p, b)) continue;
        }
        size_t v = touched_value(p, b);
        /* A name the instruction does not list as a use is read at a point
         * liveness knows nothing about. A defer is read by the returns. */
        bool defers = mir_instruction_source_is_defer_stmt(inst);
        known = known && (v != NONE || defers) && !(binding->replaced && binding->changed) &&
            !(defers && binding->element != NONE);
        binding->in_defer |= defers;
        for (size_t at = 0; at < p->value_count; at++) {
            Value *value = &p->values[at];
            if (value->binding != b || (v != NONE && v != at)) continue;
            value->unknown |= !known;
            value->changed |= binding->changed;
            value->shown |= binding->changed && binding->param != NONE;
            value->kept |= binding->kept;
            value->replaced |= binding->replaced;
            value->loses |= binding->dropped;
        }
    }
    for (size_t t = 0; t < p->touched_count; t++) {
        Value *value = &p->values[p->touched[t]];
        bool named = p->bindings[value->binding].named != 0;
        bool at_exit = inst->kind == MIR_INST_RETURN && p->bindings[value->binding].in_defer;
        bool goes_back = inst->kind == MIR_INST_RETURN && p->bindings[value->binding].in_out;
        if (!named && !at_exit && !goes_back && !reads_loop_source(inst) && !p->bindings[value->binding].is_object)
            value->unknown = true;
        note_later_use(p, p->touched[t], inst, block);
    }
    for (size_t b = 0; b < p->binding_count; b++) {
        Binding *binding = &p->bindings[b];
        binding->named = binding->answered = 0;
        binding->changed = binding->kept = binding->replaced = binding->dropped = binding->exposed = false;
    }
}

/* A loop over a collection takes the element at the top of its body, after
 * the edge that enters it, and a case what it gives names to. */
static void read_element(Plan *p, const MIRInstruction *loop, size_t block)
{
    const MIRBasicBlock *from = &p->r->blocks[block];
    size_t body = from->has_succ_true ? from->succ_true : NONE, over = binding_named(p, loop->expr0);
    if (tests_a_case(loop) && mir_routine_match_binding_type_fact(p->r, loop->source_stable_id, 0) == NULL) return;
    bool followed = mir_value_loop_is_followed(p, loop) && body < p->r->block_count &&
        p->r->blocks[body].predecessor_count == 1;
    if (!followed && over != NONE && p->bindings[over].param != NONE) p->bindings[over].escapes = true;
    /* A name that a loop or a case gave is not among the uses. */
    size_t outer = over != NONE ? p->bindings[over].element : NONE;
    for (size_t t = 0; t < p->touched_count + (outer != NONE); t++) {
        size_t v = t < p->touched_count ? p->touched[t] : outer;
        if (!followed) {
            p->values[v].unknown = true;
            continue;
        }
        *state_at(p, block, v) |= LIVE_OUT;
        *state_at(p, body, v) |= LIVE_IN;
    }
}

/* What the inout parameters hold at a return goes back to the caller. A
 * return lists one version of a parameter once, whether or not its expression
 * reads the parameter too. */
static void hand_back(Plan *p, const MIRInstruction *inst, size_t block)
{
    for (size_t u = 0; u < inst->use_count; u++) {
        size_t v = value_of(p, inst->uses[u]);
        if (v == NONE || !p->bindings[p->values[v].binding].in_out || p->bindings[p->values[v].binding].is_object) continue;
        *state_at(p, block, v) |= HANDED_ON;
        mir_value_note_spot(p, v, NULL, true);
        p->values[v].given_back = true;
        p->keeper = MIR_VALUE_INOUT;
        if (mir_storage_has_slices(p->r->program, p->bindings[p->values[v].binding].type_name))
            mir_value_add_look(p, v, NONE, false);
    }
}

static bool read_instruction(Plan *p, const MIRInstruction *inst, size_t block)
{
    ASTNode *roots[2] = {NULL, NULL};
    size_t made = p->made_count;
    p->sights_before = p->sight_count;
    p->sliced_before = p->sliced_count;
    p->looks_before = p->look_count;
    p->touched_count = p->lent_count = p->drop_count = 0;
    p->opaque = false;
    p->keeps = mir_value_keeps_values(inst);
    p->keeper = NONE;
    p->keeper_object = 0;
    p->changing = p->chain = p->below = p->method = NULL;
    p->reading = inst;
    p->reading_block = block;
    p->call_count = 0;
    p->order = (size_t)(inst - p->r->blocks[block].instructions);
    p->open = NONE;
    for (size_t u = 0; u < inst->use_count; u++) {
        size_t v = value_of(p, inst->uses[u]);
        bool seen = v == NONE;
        for (size_t t = 0; t < p->touched_count && !seen; t++) seen = p->touched[t] == v;
        if (!seen) p->touched[p->touched_count++] = v;
    }
    if (mir_instruction_source_is_defer_stmt(inst)) roots[0] = mir_defer_part_statement(inst);
    else if (!mir_instruction_executable_roots(p->r, inst, roots, NULL, NULL)) p->opaque = true;
    else open_store(p, inst, roots, block);
    /* A statement drops its value, and a loop reads what it goes over. */
    if (inst->kind == MIR_INST_STMT || reads_loop_source(inst) || tests_a_case(inst))
        for (size_t e = 0; e < 2; e++) lend(p, roots[e], MIR_VALUE_USE_READ, NONE);
    for (size_t e = 0; e < 2; e++)
        if (roots[e] != NULL) ast_visit_nodes(roots[e], visit, p);
    if (p->opaque) p->made_count = made;
    for (size_t k = p->store_count; p->opaque && k-- > 0 && p->stores[k].inst == inst;)
        p->stores[k].given_param = NONE;
    close_store(p);
    if (p->objects != NONE) mir_value_settle_objects(p, inst, roots);
    settle(p, inst, roots, block);
    if (inst->kind == MIR_INST_RETURN) hand_back(p, inst, block);
    if (tests_a_case(inst) || (inst->kind == MIR_INST_BRANCH && inst->branch_shape == MIR_BRANCH_FOR_IN))
        read_element(p, inst, block);
    return !p->failed;
}

/* A join takes over what reaches it on each edge. A value that is still
 * read after the join, or that two joins take, has two holders. */
static void read_joins(Plan *p, size_t b)
{
    const MIRBasicBlock *block = &p->r->blocks[b];
    for (size_t i = 0; i < block->instruction_count; i++) {
        const MIRInstruction *inst = &block->instructions[i];
        size_t result = inst->kind == MIR_INST_PHI ? value_of(p, inst->result_name) : NONE;
        if (inst->kind != MIR_INST_PHI) continue;
        for (size_t k = 0; k < inst->phi_incoming_count; k++) {
            size_t v = value_of(p, inst->phi_incomings[k].value_name);
            if (v == NONE || result == NONE || (p->values[v].entry && p->values[v].binding != p->values[result].binding)) {
                if (v != NONE) p->values[v].unknown = true;
                if (result != NONE) p->values[result].unknown = true;
                continue;
            }
            p->values[result].joined = p->values[v].joined = true;
            p->values[group_of(p, result)].group = group_of(p, v);
            if (*state_at(p, b, v) & LIVE_IN) p->values[v].unknown = true;
            for (size_t other = 0; other < i; other++) {
                const MIRInstruction *phi = &block->instructions[other];
                for (size_t o = 0; phi->kind == MIR_INST_PHI && o < phi->phi_incoming_count; o++)
                    if (phi->phi_incomings[o].predecessor_block == inst->phi_incomings[k].predecessor_block &&
                        strcmp(phi->phi_incomings[o].value_name, p->values[v].name) == 0)
                        p->values[v].unknown = true;
            }
        }
    }
}

/* What no instruction lists lives to its last read: the element of a loop
 * from the top of the body, and a parameter from the start. */
static void spread_unlisted(Plan *p)
{
    const MIRRoutine *r = p->r;
    for (size_t k = 0; k < p->moment_count; k++) {
        const MIRValueMoment *m = &p->moments[k];
        if (!m->loses && !m->early && m->block != p->values[m->value].block) *state_at(p, m->block, m->value) |= LIVE_IN;
    }
    for (bool grew = true; grew;) {
        grew = false;
        for (size_t v = 0; v < p->value_count; v++)
            for (size_t b = 0; p->values[v].unlisted && b < r->block_count; b++) {
                const MIRBasicBlock *block = &r->blocks[b];
                bool out = (block->has_succ_true && (*state_at(p, block->succ_true, v) & LIVE_IN)) ||
                    (block->has_succ_false && (*state_at(p, block->succ_false, v) & LIVE_IN));
                uint8_t *at = state_at(p, b, v), now = *at;
                if (out) now |= b == p->values[v].block ? LIVE_OUT : LIVE_IN | LIVE_OUT;
                grew |= now != *at;
                *at = now;
            }
    }
}

/* What the parameters hold at first. It is the caller's, until the routine
 * releases what the same name holds later: then it takes a copy. */
static bool store_entries(Plan *p)
{
    p->entry.kind = MIR_INST_PHI;
    p->reading_block = p->r->entry_block;
    for (size_t v = 0; v < p->value_count; v++) {
        const Binding *b = &p->bindings[p->values[v].binding];
        if (!p->values[v].entry) continue;
        bool own = b->in_out || ((p->r->params_taken >> b->param) & 1);
        if (mir_storage_has_slices(p->r->program, b->type_name) && !b->is_view) {
            p->keeper = v;
            p->values[v].keeps = true;
            mir_value_add_look(p, NONE, p->values[v].binding, false);
        }
        if (!grow((void **)&p->stores, p->store_count, &p->store_capacity, sizeof(*p->stores))) return false;
        p->stores[p->store_count++] = (Store){.inst = &p->entry, .block = p->r->entry_block, .type = b->type_name,
            .value = v, .place = NONE, .place_value = NONE, .from = NONE, .born = own,
            .param = own ? NONE : p->values[v].binding};
    }
    return true;
}

bool mir_value_plan_read(Plan *p, const MIRRoutine *r)
{
    if (!mir_value_plan_collect(p) || !store_entries(p)) return false;
    for (size_t b = 0; b < r->block_count; b++) {
        const MIRBasicBlock *block = &r->blocks[b];
        if (!block->is_reachable) continue;
        for (size_t i = 0; i < block->instruction_count; i++)
            if (block->instructions[i].kind != MIR_INST_PHI &&
                !mir_value_release_planned(&block->instructions[i]) &&
                !read_instruction(p, &block->instructions[i], b)) return false;
        read_joins(p, b);
    }
    spread_unlisted(p);
    return true;
}
