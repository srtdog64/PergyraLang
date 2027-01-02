/* Reads the expressions of an instruction for the release plan.
 *
 * An expression is read from its top. A node says what happens to the
 * storage its children lead to, so `r.name` in a comparison reads the record
 * r, `let n = r.name` looks into it, and `r.level` takes a number out of it.
 * A name no parent answers for may be kept by anybody. */

#include "mir_value_release_internal.h"

#include <stdlib.h>
#include <string.h>

#include "mir_branch_source_facts.h"
#include "mir_call_fact.h"
#include "mir_decl_headers.h"
#include "mir_source_local_expr_types.h"

#define NONE MIR_VALUE_NONE
typedef MIRValuePlan Plan;
typedef MIRValueBinding Binding;
typedef MIRValueLent Lent;
#define binding_named mir_value_binding_named
#define grow mir_value_grow
#define touched_value mir_value_touched
#define is_passed mir_value_is_passed
#define lend mir_value_lend
#define lend_staying mir_value_lend_staying
#define note_moment mir_value_note_moment
#define root_binding mir_value_root_binding
#define part_kind mir_value_part_kind
#define visit mir_value_visit
#define add_sight mir_value_add_sight
#define keeps_values mir_value_keeps_values
#define add_made mir_value_add_made
#define names_within mir_value_names_within

/* Settle what happens to the storage `node` leads to. */
void lend(Plan *p, const ASTNode *node, MIRValueUse use, size_t part)
{
    lend_staying(p, node, use, part, MIR_VALUE_STAYS_NOT);
}

/* The same, where slices of it stay with the keeper. That is known even when
 * the use is not. */
void lend_staying(Plan *p, const ASTNode *node, MIRValueUse use, size_t part, MIRValueStay stay)
{
    if (node == NULL || (use == MIR_VALUE_USE_UNKNOWN && stay == MIR_VALUE_STAYS_NOT)) return;
    if (!grow((void **)&p->lent, p->lent_count, &p->lent_capacity, sizeof(*p->lent))) {
        p->failed = true;
        return;
    }
    p->lent[p->lent_count++] = (Lent){.node = node, .use = use, .part = part, .stay = stay, .keeper = p->keeper};
}

/* A text operand. Whoever reads it releases it when it was made for that. */
static void lend_text(Plan *p, const ASTNode *node, MIRValueUse use, size_t part, bool freed)
{
    size_t at = p->lent_count;
    lend(p, node, use, part);
    if (p->lent_count > at) p->lent[at].freed = freed;
}

/* The call changes what `node` names, and its result leads there. */
static void lend_led(Plan *p, const ASTNode *node, size_t part, MIRValueStay stay)
{
    size_t at = p->lent_count;
    lend_staying(p, node, MIR_VALUE_USE_HOLD, part, stay);
    if (p->lent_count > at) p->lent[at].led = true;
}

static Lent take(Plan *p, const ASTNode *node)
{
    for (size_t k = p->lent_count; k-- > 0;) {
        if (p->lent[k].node != node) continue;
        Lent found = p->lent[k];
        p->lent[k] = p->lent[--p->lent_count];
        return found;
    }
    return (Lent){.node = node, .use = MIR_VALUE_USE_UNKNOWN, .part = NONE, .keeper = NONE};
}

/* The store that waits for what `part` takes, or the open one. The fields of
 * a new object are stores of their own, and none of them is the open one. */
static size_t store_for(const Plan *p, size_t part)
{
    return part != NONE ? p->parts[part].store : p->open;
}

void add_sight(Plan *p, size_t part, size_t value, size_t param, MIRValueReach reach)
{
    size_t store = store_for(p, part);
    if (part != NONE) p->parts[part].held = true;
    if (store == NONE ||
        !grow((void **)&p->sights, p->sight_count, &p->sight_capacity, sizeof(*p->sights))) {
        p->failed = true;
        return;
    }
    p->sights[p->sight_count++] = (MIRValueSight){store, part, value, param, reach, false};
}

/* A store releases what it replaces after everything in its instruction is
 * read. A call releases somewhere in between. */
void note_moment(Plan *p, size_t value, size_t param, bool loses, bool after)
{
    if (!grow((void **)&p->moments, p->moment_count, &p->moment_capacity, sizeof(*p->moments))) {
        p->failed = true;
        return;
    }
    p->moments[p->moment_count++] = (MIRValueMoment){.value = value, .param = param,
        .block = p->reading_block, .order = p->order * 2 + after, .loses = loses,
        .early = !loses && p->values[value].taken_by == p->reading};
}

bool mir_value_names_slice(const Plan *p, const ASTNode *node)
{
    MIRSourceLocalTypeScratch scratch = {0};
    size_t b = binding_named(p, node);
    if (b != NONE && b != p->objects) return p->bindings[b].is_slice;
    return mir_value_is_slice(mir_source_local_expr_type_name(p->r->program, p->r, &scratch, (ASTNode *)node));
}

static void read_name(Plan *p, const ASTNode *node, const Lent *how)
{
    size_t b = binding_named(p, node);
    if (b == NONE) {
        mir_value_read_bare(p, node);
        return;
    }
    if (b == p->objects) {
        mir_value_read_object(p, node, how->led ? MIR_VALUE_USE_SEEN : how->use, how->part, how->stay);
        return;
    }
    Binding *binding = &p->bindings[b];
    bool passed = is_passed(p, b);
    size_t v = passed ? NONE : touched_value(p, b);
    binding->named++;
    mir_value_note_spot(p, v, node, how->use == MIR_VALUE_USE_HOLD);
    if (how->stay != MIR_VALUE_STAYS_NOT) {
        if (how->stay == MIR_VALUE_STAYS_ASTRAY || p->keeper == NONE) return;
        if (v != NONE || passed)
            mir_value_add_look(p, v, passed ? b : NONE, how->stay == MIR_VALUE_STAYS_WHOLE && !binding->is_slice);
    }
    if (binding->element != NONE) note_moment(p, v, NONE, false, false);
    switch (how->use) {
    case MIR_VALUE_USE_SCALAR: case MIR_VALUE_USE_READ: break;
    case MIR_VALUE_USE_HOLD:
        if (passed && !binding->in_out) return;
        if (how->led) {
            if ((p->open == NONE && how->part == NONE) || (v == NONE && !passed)) return;
            add_sight(p, how->part, v, passed ? b : NONE, (MIRValueReach){0});
        }
        binding->changed = true;
        break;
    case MIR_VALUE_USE_KEPT: binding->kept = true; break;
    case MIR_VALUE_USE_SEEN:
        if ((p->open == NONE && how->part == NONE) || (v == NONE && !passed)) return;
        add_sight(p, how->part, v, passed ? b : NONE, (MIRValueReach){0});
        break;
    case MIR_VALUE_USE_TAKEN:
        if ((p->open == NONE && how->part == NONE) || (v == NONE && !passed)) return;
        if (passed && how->part != NONE) add_sight(p, how->part, NONE, b, (MIRValueReach){0});
        else if (passed) p->stores[p->open].param = b;
        else if (how->part != NONE) p->parts[how->part].from = v;
        else p->stores[p->open].from = v;
        break;
    default: return;
    }
    binding->answered++;
}

/* The binding at the bottom of `a.b.c` and `a.b[i]`. */
size_t root_binding(const Plan *p, const ASTNode *node)
{
    while (node != NULL && (node->type == AST_MEMBER_ACCESS || node->type == AST_ARRAY_ACCESS))
        node = node->type == AST_MEMBER_ACCESS ? ast_member_object(node) : ast_array_access_array(node);
    return binding_named(p, node);
}

/* Whether `a.b[i]` leads into what a call hands out, or `??` chooses. */
static bool starts_at_call(const ASTNode *node)
{
    while (node->type == AST_MEMBER_ACCESS || node->type == AST_ARRAY_ACCESS)
        node = node->type == AST_MEMBER_ACCESS ? ast_member_object(node) : ast_array_access_array(node);
    return node->type == AST_CALL || mir_value_opens(node) != 0;
}

MIRStorageKind part_kind(const Plan *p, const ASTNode *node)
{
    if (pgy_string_site(p->r->program->string_lifetime, ast_node_stable_id(node)) & PGY_STRING_SCALAR)
        return MIR_STORAGE_NONE;
    if (root_binding(p, node) == NONE && !starts_at_call(node)) return MIR_STORAGE_OPEN;
    MIRSourceLocalTypeScratch scratch = {0};
    return mir_storage_kind(p->r->program,
        mir_source_local_expr_type_name(p->r->program, p->r, &scratch, (ASTNode *)node));
}

static void find_worker(ASTNode *node, void *context)
{
    if (node->type == AST_PARALLEL_BLOCK) *(bool *)context = true;
}

/* The instruction can keep a value until it ends. What runs in a worker is
 * emitted as a function of its own, which reaches no slot of this routine. */
bool keeps_values(const MIRInstruction *inst)
{
    bool keeps = inst->kind == MIR_INST_DEF || inst->kind == MIR_INST_ASSIGN || inst->kind == MIR_INST_RETURN ||
        (inst->kind == MIR_INST_STMT && !mir_instruction_source_is_defer_stmt(inst)) ||
        (inst->kind == MIR_INST_BRANCH && inst->branch_shape == MIR_BRANCH_EXPR);
    bool worker = false;
    if (keeps && inst->expr0 != NULL) ast_visit_nodes(inst->expr0, find_worker, &worker);
    if (keeps && !worker && inst->expr1 != NULL) ast_visit_nodes(inst->expr1, find_worker, &worker);
    return keeps && !worker;
}

void add_made(Plan *p, MIRValueMade made)
{
    if (!grow((void **)&p->made, p->made_count, &p->made_capacity, sizeof(*p->made))) p->failed = true;
    else p->made[p->made_count++] = made;
}

typedef struct
{
    const Plan *p;
    size_t binding, count;
} NameCount;

static void count_name(ASTNode *node, void *context)
{
    NameCount *n = context;
    n->count += binding_named(n->p, node) == n->binding;
}

size_t names_within(const Plan *p, const ASTNode *node, size_t binding)
{
    NameCount n = {.p = p, .binding = binding};
    ast_visit_nodes((ASTNode *)node, count_name, &n);
    return n.count;
}

typedef struct
{
    const Plan *p;
    ASTNode *const *roots;
    size_t binding;
    const ASTNode *call, *name;
    bool returned, over, open;
} Beside;

/* The name lies in something that is complete, and leads nowhere, before
 * the call starts. */
static void find_end(ASTNode *node, void *context)
{
    Beside *o = context;
    if (o->over || !mir_value_lies_within(node, o->name) || mir_value_lies_within(node, o->call)) return;
    MIRSourceLocalTypeScratch scratch = {0};
    const char *type = mir_source_local_expr_type_name(o->p->r->program, o->p->r, &scratch, node);
    o->over = type != NULL && (mir_storage_kind(o->p->r->program, type) == MIR_STORAGE_NONE ||
        mir_value_is_born(o->p->r, node, type));
}

static void find_open(ASTNode *node, void *context)
{
    Beside *o = context;
    /* Nodes come in the order they are evaluated in, so a name that comes
     * after the call reads what the call left. */
    o->returned |= node == o->call;
    if (o->open || o->returned || binding_named(o->p, node) != o->binding) return;
    o->name = node;
    o->over = false;
    for (size_t e = 0; e < 2; e++)
        if (o->roots[e] != NULL) ast_visit_nodes(o->roots[e], find_end, o);
    o->open = !o->over;
}

bool mir_value_drops_beside(const Plan *p, ASTNode *const roots[2], size_t binding)
{
    Beside o = {.p = p, .roots = roots, .binding = binding};
    for (size_t k = 0; k < p->drop_count && !o.open; k++) {
        if (p->drops[k].binding != binding) continue;
        o.call = p->drops[k].call;
        o.returned = false;
        /* A slice that stays somewhere is not over with its expression. */
        if (p->look_count > p->looks_before && p->bindings[binding].named > names_within(p, o.call, binding)) return true;
        for (size_t e = 0; e < 2; e++)
            if (roots[e] != NULL) ast_visit_nodes(roots[e], find_open, &o);
    }
    return o.open;
}

/* The call stores into the record `b`. Another argument that looks into the
 * same record gets a copy, which ends with the instruction. */
static void part_from(Plan *p, const ASTNode *call, const MIRRoutine *callee, size_t stored, size_t b,
                      uint64_t *copied)
{
    Binding *binding = &p->bindings[b];
    binding->dropped = true;
    if (!grow((void **)&p->drops, p->drop_count, &p->drop_capacity, sizeof(*p->drops))) {
        p->failed = true;
        return;
    }
    p->drops[p->drop_count++] = (MIRValueDrop){b, call};
    for (size_t i = 0; i < callee->param_count; i++) {
        const ASTNode *argument = mir_value_call_actual(callee, call, i);
        if (i == stored || argument == NULL || names_within(p, argument, b) == 0 ||
            (i < 64 && ((callee->params_taken >> i) & 1))) continue;
        const char *type = mir_storage_type_name(p->r->program, mir_value_param_type(callee, i));
        if (mir_storage_kind(p->r->program, mir_value_param_type(callee, i)) == MIR_STORAGE_NONE ||
            (type != NULL && mir_value_is_born(p->r, argument, type))) continue;
        if (type == NULL || i >= 64 || !p->keeps ||
            callee->param_abi_facts[i].carriage == MIR_PARAM_CARRIAGE_VALUE_RESULT) {
            binding->exposed = true;
            continue;
        }
        if (!((*copied >> i) & 1))
            add_made(p, (MIRValueMade){p->reading, argument, type, NONE, NONE, true, false, NULL});
        *copied |= UINT64_C(1) << i;
    }
}

/* The result of the call leads into the copy of an argument, which ends with
 * the instruction. Only what takes a copy of its own may look there. */
static void hand_copy_on(Plan *p, const ASTNode *call, const ASTNode *argument, const Lent *how)
{
    if (how->use != MIR_VALUE_USE_SEEN || store_for(p, how->part) == NONE) {
        mir_value_leave_whole(p, call, argument);
        return;
    }
    for (size_t k = p->made_count; k-- > 0 && p->made[k].inst == p->reading;) {
        MIRValueMade *made = &p->made[k];
        if (made->node != argument || !made->copied) continue;
        made->store = store_for(p, how->part);
        made->part = how->part;
        made->call = call;
    }
}

/* A callee that stores into the record releases what it stores over when
 * every caller owns the place. The arguments that take a copy are returned. */
static uint64_t pass_records(Plan *p, const ASTNode *call)
{
    const MIRRoutine *callee = mir_direct_callee(p->r, call);
    uint64_t copied = 0;
    for (size_t i = 0; callee != NULL && callee->params_lose != 0 && i < callee->param_count && i < 64; i++) {
        if (!((callee->params_lose >> i) & 1)) continue;
        if (!grow((void **)&p->passed, p->passed_count, &p->passed_capacity, sizeof(*p->passed))) {
            p->failed = true;
            return copied;
        }
        size_t b = binding_named(p, mir_value_call_actual(callee, call, i));
        bool passed = b != NONE && is_passed(p, b);
        p->passed[p->passed_count++] = (MIRValuePassed){callee, i,
            passed || b == NONE ? NONE : touched_value(p, b), passed ? b : NONE, call};
        if (b != NONE) part_from(p, call, callee, i, b, &copied);
    }
    return copied;
}

/* An Array that is changed where no store says what happens to its
 * elements. */
static bool changes_parts(const Plan *p, const ASTNode *node)
{
    MIRSourceLocalTypeScratch scratch = {0};
    return node != p->changing && mir_value_array_change(node) != MIR_ARRAY_KEPT &&
        mir_storage_kind(p->r->program, mir_storage_element(p->r->program,
            mir_source_local_expr_type_name(p->r->program, p->r, &scratch, ast_call_argument(node, 0)))) !=
            MIR_STORAGE_NONE;
}

/* The object a method runs on. The result may lead into it. */
static void read_receiver(Plan *p, const ASTNode *node, const MIRRoutine *callee, const Lent *how, uint64_t copied)
{
    const ASTNode *object = mir_value_call_actual(callee, node, 0);
    MIRValueUse use = mir_value_receiver_use(p->r, node);
    if (object != NULL && p->objects != NONE && mir_object_declaration(p->r->program, callee->owner_name) != NULL) return;
    if (object == NULL) {
        /* The method is called on the object the routine itself runs on. */
        for (size_t b = 0; b < p->binding_count; b++)
            if (p->bindings[b].param == 0) p->bindings[b].escapes = true;
        return;
    }
    bool reads = how->use == MIR_VALUE_USE_READ || how->use == MIR_VALUE_USE_SCALAR;
    bool keeps = (callee->result_keeps.any & 1) != 0;
    MIRValueStay stay = mir_value_argument_stays(p, node, 0, how);
    bool stays = stay != MIR_VALUE_STAYS_NOT;
    if ((copied & 1) && !reads && (mir_value_call_sees(p->r, node) & 1)) hand_copy_on(p, node, object, how);
    if ((copied & 1) && (stays || (keeps && !reads))) mir_value_leave_whole(p, node, object);
    bool led = !(copied & 1) && !reads && use == MIR_VALUE_USE_HOLD && (mir_value_call_sees(p->r, node) & 1);
    if (led && how->use == MIR_VALUE_USE_SEEN) {
        lend_led(p, ast_call_callee(node), how->part, stay);
        return;
    }
    if (led) use = MIR_VALUE_USE_UNKNOWN;
    if (copied & 1) use = MIR_VALUE_USE_READ;
    else if (!reads && (keeps || (use == MIR_VALUE_USE_READ && (mir_value_call_sees(p->r, node) & 1))))
        use = how->use == MIR_VALUE_USE_SEEN ? MIR_VALUE_USE_SEEN : stays ? use : MIR_VALUE_USE_UNKNOWN;
    lend_staying(p, ast_call_callee(node), use, use == MIR_VALUE_USE_SEEN ? how->part : NONE, stay);
}

/* What is under the tag lies in the operand. */
static void read_opened(Plan *p, const ASTNode *node, const Lent *how)
{
    MIRSourceLocalTypeScratch scratch = {0};
    bool number = mir_storage_kind(p->r->program,
        mir_source_local_expr_type_name(p->r->program, p->r, &scratch, (ASTNode *)node)) == MIR_STORAGE_NONE;
    for (size_t i = mir_value_opens(node); i-- > 0;)
        lend(p, mir_value_opened(node, i), number ? MIR_VALUE_USE_READ : how->use, how->part);
}

/* The callee takes the argument over. */
static bool give(Plan *p, const ASTNode *call, const MIRRoutine *callee, const ASTNode *argument, size_t param)
{
    size_t open = p->open;
    if (callee == NULL || param >= 64 || !((callee->params_taken >> param) & 1) || !p->keeps) return false;
    if (!grow((void **)&p->stores, p->store_count, &p->store_capacity, sizeof(*p->stores))) {
        p->failed = true;
        return false;
    }
    p->open = p->store_count;
    p->stores[p->store_count++] = (MIRValueStore){.inst = p->reading, .block = p->reading_block, .source = argument,
        .type = mir_storage_type_name(p->r->program, mir_value_param_type(callee, param)), .value = NONE,
        .place = NONE, .place_value = NONE, .from = NONE, .param = NONE, .given = call, .given_param = param};
    mir_value_place_part(p, argument, p->stores[p->open].type, MIR_VALUE_STAYS_NOT);
    p->open = open;
    return true;
}

static void read_call(Plan *p, const ASTNode *node, const Lent *how)
{
    size_t arity = ast_call_arg_count(node);
    const PgyStringLifetime *facts = p->r->program->string_lifetime;
    uint64_t copied = pass_records(p, node) | mir_value_lose_objects(p, node);
    bool stays = how->stay != MIR_VALUE_STAYS_NOT;
    if (mir_value_read_object_call(p, node, how) ||
        how->use == MIR_VALUE_USE_PLACED) return;
    if (mir_value_text_source(p->r, node) != node) {
        lend_text(p, ast_call_argument(node, 0), how->use, how->part, how->freed);
        return;
    }
    if (mir_value_opens(node) != 0) {
        read_opened(p, node, how);
        return;
    }
    bool reads = how->use == MIR_VALUE_USE_READ || how->use == MIR_VALUE_USE_SCALAR;
    bool seen = how->use == MIR_VALUE_USE_SEEN;
    const ASTNode *whole = mir_value_slice_source(node);
    if (whole != NULL) {
        MIRValueStay stay = !stays ? MIR_VALUE_STAYS_NOT : how->stay == MIR_VALUE_STAYS_ASTRAY ? how->stay
            : mir_value_names_slice(p, whole) ? MIR_VALUE_STAYS_SLICES : MIR_VALUE_STAYS_WHOLE;
        if (root_binding(p, whole) == p->objects) whole = ast_call_callee(node);
        if (reads || seen || stays) lend_staying(p, whole, reads || seen ? how->use : MIR_VALUE_USE_READ, how->part, stay);
        return;
    }
    /* The object of a method call carries no type of its own, and its callee
     * names the record. */
    const char *record = ast_call_semantic_value_type_name(node);
    if (record == NULL) record = ast_identifier_name(ast_call_callee(node));
    MIRStorageCase made;
    if (mir_value_constructed(p->r, node, record, &made)) {
        for (size_t i = arity; (reads || seen || stays) && i-- > 0;)
            lend_staying(p, ast_call_argument(node, i), seen ? how->use : MIR_VALUE_USE_READ, how->part,
                mir_storage_has_slices(p->r->program, mir_value_argument_part(&made, node, i)) ? how->stay : MIR_VALUE_STAYS_NOT);
        return;
    }
    const MIRRoutine *callee = mir_direct_callee(p->r, node);
    size_t first = callee != NULL ? mir_value_receivers(callee) : 0;
    mir_value_note_call(p, node, callee);
    uint64_t sees = 0, keeps = callee != NULL ? callee->result_keeps.any : 0;
    bool asked = false;
    /* A copy looks where the value it was made from looks. */
    if (stays && callee == NULL) {
        if (mir_value_is_clone(node)) lend_staying(p, ast_call_argument(node, 0), MIR_VALUE_USE_READ, NONE, how->stay);
        return;
    }
    if (first != 0) read_receiver(p, node, callee, how, copied);
    for (size_t i = arity; i-- > 0;) {
        const ASTNode *argument = ast_call_argument(node, i);
        const ASTNode *source = mir_value_text_source(p->r, argument);
        if (source == NULL || give(p, node, callee, argument, i + first)) continue;
        bool kept = i + first < 64 && ((keeps >> (i + first)) & 1);
        MIRValueStay stay = callee != NULL ? mir_value_argument_stays(p, node, i + first, how) : MIR_VALUE_STAYS_NOT;
        if (i + first < 64 && ((copied >> (i + first)) & 1)) {
            if (!reads && ((mir_value_call_sees(p->r, node) >> (i + first)) & 1)) hand_copy_on(p, node, argument, how);
            if (stay != MIR_VALUE_STAYS_NOT || (kept && !reads)) mir_value_leave_whole(p, node, argument);
            lend_staying(p, argument, MIR_VALUE_USE_READ, NONE, stay);
            continue;
        }
        unsigned site = pgy_string_site(facts, ast_node_stable_id(source));
        size_t b = root_binding(p, source);
        if (source->type != AST_IDENTIFIER && (site & PGY_STRING_SCALAR) != 0) continue;
        if (b == NONE && source->type == AST_IDENTIFIER) continue;
        if (b == p->objects && b != NONE && mir_object_of(p->r, source) != NULL) continue;
        bool text = source->type == AST_IDENTIFIER
            ? p->bindings[b].is_text : (site & (PGY_STRING_VALUE | PGY_STRING_HEAP)) != 0;
        MIRValueUse use = mir_value_call_use(p->r, p->reading, node, i, text);
        if (i == 0 && use == MIR_VALUE_USE_HOLD && changes_parts(p, node)) continue;
        if ((use == MIR_VALUE_USE_READ || use == MIR_VALUE_USE_HOLD) && !reads) {
            if (!asked) sees = mir_value_call_sees(p->r, node);
            asked = true;
            bool led = i + first >= 64 || ((sees >> (i + first)) & 1);
            if (led && seen && use == MIR_VALUE_USE_HOLD) {
                lend_led(p, argument, how->part, stay);
                continue;
            }
            if (led) use = seen ? MIR_VALUE_USE_SEEN : MIR_VALUE_USE_UNKNOWN;
        }
        if (kept && !reads && !stays) use = seen ? MIR_VALUE_USE_SEEN : MIR_VALUE_USE_UNKNOWN;
        else if (kept && seen) use = MIR_VALUE_USE_SEEN;
        if (stay != MIR_VALUE_STAYS_NOT) lend_staying(p, argument, use, use == MIR_VALUE_USE_SEEN ? how->part : NONE, stay);
        else lend_text(p, argument, use, use == MIR_VALUE_USE_SEEN ? how->part : NONE, text &&
            ((pgy_string_site(facts, ast_node_stable_id(node)) & PGY_STRING_RELEASE_MASK & (1u << (i & 31))) ||
             mir_value_operand_is_read(p->r, node, i) || (i < PGY_STRING_OPERANDS &&
                mir_value_callee_reads_text(callee, node, i))));
    }
}

/* A value made where no name takes it, and only looked at from there. */
static void note_made(Plan *p, const ASTNode *node, const Lent *how)
{
    bool seen = how->use == MIR_VALUE_USE_SEEN;
    /* A slice of it that stays would look at storage that is gone. */
    if (how->freed || how->stay > MIR_VALUE_STAYS_SLICES || !p->keeps ||
        (seen && store_for(p, how->part) == NONE) ||
        (!seen && how->use != MIR_VALUE_USE_READ && how->use != MIR_VALUE_USE_SCALAR) ||
        (node->type != AST_CALL && node->type != AST_BINARY && node->type != AST_ARRAY_LITERAL)) return;
    const char *type = mir_value_made_type(p->r, node);
    if (type != NULL)
        add_made(p, (MIRValueMade){p->reading, node, type, seen ? store_for(p, how->part) : NONE, seen ? how->part : NONE, false,
            mir_value_literal_part(p->r, node, type) != NULL, NULL});
}

/* A literal that is only looked at looks into what its elements name. */
static void read_literal(Plan *p, const ASTNode *node, const Lent *how)
{
    bool reads = how->use == MIR_VALUE_USE_READ || how->use == MIR_VALUE_USE_SCALAR;
    bool seen = how->use == MIR_VALUE_USE_SEEN, stays = how->stay != MIR_VALUE_STAYS_NOT;
    MIRSourceLocalTypeScratch scratch = {0};
    bool slices = mir_storage_has_slices(p->r->program,
        mir_source_local_expr_type_name(p->r->program, p->r, &scratch, (ASTNode *)node));
    if ((!reads && !seen && !stays) || (!slices && mir_value_literal_part(p->r, node, NULL) == NULL)) return;
    for (size_t i = ast_array_literal_count(node); i-- > 0;)
        lend_staying(p, ast_array_literal_element(node, i), seen ? how->use : MIR_VALUE_USE_READ, how->part, how->stay);
}

void visit(ASTNode *node, void *context)
{
    Plan *p = context;
    Lent how = take(p, node);
    mir_value_track_place(p, node);
    if (how.stay != MIR_VALUE_STAYS_NOT) p->keeper = how.keeper;
    if (!mir_value_node_is_plain(node)) p->opaque = true;
    note_made(p, node, &how);
    if ((node->type == AST_MEMBER_ACCESS || node->type == AST_ARRAY_ACCESS) && p->objects != NONE &&
        root_binding(p, node) == p->objects && part_kind(p, node) != MIR_STORAGE_NONE) {
        mir_value_read_object(p, node, how.led ? MIR_VALUE_USE_SEEN : how.use, how.part, how.stay);
        how.use = MIR_VALUE_USE_SCALAR;
        how.led = false;
        how.stay = MIR_VALUE_STAYS_NOT;
    }
    size_t at = p->lent_count;
    switch (node->type) {
    case AST_IDENTIFIER: read_name(p, node, &how); break;
    case AST_MEMBER_ACCESS:
        lend_staying(p, ast_member_object(node), part_kind(p, node) == MIR_STORAGE_NONE
            ? MIR_VALUE_USE_SCALAR : how.use, how.part, how.stay);
        if (p->lent_count > at) p->lent[at].led = how.led;
        break;
    case AST_ARRAY_ACCESS:
        /* What a slice leads to is not the storage of the value it lies in. */
        if (how.stay == MIR_VALUE_STAYS_WHOLE && mir_value_names_slice(p, ast_array_access_array(node)))
            how.stay = MIR_VALUE_STAYS_SLICES;
        lend_staying(p, ast_array_access_array(node), part_kind(p, node) == MIR_STORAGE_NONE
            ? MIR_VALUE_USE_READ : how.use, how.part, how.stay);
        if (p->lent_count > at) p->lent[at].led = how.led;
        break;
    case AST_BINARY:
        if (mir_value_opens(node) != 0) read_opened(p, node, &how);
        if (mir_value_operand_is_read(p->r, node, 1))
            lend_text(p, ast_binary_right(node), MIR_VALUE_USE_READ, NONE, true);
        if (mir_value_operand_is_read(p->r, node, 0))
            lend_text(p, ast_binary_left(node), MIR_VALUE_USE_READ, NONE, true);
        break;
    case AST_CALL: read_call(p, node, &how); break;
    case AST_ARRAY_LITERAL: read_literal(p, node, &how); break;
    default:
        if (ast_parallel_is_join_form(node))
            lend(p, ast_parallel_join_collection(node), MIR_VALUE_USE_READ, NONE);
        break;
    }
}
