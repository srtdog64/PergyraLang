/* Reads a routine for the release plan: its local values, what each
 * instruction does with them, and what it stores where.
 *
 * An instruction is read from the top of its expressions. A node says what
 * happens to the storage its children lead to, so `r.name` in a comparison
 * reads the record r, `let n = r.name` looks into it, and `r.level` takes a
 * number out of it. A name no parent answers for may be kept by anybody. */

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
typedef MIRValuePlan Plan;
typedef MIRValueBinding Binding;
typedef MIRValueRow Value;
typedef MIRValueStore Store;
typedef MIRValueLent Lent;
#define binding_named mir_value_binding_named
#define value_of mir_value_of
#define grow mir_value_grow
#define touched_value mir_value_touched
#define is_passed mir_value_is_passed

/* Settle what happens to the storage `node` leads to. */
static void lend(Plan *p, const ASTNode *node, MIRValueUse use, size_t part)
{
    if (node == NULL || use == MIR_VALUE_USE_UNKNOWN) return;
    if (!grow((void **)&p->lent, p->lent_count, &p->lent_capacity, sizeof(*p->lent))) {
        p->failed = true;
        return;
    }
    p->lent[p->lent_count++] = (Lent){.node = node, .use = use, .part = part};
}

/* A text operand. Whoever reads it releases it when it was made for that. */
static void lend_text(Plan *p, const ASTNode *node, MIRValueUse use, size_t part, bool freed)
{
    size_t at = p->lent_count;
    lend(p, node, use, part);
    if (p->lent_count > at) p->lent[at].freed = freed;
}

static Lent take(Plan *p, const ASTNode *node)
{
    for (size_t k = p->lent_count; k-- > 0;) {
        if (p->lent[k].node != node) continue;
        Lent found = p->lent[k];
        p->lent[k] = p->lent[--p->lent_count];
        return found;
    }
    return (Lent){.node = node, .use = MIR_VALUE_USE_UNKNOWN, .part = NONE};
}

static void add_sight(Plan *p, size_t part, size_t value, size_t param)
{
    if (p->open == NONE ||
        !grow((void **)&p->sights, p->sight_count, &p->sight_capacity, sizeof(*p->sights))) {
        p->failed = true;
        return;
    }
    p->sights[p->sight_count++] = (MIRValueSight){p->open, part, value, param};
}

static void read_name(Plan *p, const ASTNode *node, const Lent *how)
{
    size_t b = binding_named(p, node);
    if (b == NONE) return;
    Binding *binding = &p->bindings[b];
    bool passed = is_passed(p, b);
    size_t v = passed ? NONE : touched_value(p, b);
    binding->named++;
    switch (how->use) {
    case MIR_VALUE_USE_SCALAR: case MIR_VALUE_USE_READ: break;
    case MIR_VALUE_USE_HOLD:
        if (passed && !binding->in_out) return;
        binding->changed = true;
        break;
    case MIR_VALUE_USE_KEPT: binding->kept = true; break;
    case MIR_VALUE_USE_SEEN:
        if (p->open == NONE || (v == NONE && !passed)) return;
        add_sight(p, how->part, v, passed ? b : NONE);
        break;
    case MIR_VALUE_USE_TAKEN:
        if (p->open == NONE || (v == NONE && !passed)) return;
        if (passed && how->part != NONE) add_sight(p, how->part, NONE, b);
        else if (passed) p->stores[p->open].param = b;
        else if (how->part != NONE) p->parts[how->part].from = v;
        else p->stores[p->open].from = v;
        break;
    default: return;
    }
    binding->answered++;
}

/* The binding at the bottom of `a.b.c` and `a.b[i]`. */
static size_t root_binding(const Plan *p, const ASTNode *node)
{
    while (node != NULL && (node->type == AST_MEMBER_ACCESS || node->type == AST_ARRAY_ACCESS))
        node = node->type == AST_MEMBER_ACCESS ? ast_member_object(node) : ast_array_access_array(node);
    return binding_named(p, node);
}

/* Whether `a.b[i]` leads into what a call hands out. */
static bool starts_at_call(const ASTNode *node)
{
    while (node->type == AST_MEMBER_ACCESS || node->type == AST_ARRAY_ACCESS)
        node = node->type == AST_MEMBER_ACCESS ? ast_member_object(node) : ast_array_access_array(node);
    return node->type == AST_CALL;
}

static MIRStorageKind part_kind(const Plan *p, const ASTNode *node)
{
    if (pgy_string_site(p->r->program->string_lifetime, ast_node_stable_id(node)) & PGY_STRING_SCALAR)
        return MIR_STORAGE_NONE;
    if (root_binding(p, node) == NONE && !starts_at_call(node)) return MIR_STORAGE_OPEN;
    MIRSourceLocalTypeScratch scratch = {0};
    return mir_storage_kind(p->r->program,
        mir_source_local_expr_type_name(p->r->program, p->r, &scratch, (ASTNode *)node));
}

static bool keeps_values(const MIRInstruction *inst)
{
    return inst->kind == MIR_INST_DEF || inst->kind == MIR_INST_ASSIGN || inst->kind == MIR_INST_RETURN ||
        (inst->kind == MIR_INST_STMT && !mir_instruction_source_is_defer_stmt(inst)) ||
        (inst->kind == MIR_INST_BRANCH && inst->branch_shape == MIR_BRANCH_EXPR);
}

static void add_made(Plan *p, MIRValueMade made)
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

static size_t names_within(const Plan *p, const ASTNode *node, size_t binding)
{
    NameCount n = {.p = p, .binding = binding};
    ast_visit_nodes((ASTNode *)node, count_name, &n);
    return n.count;
}

/* The call stores into the record `b`. Another argument that looks into the
 * same record gets a copy, which ends with the instruction. */
static void part_from(Plan *p, const ASTNode *call, const MIRRoutine *callee, size_t stored, size_t b,
                      uint64_t *copied)
{
    Binding *binding = &p->bindings[b];
    binding->exposed |= binding->dropped;
    binding->dropped = true;
    binding->within = names_within(p, call, b);
    for (size_t i = 0; i < callee->param_count; i++) {
        const ASTNode *argument = ast_call_argument(call, i);
        if (i == stored || names_within(p, argument, b) == 0) continue;
        const char *type = mir_storage_type_name(p->r->program, callee->param_type_names[i]);
        if (mir_storage_kind(p->r->program, callee->param_type_names[i]) == MIR_STORAGE_NONE ||
            (type != NULL && mir_value_is_born(p->r, argument, type))) continue;
        if (type == NULL || i >= 64 || !keeps_values(p->reading) ||
            callee->param_abi_facts[i].carriage == MIR_PARAM_CARRIAGE_VALUE_RESULT) {
            binding->exposed = true;
            continue;
        }
        if (!((*copied >> i) & 1))
            add_made(p, (MIRValueMade){p->reading, argument, type, NONE, NONE, true, NULL});
        *copied |= UINT64_C(1) << i;
    }
}

/* The result of the call leads into the copy of an argument, which ends with
 * the instruction. Only what takes a copy of its own may look there. */
static void hand_copy_on(Plan *p, const ASTNode *call, const ASTNode *argument, const Lent *how)
{
    if (how->use != MIR_VALUE_USE_SEEN || p->open == NONE) {
        mir_value_leave_whole(p, call);
        return;
    }
    for (size_t k = p->made_count; k-- > 0 && p->made[k].inst == p->reading;) {
        MIRValueMade *made = &p->made[k];
        if (made->node != argument || !made->copied) continue;
        made->store = p->open;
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
        size_t b = binding_named(p, ast_call_argument(call, i));
        bool passed = b != NONE && is_passed(p, b);
        p->passed[p->passed_count++] = (MIRValuePassed){callee, i,
            passed || b == NONE ? NONE : touched_value(p, b), passed ? b : NONE, call};
        if (b != NONE) part_from(p, call, callee, i, b, &copied);
    }
    return copied;
}

static void read_call(Plan *p, const ASTNode *node, const Lent *how)
{
    size_t arity = ast_call_arg_count(node);
    const PgyStringLifetime *facts = p->r->program->string_lifetime;
    uint64_t copied = pass_records(p, node);
    if (how->use == MIR_VALUE_USE_PLACED) return;
    if (mir_value_text_source(p->r, node) != node) {
        lend_text(p, ast_call_argument(node, 0), how->use, how->part, how->freed);
        return;
    }
    bool reads = how->use == MIR_VALUE_USE_READ || how->use == MIR_VALUE_USE_SCALAR;
    bool seen = how->use == MIR_VALUE_USE_SEEN;
    if (mir_value_constructed(p->r, node, ast_call_semantic_value_type_name(node)) != NULL) {
        for (size_t i = arity; (reads || seen) && i-- > 0;)
            lend(p, ast_call_argument(node, i), seen ? how->use : MIR_VALUE_USE_READ, how->part);
        return;
    }
    const MIRRoutine *callee = mir_direct_callee(p->r, node);
    uint64_t sees = 0;
    bool asked = false;
    for (size_t i = arity; i-- > 0;) {
        const ASTNode *argument = ast_call_argument(node, i);
        const ASTNode *source = mir_value_text_source(p->r, argument);
        if (source == NULL) continue;
        if (i < 64 && ((copied >> i) & 1)) {
            if (!reads && ((mir_value_call_sees(p->r, node) >> i) & 1)) hand_copy_on(p, node, argument, how);
            lend(p, argument, MIR_VALUE_USE_READ, NONE);
            continue;
        }
        unsigned site = pgy_string_site(facts, ast_node_stable_id(source));
        size_t b = root_binding(p, source);
        if (source->type != AST_IDENTIFIER && (site & PGY_STRING_SCALAR) != 0) continue;
        if (b == NONE && source->type == AST_IDENTIFIER) continue;
        bool text = source->type == AST_IDENTIFIER
            ? p->bindings[b].is_text : (site & (PGY_STRING_VALUE | PGY_STRING_HEAP)) != 0;
        MIRValueUse use = mir_value_call_use(p->r, p->reading, node, i, text);
        if (use == MIR_VALUE_USE_READ && !reads) {
            if (!asked) sees = mir_value_call_sees(p->r, node);
            asked = true;
            if (i >= 64 || ((sees >> i) & 1))
                use = seen ? MIR_VALUE_USE_SEEN : MIR_VALUE_USE_UNKNOWN;
        }
        lend_text(p, argument, use, use == MIR_VALUE_USE_SEEN ? how->part : NONE, text &&
            ((pgy_string_site(facts, ast_node_stable_id(node)) & PGY_STRING_RELEASE_MASK & (1u << (i & 31))) ||
             mir_value_operand_is_read(p->r, node, i) || (i < PGY_STRING_OPERANDS &&
                mir_value_callee_reads_text(callee, node, i))));
    }
}

/* A value made where no name takes it, and only looked at from there. */
static void note_made(Plan *p, const ASTNode *node, const Lent *how)
{
    bool seen = how->use == MIR_VALUE_USE_SEEN;
    if (how->freed || !keeps_values(p->reading) || (seen && p->open == NONE) ||
        (!seen && how->use != MIR_VALUE_USE_READ && how->use != MIR_VALUE_USE_SCALAR) ||
        (node->type != AST_CALL && node->type != AST_BINARY && node->type != AST_ARRAY_LITERAL)) return;
    const char *type = mir_value_made_type(p->r, node);
    if (type != NULL)
        add_made(p, (MIRValueMade){p->reading, node, type, seen ? p->open : NONE, seen ? how->part : NONE, false, NULL});
}

static void visit(ASTNode *node, void *context)
{
    Plan *p = context;
    Lent how = take(p, node);
    if (!mir_value_node_is_plain(node)) p->opaque = true;
    note_made(p, node, &how);
    switch (node->type) {
    case AST_IDENTIFIER: read_name(p, node, &how); break;
    case AST_MEMBER_ACCESS:
        lend(p, ast_member_object(node), part_kind(p, node) == MIR_STORAGE_NONE
            ? MIR_VALUE_USE_SCALAR : how.use, how.part);
        break;
    case AST_ARRAY_ACCESS:
        lend(p, ast_array_access_array(node), part_kind(p, node) == MIR_STORAGE_NONE
            ? MIR_VALUE_USE_READ : how.use, how.part);
        break;
    case AST_BINARY:
        if (mir_value_operand_is_read(p->r, node, 1))
            lend_text(p, ast_binary_right(node), MIR_VALUE_USE_READ, NONE, true);
        if (mir_value_operand_is_read(p->r, node, 0))
            lend_text(p, ast_binary_left(node), MIR_VALUE_USE_READ, NONE, true);
        break;
    case AST_CALL: read_call(p, node, &how); break;
    default:
        if (ast_parallel_is_join_form(node))
            lend(p, ast_parallel_join_collection(node), MIR_VALUE_USE_READ, NONE);
        break;
    }
}

static bool reads_loop_source(const MIRInstruction *inst)
{
    return inst->kind == MIR_INST_LOOP_INIT ||
        (inst->kind == MIR_INST_BRANCH && inst->branch_shape == MIR_BRANCH_FOR_IN);
}

static bool names_whole(const Plan *p, const ASTNode *source, const char *type)
{
    size_t b = binding_named(p, mir_value_text_source(p->r, source));
    return b != NONE && !p->bindings[b].is_slice && strcmp(p->bindings[b].type_name, type) == 0;
}

/* An expression that goes into a place holding storage of its own. */
static void place_part(Plan *p, const ASTNode *source, const char *type)
{
    const MIRDeclHeader *made = mir_value_constructed(p->r, source, type);
    if (made != NULL) {
        for (size_t f = mir_decl_header_field_count(made); f-- > 0;) {
            const char *field = mir_decl_field_type_name(mir_decl_header_field(made, f));
            if (mir_storage_kind(p->r->program, field) == MIR_STORAGE_OWNED)
                place_part(p, ast_call_argument(source, f), field);
        }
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
    if (born) p->part_count++;
    else lend(p, source, names_whole(p, source, type) ? MIR_VALUE_USE_TAKEN : MIR_VALUE_USE_SEEN, p->part_count++);
}

/* `r.a.b = source`, where r is a record the plan follows. */
static bool open_place(Plan *p, Store *s, ASTNode *target)
{
    const ASTNode *root = target;
    while (root != NULL && root->type == AST_MEMBER_ACCESS) root = ast_member_object(root);
    size_t b = target != NULL && target->type == AST_MEMBER_ACCESS ? binding_named(p, root) : NONE;
    if (b == NONE || !p->bindings[b].is_record) return false;
    bool passed = is_passed(p, b);
    MIRSourceLocalTypeScratch scratch = {0};
    const char *type = mir_source_local_expr_type_name(p->r->program, p->r, &scratch, target);
    s->place = b;
    s->place_value = passed ? NONE : touched_value(p, b);
    if (mir_storage_kind(p->r->program, type) != MIR_STORAGE_OWNED ||
        (passed ? !p->bindings[b].in_out : s->place_value == NONE)) return false;
    /* The field's own row outlives the scratch. */
    const MIRDeclHeader *owner = mir_storage_record(p->r->program,
        mir_source_local_expr_type_name(p->r->program, p->r, &scratch, ast_member_object(target)));
    for (size_t f = 0; owner != NULL && f < mir_decl_header_field_count(owner) && s->type == NULL; f++) {
        const MIRDeclField *field = mir_decl_header_field(owner, f);
        if (strcmp(mir_decl_field_name(field), ast_member_name(target)) == 0)
            s->type = mir_decl_field_type_name(field);
    }
    return s->type != NULL;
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
            lend(p, roots[0], MIR_VALUE_USE_SCALAR, NONE);
        } else if (!sets || !open_place(p, &s, roots[0])) {
            /* A number in the record, or a place nobody follows. */
            if (root_binding(p, roots[0]) != NONE && part_kind(p, roots[0]) == MIR_STORAGE_NONE)
                lend(p, roots[0], MIR_VALUE_USE_HOLD, NONE);
            return;
        } else {
            lend(p, roots[0], MIR_VALUE_USE_HOLD, NONE);
            if (s.place_value != NONE) p->values[s.place_value].loses = true;
            else p->bindings[s.place].loses = true;
        }
    } else if (inst->kind == MIR_INST_DEF) {
        s.value = value_of(p, inst->result_name);
        if (s.value == NONE) return;
        const Binding *b = &p->bindings[p->values[s.value].binding];
        if (b->is_slice) {
            const ASTNode *whole = mir_value_slice_source(roots[0]);
            size_t at = binding_named(p, whole);
            size_t v = at == NONE ? NONE : touched_value(p, at);
            if (v == NONE) return;
            lend(p, whole, MIR_VALUE_USE_READ, NONE);
            p->values[s.value].looks_at = v;
            return;
        }
        s.type = b->type_name;
        alias = inst->ast != NULL && inst->ast->type == AST_LET_DECL && ast_let_is_alias(inst->ast);
        if (roots[0] == NULL || roots[1] != NULL || inst->abi_type_name == NULL ||
            strcmp(inst->abi_type_name, s.type) != 0) {
            p->values[s.value].unknown = true;
            return;
        }
    }
    if (s.source == NULL || mir_storage_kind(p->r->program, s.type) != MIR_STORAGE_OWNED) return;
    if (!grow((void **)&p->stores, p->store_count, &p->store_capacity, sizeof(*p->stores))) {
        p->failed = true;
        return;
    }
    p->open = p->store_count;
    p->stores[p->store_count++] = s;
    const ASTNode *text = mir_value_text_source(p->r, s.source);
    if (s.place != NONE || mir_value_constructed(p->r, s.source, s.type) != NULL) {
        p->stores[p->open].born = s.place == NONE;
        place_part(p, s.source, s.type);
        return;
    }
    bool born = mir_value_is_born(p->r, text, s.type);
    if (inst->kind == MIR_INST_RETURN && binding_named(p, text) == NONE && strcmp(s.type, "String") == 0)
        born |= (pgy_string_site(p->r->program->string_lifetime, ast_node_stable_id(s.source)) &
            PGY_STRING_HANDED_ON) != 0;
    p->stores[p->open].born = born;
    if (born || alias) return;
    lend(p, s.source, names_whole(p, s.source, s.type) ? MIR_VALUE_USE_TAKEN
        : binding_named(p, text) == NONE ? MIR_VALUE_USE_SEEN : MIR_VALUE_USE_UNKNOWN, NONE);
}

/* What the source of the open store turned out to lead into. */
static void close_store(Plan *p)
{
    if (p->open == NONE) return;
    Store *s = &p->stores[p->open];
    uint64_t params = s->param != NONE ? UINT64_C(1) << p->bindings[s->param].param : 0;
    bool many = false;
    for (size_t k = p->sight_count; k-- > 0 && p->sights[k].store == p->open;) {
        const MIRValueSight *sight = &p->sights[k];
        if (sight->part != NONE) continue;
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

static void settle(Plan *p, const MIRInstruction *inst, size_t block)
{
    for (size_t b = 0; b < p->binding_count; b++) {
        Binding *binding = &p->bindings[b];
        if (binding->named == 0) continue;
        /* A call that may release a part of the record runs beside nothing
         * else that looks into it. */
        bool known = binding->named == binding->answered && !p->opaque &&
            !(binding->dropped && (binding->exposed || binding->named > binding->within));
        if (binding->param != NONE) {
            binding->escapes |= !known;
            binding->loses |= binding->dropped;
            if (is_passed(p, b)) continue;
        }
        size_t v = touched_value(p, b);
        /* A name the instruction does not list as a use is read at a point
         * liveness knows nothing about. A defer is read by the returns. */
        bool defers = mir_instruction_source_is_defer_stmt(inst);
        known = known && (v != NONE || defers) && !(binding->replaced && binding->changed);
        binding->in_defer |= defers;
        for (size_t at = 0; at < p->value_count; at++) {
            Value *value = &p->values[at];
            if (value->binding != b || (v != NONE && v != at)) continue;
            value->unknown |= !known;
            value->changed |= binding->changed;
            value->kept |= binding->kept;
            value->replaced |= binding->replaced;
            value->loses |= binding->dropped;
        }
    }
    for (size_t t = 0; t < p->touched_count; t++) {
        Value *value = &p->values[p->touched[t]];
        bool named = p->bindings[value->binding].named != 0;
        bool at_exit = inst->kind == MIR_INST_RETURN && p->bindings[value->binding].in_defer;
        if (!named && !at_exit && !reads_loop_source(inst)) value->unknown = true;
        note_later_use(p, p->touched[t], inst, block);
    }
    for (size_t b = 0; b < p->binding_count; b++) {
        Binding *binding = &p->bindings[b];
        binding->named = binding->answered = binding->within = 0;
        binding->changed = binding->kept = binding->replaced = binding->dropped = binding->exposed = false;
    }
}

/* A loop over a collection takes the element at the top of its body, after
 * the edge that enters it. */
static void read_element(Plan *p, size_t block)
{
    const MIRBasicBlock *from = &p->r->blocks[block];
    size_t body = from->has_succ_true ? from->succ_true : NONE;
    for (size_t t = 0; t < p->touched_count; t++) {
        size_t v = p->touched[t];
        if (body >= p->r->block_count || p->r->blocks[body].predecessor_count != 1) {
            p->values[v].unknown = true;
            continue;
        }
        *state_at(p, block, v) |= LIVE_OUT;
        *state_at(p, body, v) |= LIVE_IN;
    }
}

static bool read_instruction(Plan *p, const MIRInstruction *inst, size_t block)
{
    ASTNode *roots[2] = {NULL, NULL};
    size_t made = p->made_count;
    p->touched_count = p->lent_count = 0;
    p->opaque = false;
    p->reading = inst;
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
    if (inst->kind == MIR_INST_STMT || reads_loop_source(inst))
        for (size_t e = 0; e < 2; e++) lend(p, roots[e], MIR_VALUE_USE_READ, NONE);
    for (size_t e = 0; e < 2; e++)
        if (roots[e] != NULL) ast_visit_nodes(roots[e], visit, p);
    if (p->opaque) p->made_count = made;
    close_store(p);
    settle(p, inst, block);
    if (inst->kind == MIR_INST_BRANCH && inst->branch_shape == MIR_BRANCH_FOR_IN)
        read_element(p, block);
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
            if (v == NONE || result == NONE) {
                size_t param = result != NONE ? p->bindings[p->values[result].binding].param : NONE;
                if (v != NONE) p->values[v].unknown = true;
                if (result == NONE) continue;
                /* A parameter that is assigned on another edge only. */
                p->values[result].unknown |= param == NONE || p->bindings[p->values[result].binding].is_slice;
                p->values[result].shared |= param != NONE;
                if (param != NONE) p->values[result].of_params |= UINT64_C(1) << param;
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

bool mir_value_plan_read(Plan *p, const MIRRoutine *r)
{
    if (!mir_value_plan_collect(p)) return false;
    for (size_t b = 0; b < r->block_count; b++) {
        const MIRBasicBlock *block = &r->blocks[b];
        if (!block->is_reachable) continue;
        for (size_t i = 0; i < block->instruction_count; i++)
            if (block->instructions[i].kind != MIR_INST_PHI &&
                !mir_value_release_planned(&block->instructions[i]) &&
                !read_instruction(p, &block->instructions[i], b)) return false;
        read_joins(p, b);
    }
    return true;
}
