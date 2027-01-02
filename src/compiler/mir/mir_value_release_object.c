/* Reads what a routine does with the storage of objects.
 *
 * Every object a routine names may be any other, so all of them share one
 * binding that behaves like a record the caller hands over to be changed.
 * Whether a field releases what a store replaces is one answer for the whole
 * program (MIRDeclField.releases_storage). A use this file does not know
 * takes that answer back, and the field keeps what it was given. */

#include "mir_value_release_internal.h"

#include <string.h>

#include "mir_branch_source_facts.h"
#include "mir_call_fact.h"
#include "mir_decl_headers.h"
#include "mir_source_local_expr_types.h"

#define NONE MIR_VALUE_NONE
typedef MIRValuePlan Plan;
typedef MIRValueReach Reach;
typedef MIRValueStore Store;
typedef MIRValueRow Value;

static void deny(Plan *p, Reach reach)
{
    if (!mir_value_grow((void **)&p->denied, p->denied_count, &p->denied_capacity, sizeof(*p->denied))) p->failed = true;
    else p->denied[p->denied_count++] = reach;
}

static void reach_for(Plan *p, Reach reach)
{
    if (!mir_value_grow((void **)&p->reached, p->reached_count, &p->reached_capacity, sizeof(*p->reached))) p->failed = true;
    else p->reached[p->reached_count++] = reach;
}

static Reach reach_of(const Plan *p, const ASTNode *node)
{
    Reach reach = {.node = node, .field = mir_object_field(p->r, node)};
    if (reach.field == NULL) reach.object = mir_object_of(p->r, node);
    while (reach.field == NULL && reach.object == NULL && node != NULL &&
           (node->type == AST_MEMBER_ACCESS || node->type == AST_ARRAY_ACCESS)) {
        node = node->type == AST_MEMBER_ACCESS ? ast_member_object(node) : ast_array_access_array(node);
        reach.object = mir_object_of(p->r, node);
    }
    return reach;
}

/* What stays in the object it came from looks nowhere else. */
static void look_through(ASTNode *node, void *context)
{
    Plan *p = context;
    size_t b = mir_value_object_named(p, node);
    if (mir_value_binding_named(p, node) != p->objects) return;
    if (b != NONE && mir_value_touched(p, b) != NONE) mir_value_add_look(p, mir_value_touched(p, b), NONE, false);
    else if (b == NONE && (p->keeper != MIR_VALUE_INOUT || p->keeper_object != ast_identifier_binding_syntax_id(node)))
        mir_value_add_look(p, NONE, p->objects, false);
}

/* Slices in the object, or of a field of it, stay with the keeper. One of
 * its own storage that leaves the routine may outlive the object. */
static void stay_with(Plan *p, const ASTNode *node, Reach reach, MIRValueStay stay)
{
    bool whole = stay == MIR_VALUE_STAYS_WHOLE;
    if (stay == MIR_VALUE_STAYS_ASTRAY || p->keeper == NONE || (whole && !MIR_VALUE_KEEPS_HERE(p->keeper))) {
        deny(p, reach);
        return;
    }
    if (whole) mir_value_slice_object(p, node, p->keeper);
    ast_visit_nodes((ASTNode *)node, look_through, p);
}

void mir_value_read_object(Plan *p, const ASTNode *node, MIRValueUse use, size_t part, MIRValueStay stay)
{
    Reach reach = reach_of(p, node);
    bool whole = reach.field == NULL;
    reach.use = use;
    if (stay != MIR_VALUE_STAYS_NOT) stay_with(p, node, reach, stay);
    switch (use) {
    case MIR_VALUE_USE_SCALAR: case MIR_VALUE_USE_READ: case MIR_VALUE_USE_HOLD:
        if (!whole) reach_for(p, reach);
        return;
    case MIR_VALUE_USE_SEEN:
        if (whole || (part == NONE && p->open == NONE)) break;
        reach_for(p, reach);
        mir_value_add_sight(p, part, NONE, p->objects, reach);
        return;
    default: break;
    }
    deny(p, reach);
}

void mir_value_slice_object(Plan *p, const ASTNode *whole, size_t value)
{
    Reach reach = reach_of(p, whole);
    reach.value = value;
    if (!mir_value_grow((void **)&p->sliced, p->sliced_count, &p->sliced_capacity, sizeof(*p->sliced))) p->failed = true;
    else p->sliced[p->sliced_count++] = reach;
}

/* The object a method of a world runs on is not one of its parameters. */
static const MIRDeclHeader *hidden_owner(const MIRRoutine *r)
{
    return r->kind == MIR_SCOPE_METHOD && mir_value_receivers(r) == 0
        ? mir_object_declaration(r->program, r->owner_name) : NULL;
}

/* A statement that gives the name of a field another meaning leaves the
 * field without its receiver. What happens to it is not followed. */
void mir_value_read_bare(Plan *p, const ASTNode *name)
{
    const char *owner = p->r->owner_name;
    const MIRDeclHeader *host = owner != NULL ? mir_storage_declaration(p->r->program, owner) : NULL;
    uint32_t id = ast_identifier_binding_syntax_id(name);
    bool field = false;
    for (size_t f = 0; host != NULL && f < host->field_metadata_count && !field; f++)
        field = host->field_metadata[f].name != NULL && (id == 0 || id == host->field_metadata[f].source_syntax_id) &&
            strcmp(host->field_metadata[f].name, ast_identifier_name(name)) == 0;
    /* A zone and a world name the objects that lie in them that way, and are
     * followed. Values of their own are shared, and those are not. */
    if (!field || mir_decl_header_ast_type_or(host, AST_PROGRAM) != AST_CLASS_DECL) return;
    if (mir_object_declaration(p->r->program, owner) != NULL) deny(p, (Reach){.object = host});
    for (size_t b = 0; b < p->binding_count; b++)
        if (p->bindings[b].param == 0) p->bindings[b].escapes = true;
}

bool mir_value_takes_objects(const MIRRoutine *callee)
{
    bool takes = hidden_owner(callee) != NULL;
    for (size_t q = 0; q < callee->param_count && !takes; q++)
        takes = mir_object_declaration(callee->program, mir_value_param_type(callee, q)) != NULL;
    return takes;
}

/* The callee gets the object itself, and its body is read. */
static bool takes_object(const MIRRoutine *callee, size_t q)
{
    return mir_value_routine_has_plan(callee) && !callee->ast->is_async_decl && q < callee->param_count &&
        callee->param_abi_facts != NULL &&
        mir_object_declaration(callee->program, mir_value_param_type(callee, q)) != NULL &&
        (q < mir_value_receivers(callee) ||
         callee->param_abi_facts[q].carriage == MIR_PARAM_CARRIAGE_MUTABLE_IDENTITY);
}

bool mir_value_is_clone(const ASTNode *call)
{
    uint32_t kind;
    const ASTNode *callee = ast_call_callee(call);
    return callee != NULL && callee->type == AST_IDENTIFIER && ast_call_arg_count(call) == 1 &&
        ast_call_semantic_callee_builtin_kind(call, &kind) && ast_call_semantic_callee_decl_id(call) == 0 &&
        strcmp(ast_identifier_name(callee), "Clone") == 0;
}

bool mir_value_object_is_new(const MIRRoutine *r, const ASTNode *expr)
{
    if (expr == NULL || expr->type != AST_CALL) return false;
    const MIRRoutine *callee = mir_direct_callee(r, expr);
    return callee != NULL ? mir_value_routine_has_plan(callee)
                          : mir_object_constructed(r, expr) != NULL || mir_value_is_clone(expr);
}

typedef struct
{
    Plan *p;
    const ASTNode *wanted;
    bool found;
} Within;

static void visit_denied(ASTNode *node, void *context)
{
    Within *w = context;
    if (mir_value_binding_named(w->p, node) == w->p->objects) deny(w->p, reach_of(w->p, node));
}

/* All that the objects named in there hold. */
void mir_value_deny_within(Plan *p, const ASTNode *node)
{
    Within w = {.p = p};
    if (node != NULL) ast_visit_nodes((ASTNode *)node, visit_denied, &w);
}

static void visit_wanted(ASTNode *node, void *context)
{
    Within *w = context;
    w->found |= node == w->wanted;
}

bool mir_value_lies_within(const ASTNode *node, const ASTNode *wanted)
{
    Within w = {.wanted = wanted};
    ast_visit_nodes((ASTNode *)node, visit_wanted, &w);
    return w.found;
}

uint64_t mir_value_lose_objects(Plan *p, const ASTNode *call)
{
    const MIRRoutine *callee = mir_direct_callee(p->r, call);
    uint64_t copied = 0;
    if (p->objects == NONE || callee == NULL || !callee->objects_lose || !mir_value_takes_objects(callee)) return 0;
    if (!mir_value_grow((void **)&p->losing, p->losing_count, &p->losing_capacity, sizeof(*p->losing))) {
        p->failed = true;
        return 0;
    }
    p->losing[p->losing_count++] = call;
    p->bindings[p->objects].loses = true;
    for (size_t i = mir_value_receivers(callee); i < callee->param_count; i++) {
        const ASTNode *argument = mir_value_call_actual(callee, call, i);
        const char *given = mir_value_param_type(callee, i);
        const char *type = mir_storage_type_name(p->r->program, given);
        if (argument == NULL || (i < 64 && ((callee->params_taken >> i) & 1)) ||
            mir_value_names_within(p, argument, p->objects) == 0 ||
            mir_object_declaration(p->r->program, given) != NULL ||
            mir_storage_kind(p->r->program, given) == MIR_STORAGE_NONE ||
            (type != NULL && mir_value_is_born(p->r, argument, type))) continue;
        if (type == NULL || i >= 64 || !mir_value_keeps_values(p->reading) ||
            callee->param_abi_facts[i].carriage == MIR_PARAM_CARRIAGE_VALUE_RESULT) {
            mir_value_deny_within(p, argument);
            continue;
        }
        mir_value_add_made(p, (MIRValueMade){p->reading, argument, type, NONE, NONE, true, false, NULL});
        copied |= UINT64_C(1) << i;
    }
    return copied;
}

/* An object no name takes ends with its instruction. What a call hands out
 * of it is copied while it is there. */
static void note_new(Plan *p, const ASTNode *made, MIRValueUse use, size_t part)
{
    const MIRDeclHeader *object = mir_value_object_is_new(p->r, made) ? mir_object_of(p->r, made) : NULL;
    bool seen = use == MIR_VALUE_USE_SEEN;
    if (object == NULL || !mir_value_keeps_values(p->reading) || !mir_object_releases(p->r->program, object) ||
        (!seen && use != MIR_VALUE_USE_READ && use != MIR_VALUE_USE_SCALAR)) return;
    size_t store = !seen ? NONE : part != NONE ? p->parts[part].store : p->open;
    if (seen && store == NONE) return;
    mir_value_add_made(p, (MIRValueMade){p->reading, made, mir_decl_header_name(object), store, seen ? part : NONE,
        false, false, NULL});
}

static void lend_new(Plan *p, const MIRRoutine *callee, const ASTNode *object, MIRValueUse use, size_t part,
                     MIRValueStay stay)
{
    bool sees = !callee->returns_owned_value && callee->result_sees_objects;
    bool reads = use == MIR_VALUE_USE_READ || use == MIR_VALUE_USE_SCALAR;
    if (!sees || reads) mir_value_lend_staying(p, object, MIR_VALUE_USE_READ, NONE, stay);
    else if (use == MIR_VALUE_USE_SEEN) mir_value_lend_staying(p, object, use, part, stay);
    else mir_value_lend_staying(p, object, MIR_VALUE_USE_UNKNOWN, NONE, stay);
}

/* The store copies all it gets, wherever that lies. */
static void copy_whole(Store *s)
{
    s->from = NONE;
    s->within = false;
    s->alias = s->value != NONE;
}

static const MIRDeclField *argument_field(const MIRDeclHeader *made, const ASTNode *call, size_t i)
{
    const char *name = ast_call_argument_name(call, i);
    if (name == NULL) return i < made->field_metadata_count ? &made->field_metadata[i] : NULL;
    for (size_t f = 0; f < made->field_metadata_count; f++)
        if (made->field_metadata[f].name != NULL && strcmp(made->field_metadata[f].name, name) == 0)
            return &made->field_metadata[f];
    return NULL;
}

/* What goes into the fields of an object made here. */
static void place_object(Plan *p, const ASTNode *call, const MIRDeclHeader *made, MIRValueUse use, MIRValueStay stay)
{
    size_t arity = ast_call_arg_count(call), open = p->open;
    bool plain = arity <= made->field_metadata_count && mir_value_keeps_values(p->reading);
    for (size_t i = 0; i < arity; i++) plain = plain && argument_field(made, call, i) != NULL;
    if (!plain) {
        deny(p, (Reach){.node = call, .object = made});
        return;
    }
    if (use == MIR_VALUE_USE_UNKNOWN && stay == MIR_VALUE_STAYS_NOT) stay = MIR_VALUE_STAYS_ASTRAY;
    for (size_t i = arity; i-- > 0;) {
        const MIRDeclField *field = argument_field(made, call, i);
        const char *type = mir_storage_type_name(p->r->program, field->type_name);
        MIRValueStay stays = field->keeps_slices ? stay : MIR_VALUE_STAYS_ASTRAY;
        if (mir_object_declaration(p->r->program, field->type_name) != NULL)
            mir_value_lend_staying(p, ast_call_argument(call, i), MIR_VALUE_USE_PLACED, NONE, stay);
        if (type == NULL && mir_storage_has_slices(p->r->program, field->type_name))
            mir_value_lend_staying(p, ast_call_argument(call, i), MIR_VALUE_USE_READ, NONE, stays);
        if (type == NULL) continue;
        if (!mir_value_grow((void **)&p->stores, p->store_count, &p->store_capacity, sizeof(*p->stores))) {
            p->failed = true;
            return;
        }
        p->open = p->store_count;
        p->stores[p->store_count++] = (Store){.inst = p->reading, .block = p->reading_block, .value = NONE,
            .place = p->objects, .place_value = NONE, .field = field, .from = NONE, .param = NONE,
            .source = ast_call_argument(call, i), .type = type, .adds = true};
        mir_value_place_part(p, ast_call_argument(call, i), type, stays);
    }
    p->open = open;
}

bool mir_value_read_object_call(Plan *p, const ASTNode *call, const MIRValueLent *how)
{
    MIRValueUse use = how->use;
    MIRValueStay stay = how->stay;
    size_t part = how->part;
    if (p->objects == NONE) return false;
    note_new(p, call, use, part);
    const MIRDeclHeader *made = mir_object_constructed(p->r, call);
    if (made != NULL) {
        place_object(p, call, made, use, stay);
        return true;
    }
    const MIRRoutine *callee = mir_direct_callee(p->r, call);
    size_t first = callee != NULL ? mir_value_receivers(callee) : 0;
    const ASTNode *object = first != 0 ? mir_value_call_actual(callee, call, 0) : NULL, *name = ast_call_callee(call);
    bool takes = object != NULL && takes_object(callee, 0);
    if (callee != NULL && hidden_owner(callee) != NULL && name->type == AST_MEMBER_ACCESS) {
        object = ast_member_object(name);
        takes = mir_value_routine_has_plan(callee) && !callee->ast->is_async_decl && mir_object_of(p->r, object) != NULL;
    }
    if (callee != NULL) {
        /* Slices of the objects themselves. */
        stay = mir_value_argument_stays(p, call, MIR_VALUE_OBJECTS, how);
        if (stay == MIR_VALUE_STAYS_NOT && ((callee->result_keeps.any >> MIR_VALUE_OBJECTS) & 1) &&
            use != MIR_VALUE_USE_READ && use != MIR_VALUE_USE_SCALAR) stay = MIR_VALUE_STAYS_ASTRAY;
    }
    if (takes) {
        if (mir_value_object_is_new(p->r, object)) lend_new(p, callee, ast_call_callee(call), use, part, stay);
        else mir_value_lend_staying(p, ast_call_callee(call), MIR_VALUE_USE_READ, NONE, stay);
    }
    for (size_t i = 0; i < ast_call_arg_count(call); i++) {
        const ASTNode *argument = ast_call_argument(call, i);
        if (callee != NULL && callee->param_count == ast_call_arg_count(call) + first &&
            takes_object(callee, i + first) && mir_value_object_is_new(p->r, argument))
            lend_new(p, callee, argument, use, part, stay);
        if (mir_value_root_binding(p, argument) == p->objects && mir_object_of(p->r, argument) != NULL &&
            (callee != NULL ? callee->param_count == ast_call_arg_count(call) + first && takes_object(callee, i + first)
                            : mir_value_is_clone(call) &&
                              mir_object_clone_is_deep(p->r->program, mir_object_of(p->r, argument))))
            mir_value_lend_staying(p, argument, MIR_VALUE_USE_READ, NONE, stay);
    }
    if (callee == NULL) return false;
    Reach reach = {.node = call, .through = callee, .use = use};
    if (!mir_value_routine_has_plan(callee)) {
        if (mir_object_declaration(p->r->program, callee->return_type_name) != NULL)
            deny(p, (Reach){.node = call, .object = mir_object_declaration(p->r->program, callee->return_type_name)});
        return false;
    }
    if (callee->returns_owned_value || !callee->result_sees_objects || !mir_value_takes_objects(callee)) return false;
    if (use == MIR_VALUE_USE_SEEN && (part != NONE || p->open != NONE))
        mir_value_add_sight(p, part, NONE, p->objects, reach);
    else if (use != MIR_VALUE_USE_READ && use != MIR_VALUE_USE_SCALAR) deny(p, reach);
    reach_for(p, reach);
    return false;
}

/* The objects with values of their own that the node names. */
typedef struct
{
    Plan *p;
    MIRValueHeld held;
    bool keeps;             /* the node is one that `held` keeps looking at */
} Names;

static void visit_object(ASTNode *node, void *context)
{
    Names *n = context;
    Plan *p = n->p;
    size_t b = mir_value_object_named(p, node), v = b != NONE ? mir_value_touched(p, b) : NONE;
    if (b == NONE) return;
    /* Read where liveness does not know of it. */
    for (size_t at = 0; !n->keeps && v == NONE && at < p->value_count; at++)
        p->values[at].unknown |= p->values[at].binding == b && !mir_instruction_source_is_defer_stmt(p->reading);
    if (!n->keeps || v == NONE) return;
    n->held.object = v;
    if (!mir_value_grow((void **)&p->held, p->held_count, &p->held_capacity, sizeof(*p->held))) p->failed = true;
    else p->held[p->held_count++] = n->held;
}

static void note_held(Plan *p, ASTNode *const roots[2])
{
    Names all = {.p = p};
    for (size_t e = 0; e < 2; e++)
        if (roots[e] != NULL) ast_visit_nodes(roots[e], visit_object, &all);
    for (size_t k = p->sights_before; k < p->sight_count; k++) {
        const MIRValueSight *sight = &p->sights[k];
        Names seen = {p, {NONE, sight->store, sight->part, NONE}, true};
        if (sight->param == p->objects && sight->reach.node != NULL)
            ast_visit_nodes((ASTNode *)sight->reach.node, visit_object, &seen);
    }
    for (size_t k = p->sliced_before; k < p->sliced_count; k++) {
        Names seen = {p, {NONE, NONE, NONE, p->sliced[k].value}, true};
        ast_visit_nodes((ASTNode *)p->sliced[k].node, visit_object, &seen);
    }
}

bool mir_value_store_sees_local(const Plan *p, size_t store)
{
    for (size_t k = 0; k < p->held_count; k++)
        if (p->held[k].store == store && !p->values[p->held[k].object].unknown) return true;
    return false;
}

void mir_value_settle_ends(Plan *p)
{
    for (size_t k = 0; k < p->held_count; k++) {
        const MIRValueHeld *held = &p->held[k];
        Value *object = &p->values[held->object];
        const Store *s = held->store != NONE ? &p->stores[held->store] : NULL;
        bool copied = s != NULL && (held->part != NONE ? mir_value_part_copies(p, &p->parts[held->part])
                                                       : mir_value_store_copies(p, s));
        if (object->unknown || copied) continue;
        if (s == NULL) mir_value_outlive(p, held->object, held->slice);
        else if (held->part == NONE && s->value != NONE) mir_value_outlive(p, held->object, s->value);
        else object->unknown = true;
    }
    for (size_t v = 0; v < p->value_count; v++)
        if (p->bindings[p->values[v].binding].is_object && p->values[v].unknown)
            p->values[mir_value_plan_group(p, v)].unknown = true;
}

/* `h.all[i].names`. A change takes the address of its place after everything
 * beside it has run (codegen_place_order.h). */
static bool is_place(const MIRRoutine *r, const ASTNode *node)
{
    while (node != NULL && (node->type == AST_MEMBER_ACCESS || node->type == AST_ARRAY_ACCESS))
        node = node->type == AST_MEMBER_ACCESS ? ast_member_object(node) : ast_array_access_array(node);
    return node != NULL && node->type == AST_IDENTIFIER && mir_object_of(r, node) != NULL;
}

/* Slices of a field do not look at storage of its object. */
static bool is_view(const Plan *p, const Reach *reach)
{
    return reach->field != NULL && mir_storage_kind(p->r->program, reach->field->type_name) == MIR_STORAGE_VIEW;
}

/* A call releases something while the instruction holds on to what it read
 * before. A number is read at once, and the rest is copied. */
static void stand_apart(Plan *p, const Reach *reach, const ASTNode *losing)
{
    MIRSourceLocalTypeScratch scratch = {0};
    bool within = mir_value_lies_within(reach->node, losing);
    if (is_view(p, reach)) return;
    /* A change knows where the place is, and reads what it replaces there
     * after it made the new value. */
    const ASTNode *to = p->reading->kind == MIR_INST_ASSIGN ? p->reading->expr0
        : p->changing != NULL ? ast_call_argument(p->changing, 0) : NULL;
    if (reach->use == MIR_VALUE_USE_HOLD && to == reach->node && is_place(p->r, to)) return;
    if (mir_value_lies_within(losing, reach->node) || (reach->use == MIR_VALUE_USE_SCALAR && !within)) return;
    /* A call hands out what it sees after its arguments have run. */
    if (within && reach->through != NULL) return;
    MIRValueMade copy = {p->reading, reach->node, mir_storage_type_name(p->r->program,
        mir_source_local_expr_type_name(p->r->program, p->r, &scratch, (ASTNode *)reach->node)),
        NONE, NONE, true, false, NULL};
    bool copies = !within && copy.type != NULL && mir_value_keeps_values(p->reading), led = false;
    /* What a store takes a copy of is copied where it is made. What leads
     * there through a call beside the other one is copied before. */
    for (size_t k = p->sights_before; reach->use == MIR_VALUE_USE_SEEN && !within && k < p->sight_count; k++) {
        MIRValueSight *sight = &p->sights[k];
        Store *s = &p->stores[sight->store];
        const ASTNode *site = sight->part != NONE ? p->parts[sight->part].site : s->source;
        if (sight->reach.node != reach->node) continue;
        sight->apart = true;
        if (site == reach->node || (sight->part != NONE && !mir_value_lies_within(site, losing))) return;
        copy.store = sight->store;
        copy.part = sight->part;
        led = true;
        if (sight->part == NONE) copy_whole(s);
    }
    if (!copies || (reach->use != MIR_VALUE_USE_READ && !led)) {
        deny(p, *reach);
        return;
    }
    for (size_t k = p->made_count; k-- > 0 && p->made[k].inst == p->reading;)
        if (p->made[k].node == reach->node) return;
    mir_value_add_made(p, copy);
}

void mir_value_settle_objects(Plan *p, const MIRInstruction *inst, ASTNode *const roots[2])
{
    note_held(p, roots);
    for (size_t k = p->made_count; k-- > 0 && p->made[k].inst == inst;)
        if (p->made[k].store != NONE && p->made[k].part == NONE &&
            mir_object_declaration(p->r->program, p->made[k].type) != NULL) copy_whole(&p->stores[p->made[k].store]);
    /* A deferred call runs while what the routine returns is waiting. */
    bool defers = mir_instruction_source_is_defer_stmt(inst);
    for (size_t k = 0; k < p->losing_count; k++) {
        if (defers) deny(p, (Reach){.node = p->losing[k], .through = mir_direct_callee(p->r, p->losing[k])});
        for (size_t i = 0; !defers && i < p->reached_count; i++) stand_apart(p, &p->reached[i], p->losing[k]);
    }
    if (p->opaque) {
        mir_value_deny_within(p, inst->expr0);
        mir_value_deny_within(p, inst->expr1);
        if (inst->ast != NULL) mir_value_deny_within(p, inst->ast);
    }
    p->losing_count = p->reached_count = 0;
}

void mir_value_deny_objects(Plan *p)
{
    /* A slice cannot take a copy. */
    for (size_t k = 0; k < p->sliced_count; k++)
        if ((p->bindings[p->objects].loses && !is_view(p, &p->sliced[k])) ||
            p->values[mir_value_plan_group(p, p->sliced[k].value)].unknown) deny(p, p->sliced[k]);
    for (size_t k = 0; p->objects != NONE && k < p->sight_count; k++) {
        const MIRValueSight *sight = &p->sights[k];
        const Store *s = &p->stores[sight->store];
        if (sight->param != p->objects || (mir_value_store_returns(s) && !sight->apart)) continue;
        if (sight->part != NONE) {
            if (!mir_value_store_takes_its_own(p, s)) deny(p, sight->reach);
        } else if (sight->apart && !mir_value_store_copies(p, s)) {
            deny(p, sight->reach);
        } else if (s->value != NONE && !mir_value_store_copies(p, s)) {
            const MIRValueRow *value = &p->values[s->value];
            if (value->unknown || (value->looks_at == NONE && p->values[mir_value_plan_group(p, s->value)].unknown))
                deny(p, sight->reach);
        }
    }
}

static bool reach_releases(const MIRProgram *mir, const Reach *reach)
{
    if (reach->field != NULL) return reach->field->releases_storage || reach->field->keeps_slices;
    if (reach->object != NULL) return mir_object_promises(mir, reach->object);
    if (reach->through != NULL && hidden_owner(reach->through) != NULL &&
        mir_object_promises(mir, hidden_owner(reach->through))) return true;
    for (size_t q = 0; reach->through != NULL && q < reach->through->param_count; q++) {
        const MIRDeclHeader *object = mir_object_declaration(mir, mir_value_param_type(reach->through, q));
        if (object != NULL && mir_object_promises(mir, object)) return true;
    }
    return false;
}

bool mir_value_denials_hold(const Plan *p)
{
    for (size_t k = 0; k < p->denied_count; k++)
        if (reach_releases(p->r->program, &p->denied[k])) return false;
    return true;
}

bool mir_value_apply_denials(const Plan *p)
{
    const MIRProgram *mir = p->r->program;
    bool held = false;
    for (size_t k = 0; k < p->denied_count; k++) {
        const Reach *reach = &p->denied[k];
        if (!reach_releases(mir, reach)) continue;
        held = true;
        if (reach->field != NULL) mir_object_field_deny(reach->field);
        else if (reach->object != NULL) mir_object_deny(mir, reach->object);
        if (reach->through != NULL && hidden_owner(reach->through) != NULL)
            mir_object_deny(mir, hidden_owner(reach->through));
        for (size_t q = 0; reach->through != NULL && q < reach->through->param_count; q++) {
            const MIRDeclHeader *object = mir_object_declaration(mir, mir_value_param_type(reach->through, q));
            if (object != NULL) mir_object_deny(mir, object);
        }
    }
    return held;
}
