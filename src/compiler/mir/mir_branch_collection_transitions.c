#include "mir_branch_collection_transitions_shared.h"

/* A join retains every possible lifetime, not permission from one path. */

const char *
mir_collection_call_name(const MIRInstruction *inst)
{
    ASTNode *callee;

    if (inst == NULL || inst->expr0 == NULL
        || inst->expr0->type != AST_CALL)
        return NULL;
    callee = ast_call_callee(inst->expr0);
    if (callee == NULL || callee->type != AST_IDENTIFIER
        || ast_identifier_binding_syntax_id(callee) != 0
        || !ast_call_semantic_callee_is_stdlib(inst->expr0)) {
        return NULL;
    }
    return ast_identifier_name(callee);
}

static bool
mir_collection_effect_call_shape_ready(const MIRInstruction *inst,
                                       const char *name)
{
    bool expected = false;

    if (inst == NULL || name == NULL)
        return false;
    switch ((PgyCollectionOwnershipEffectKind)
                inst->collection_ownership_effect_kind) {
    case PGY_COLLECTION_EFFECT_OWNED_STRING_PUSH:
        if (strcmp(name, "ArrayPushOwnedString") == 0) {
            expected = inst->collection_ownership_source_binding_id == 0;
        } else if (strcmp(name, "ArrayPush") == 0) {
            ASTNode *value = ast_call_argument(inst->expr0, 1);
            expected = value != NULL && value->type == AST_CALL
                && inst->collection_ownership_source_binding_id != 0
                && (ast_call_semantic_callee_decl_id(value)
                        == inst->collection_ownership_source_binding_id
                    || ast_node_stable_id(value)
                        == inst->collection_ownership_source_binding_id);
        }
        break;
    case PGY_COLLECTION_EFFECT_SHALLOW_MUTATION:
        expected = strcmp(name, "ArrayPush") == 0
            || strcmp(name, "ArraySet") == 0
            || strcmp(name, "ArrayPop") == 0;
        break;
    case PGY_COLLECTION_EFFECT_DROP:
        expected = strcmp(name, "ArrayDropOwnedStrings") == 0;
        break;
    case PGY_COLLECTION_EFFECT_OWNED_STRING_SET:
        expected = strcmp(name, "ArraySetOwnedString") == 0;
        break;
    case PGY_COLLECTION_EFFECT_OWNED_STRING_POP:
        expected = strcmp(name, "ArrayPop") == 0;
        break;
    default:
        expected = false;
        break;
    }
    return inst->has_collection_ownership_receipt && expected
        && (inst->collection_ownership_effect_kind
                == PGY_COLLECTION_EFFECT_OWNED_STRING_PUSH
            || inst->collection_ownership_source_binding_id == 0);
}

bool
mir_collection_receipt_shape_ready(const MIRInstruction *inst,
                                   uint32_t binding_syntax_id)
{
    const char *name;
    ASTNode *receiver;
    uint32_t receiver_id;

    if (inst == NULL)
        return false;
    name = mir_collection_call_name(inst);
    if (name == NULL)
        return !inst->has_collection_ownership_receipt;
    receiver = ast_call_argument(inst->expr0, 0);
    receiver_id = receiver != NULL && receiver->type == AST_IDENTIFIER
        ? ast_identifier_binding_syntax_id(receiver) : 0;
    if (receiver_id != binding_syntax_id)
        return !inst->has_collection_ownership_receipt;
    return mir_collection_effect_call_shape_ready(inst, name)
        && inst->collection_ownership_receiver_binding_id
            == binding_syntax_id;
}

/* Parameter storage is owned by the interprocedural carriage seam, not by a
 * local collection-lifetime fact.  The semantic snapshot has already proved
 * the exact call receipt before this check; here we only prove that its
 * receiver is the one mutable Array<String> parameter identity carried by the
 * current MIR signature. */
bool
mir_collection_parameter_receipt_ready(const MIRRoutine *routine,
                                        const MIRInstruction *inst)
{
    uint32_t binding_syntax_id;
    size_t matches = 0;

    if (routine == NULL || inst == NULL
        || !inst->has_collection_ownership_receipt)
        return false;
    binding_syntax_id = inst->collection_ownership_receiver_binding_id;
    if (binding_syntax_id == 0
        || !mir_collection_receipt_shape_ready(inst, binding_syntax_id))
        return false;

    for (size_t i = 0; i < mir_routine_param_count(routine); i++) {
        FuncParam *param = mir_routine_param(routine, i);
        const char *type_name;
        MIRParamCarriage carriage;

        if (param == NULL
            || ast_func_param_stable_id(param) != binding_syntax_id)
            continue;
        matches++;
        type_name = mir_routine_param_type_name(routine, i);
        carriage = mir_routine_param_carriage(routine, i);
        if (matches != 1 || type_name == NULL
            || strcmp(type_name, "Array<String>") != 0
            || carriage == MIR_PARAM_CARRIAGE_READONLY_REF
            || carriage != mir_param_carriage_from_source_mode(param->mode))
            return false;
    }
    return matches == 1;
}

/* A direct field receiver has no standalone collection fact. Its receipt
 * identity is the exact leaf field declaration, while either a parameter or
 * one MIR local owns the aggregate storage. Recompute the full path from MIR
 * declaration headers; the sealed semantic snapshot remains the authority
 * that the local root was immutable and its selected field owned. */
bool
mir_collection_member_receipt_ready(const MIRRoutine *routine,
                                    const MIRInstruction *inst)
{
    ASTNode *receiver;
    uint32_t root_binding_syntax_id = 0;
    uint32_t leaf_field_syntax_id;
    size_t matches = 0;
    const MIRSourceLocalType *local;

    if (routine == NULL || inst == NULL
        || !inst->has_collection_ownership_receipt
        || inst->collection_ownership_effect_kind
            != PGY_COLLECTION_EFFECT_OWNED_STRING_PUSH
        || !mir_collection_effect_call_shape_ready(
            inst, mir_collection_call_name(inst)))
        return false;
    receiver = ast_call_argument(inst->expr0, 0);
    leaf_field_syntax_id =
        inst->collection_ownership_receiver_binding_id;
    if (receiver == NULL || receiver->type != AST_MEMBER_ACCESS
        || leaf_field_syntax_id == 0
        || !mir_collection_member_receiver_path_matches(
            routine, receiver, leaf_field_syntax_id,
            &root_binding_syntax_id))
        return false;

    for (size_t i = 0; i < mir_routine_param_count(routine); i++) {
        FuncParam *param = mir_routine_param(routine, i);
        MIRParamCarriage carriage;
        if (param == NULL
            || ast_func_param_stable_id(param) != root_binding_syntax_id)
            continue;
        matches++;
        carriage = mir_routine_param_carriage(routine, i);
        if (matches != 1
            || (param->mode != PARAM_MODE_DEFAULT
                && param->mode != PARAM_MODE_MUT_REF)
            || carriage == MIR_PARAM_CARRIAGE_READONLY_REF
            /* An object is passed as itself, whatever the source says. */
            || (carriage != MIR_PARAM_CARRIAGE_MUTABLE_IDENTITY
                && carriage != mir_param_carriage_from_source_mode(param->mode)))
            return false;
    }
    if (matches == 1)
        return true;
    if (matches != 0)
        return false;
    local = mir_routine_source_local_type_fact_by_binding_syntax_id(
        routine, root_binding_syntax_id);
    return local != NULL
        && local->binding_syntax_id == root_binding_syntax_id
        && local->name != NULL && local->name[0] != '\0'
        && local->type_name != NULL && local->type_name[0] != '\0';
}

bool
mir_collection_relevant_call_for_binding(const MIRInstruction *inst,
                                         uint32_t binding_syntax_id)
{
    const char *name = mir_collection_call_name(inst);
    ASTNode *receiver;

    if (name == NULL
        || (strcmp(name, "ArrayPushOwnedString") != 0
            && strcmp(name, "ArraySetOwnedString") != 0
            && strcmp(name, "ArrayPush") != 0
            && strcmp(name, "ArraySet") != 0
            && strcmp(name, "ArrayPop") != 0
            && strcmp(name, "ArrayDropOwnedStrings") != 0)) {
        return false;
    }
    receiver = ast_call_argument(inst->expr0, 0);
    return receiver != NULL && receiver->type == AST_IDENTIFIER
        && ast_identifier_binding_syntax_id(receiver) == binding_syntax_id;
}

bool
mir_collection_binding_requires_transition_validation(
    const MIRRoutine *routine,
    uint32_t binding_syntax_id)
{
    if (routine == NULL || binding_syntax_id == 0)
        return false;
    for (size_t block_id = 0; block_id < routine->block_count; block_id++) {
        const MIRBasicBlock *block = &routine->blocks[block_id];
        for (size_t inst_row = 0;
             inst_row < block->instruction_count;
             inst_row++) {
            const MIRInstruction *inst = &block->instructions[inst_row];
            if (mir_collection_relevant_call_for_binding(
                    inst, binding_syntax_id))
                return true;
            if (inst->has_collection_ownership_receipt
                && inst->collection_ownership_receiver_binding_id
                    == binding_syntax_id
                && (inst->collection_ownership_effect_kind
                        == PGY_COLLECTION_EFFECT_DROP
                    || inst->collection_ownership_effect_kind
                        == PGY_COLLECTION_EFFECT_OWNED_STRING_PUSH
                    || inst->collection_ownership_effect_kind
                        == PGY_COLLECTION_EFFECT_SHALLOW_MUTATION
                    || inst->collection_ownership_effect_kind
                        == PGY_COLLECTION_EFFECT_OWNED_STRING_SET
                    || inst->collection_ownership_effect_kind
                        == PGY_COLLECTION_EFFECT_OWNED_STRING_POP)) {
                return true;
            }
        }
    }
    return false;
}

/* `x = value` replaces the value bound to x. Straight-line code lowers it to
 * MIR_INST_ASSIGN, which carries no binding identity; under a branch or loop
 * the same statement is the SSA version DEF of x. Any instruction sourced at
 * an assignment whose target is x, and any DEF of x sourced at an assignment,
 * is read as a rebind of x, so a fault in its shape fails closed instead of
 * hiding the rebind from the transition state. */
bool
mir_collection_rebind_source(const MIRInstruction *inst,
                             uint32_t binding_syntax_id)
{
    ASTNode *target;

    if (inst == NULL || binding_syntax_id == 0 || inst->ast == NULL
        || inst->ast->type != AST_ASSIGNMENT)
        return false;
    target = ast_assignment_target(inst->ast);
    return (target != NULL && target->type == AST_IDENTIFIER
            && ast_identifier_binding_syntax_id(target) == binding_syntax_id)
        || (inst->kind == MIR_INST_DEF
            && inst->binding_syntax_id == binding_syntax_id);
}

/* Only the exact statement qualifies: a plain `=` to the binding whose
 * instruction carries that statement's own target and value. Returns the
 * assigned value, or NULL for any other shape. Both transition owners read
 * a rebind through it: the empty-birth state machine below and the owned
 * local view (mir_collection_validate_owned_local_transitions). */
const ASTNode *
mir_collection_rebind_value(const MIRInstruction *inst,
                            uint32_t binding_syntax_id)
{
    const ASTNode *place = NULL;
    const ASTNode *value = NULL;
    ASTNode *target;

    if (!mir_collection_rebind_source(inst, binding_syntax_id)
        || inst->source_node_type != AST_ASSIGNMENT
        || inst->source_stable_id != ast_node_stable_id(inst->ast)
        || ast_assignment_operation(inst->ast) != AST_ASSIGN_SET
        || inst->requires_source_local_decl_emit
        || inst->has_collection_ownership_receipt)
        return NULL;
    if (inst->kind == MIR_INST_DEF
        && inst->binding_syntax_id == binding_syntax_id) {
        place = inst->expr1;
        value = inst->expr0;
    } else if (inst->kind == MIR_INST_ASSIGN
               && inst->binding_syntax_id == 0) {
        place = inst->expr0;
        value = inst->expr1;
    }
    target = ast_assignment_target(inst->ast);
    if (place == NULL || place != target || target->type != AST_IDENTIFIER
        || ast_identifier_binding_syntax_id(target) != binding_syntax_id
        || value == NULL || value != ast_assignment_value(inst->ast))
        return NULL;
    return value;
}

/* The old value is abandoned, not released. A `[]` value is a fresh empty
 * array, as at the birth. Any other value has elements no fact of this
 * binding describes, so the binding becomes REBOUND (see
 * mir_collection_transition_apply). The semantic owner reads the statement
 * the same way (semantic_collection_ownership_rebind_binding). */
bool
mir_collection_rebind_apply(const MIRInstruction *inst,
                            uint32_t binding_syntax_id,
                            MIRCollectionTransitionState *state)
{
    const ASTNode *value;

    if (state == NULL || *state == MIR_COLLECTION_STATE_BOTTOM
        || (*state & MIR_COLLECTION_STATE_UNBORN) != 0)
        return false;
    value = mir_collection_rebind_value(inst, binding_syntax_id);
    if (value == NULL)
        return false;
    *state = value->type == AST_ARRAY_LITERAL
            && ast_array_literal_count(value) == 0
        ? MIR_COLLECTION_STATE_EMPTY : MIR_COLLECTION_STATE_REBOUND;
    return true;
}

bool
mir_collection_empty_birth_ready(const MIRRoutine *routine,
                                 const MIRInstruction *inst,
                                 const MIRCollectionOwnershipFact *fact)
{
    const MIRSourceLocalType *local =
        mir_routine_source_local_type_fact_by_binding_syntax_id(
            routine, fact->binding_syntax_id);
    return local != NULL && local->type_name != NULL
        && strcmp(local->type_name, "Array<String>") == 0
        && inst->kind == MIR_INST_DEF
        && inst->requires_source_local_decl_emit
        && inst->binding_syntax_id == fact->binding_syntax_id
        && inst->source_stable_id == fact->binding_syntax_id
        && inst->ast != NULL && inst->ast->type == AST_LET_DECL
        && ast_node_stable_id(inst->ast) == fact->binding_syntax_id
        && inst->expr0 == ast_let_initializer(inst->ast)
        && inst->expr1 != NULL && inst->expr1 == ast_let_type(inst->ast)
        && inst->expr0 != NULL && inst->expr0->type == AST_ARRAY_LITERAL
        && ast_array_literal_count(inst->expr0) == 0
        && ast_node_stable_id(inst->expr0) == fact->origin_syntax_id;
}

bool
mir_collection_transition_apply(const MIRInstruction *inst,
                                MIRCollectionTransitionState *state)
{
    PgyCollectionOwnershipEffectKind kind;

    if (inst == NULL || state == NULL
        || *state == MIR_COLLECTION_STATE_BOTTOM
        || !inst->has_collection_ownership_receipt)
        return false;
    kind = (PgyCollectionOwnershipEffectKind)
        inst->collection_ownership_effect_kind;
    /* Once a path may hold a REBOUND value, the binding is never deep
     * released again: DROP, owned SET and owned POP are refused, and the
     * cleanup owner issues no release for a binding with a second
     * definition. A store then adds an element nobody frees, whatever the
     * other live paths held, and the value stays REBOUND. */
    if ((*state & MIR_COLLECTION_STATE_REBOUND) != 0) {
        if ((kind != PGY_COLLECTION_EFFECT_OWNED_STRING_PUSH
                && kind != PGY_COLLECTION_EFFECT_SHALLOW_MUTATION)
            || (*state & ~(MIR_COLLECTION_STATE_EMPTY
                           | MIR_COLLECTION_STATE_BORROWED
                           | MIR_COLLECTION_STATE_OWNED
                           | MIR_COLLECTION_STATE_REBOUND)) != 0)
            return false;
        *state = MIR_COLLECTION_STATE_REBOUND;
        return true;
    }
    switch (kind) {
    case PGY_COLLECTION_EFFECT_OWNED_STRING_PUSH:
        if ((*state & ~(MIR_COLLECTION_STATE_EMPTY
                        | MIR_COLLECTION_STATE_OWNED)) != 0)
            return false;
        *state = MIR_COLLECTION_STATE_OWNED;
        return true;
    case PGY_COLLECTION_EFFECT_SHALLOW_MUTATION:
        if ((*state & ~(MIR_COLLECTION_STATE_EMPTY
                        | MIR_COLLECTION_STATE_BORROWED)) != 0)
            return false;
        *state = MIR_COLLECTION_STATE_BORROWED;
        return true;
    case PGY_COLLECTION_EFFECT_DROP:
        if ((*state & ~(MIR_COLLECTION_STATE_EMPTY
                        | MIR_COLLECTION_STATE_OWNED)) != 0)
            return false;
        *state = MIR_COLLECTION_STATE_RETIRED;
        return true;
    case PGY_COLLECTION_EFFECT_OWNED_STRING_SET:
        /* ArraySetOwnedString checks the index before it clones or retires an
         * element.  Therefore an EMPTY alternative cannot return from this
         * instruction; on every continuing path the replaced element was
         * already owned.  This also lets a loop-carried EMPTY|OWNED join
         * refine to OWNED without treating a borrowed or retired path as an
         * ownership grant. */
        if ((*state & ~(MIR_COLLECTION_STATE_EMPTY
                        | MIR_COLLECTION_STATE_OWNED)) != 0)
            return false;
        *state = MIR_COLLECTION_STATE_OWNED;
        return true;
    case PGY_COLLECTION_EFFECT_OWNED_STRING_POP:
        if (*state != MIR_COLLECTION_STATE_OWNED)
            return false;
        return true;
    default:
        return false;
    }
}

bool
mir_collection_transition_error(const MIRRoutine *routine,
                                char **error_message,
                                uint32_t binding_syntax_id,
                                const char *stage)
{
    if (error_message != NULL) {
        const MIRSourceLocalType *local = mir_routine_source_local_type_fact_by_binding_syntax_id(
            routine, binding_syntax_id);
        char detail[512];
        snprintf(detail, sizeof(detail),
            "MIR collection ownership transition is invalid "
            "(routine=%s binding=%u local=%s stage=%s)",
            routine != NULL && routine->name != NULL
                ? routine->name : "<unknown>",
            binding_syntax_id,
            local != NULL && local->name != NULL
                ? local->name : "<unknown>",
            stage != NULL ? stage : "unknown");
        *error_message = pergyra_strdup(detail);
    }
    return false;
}

bool
mir_collection_transition_apply_error(const MIRRoutine *routine,
                                      char **error_message,
                                      uint32_t binding_syntax_id,
                                      size_t block_id,
                                      size_t instruction_id,
                                      const MIRInstruction *inst,
                                      MIRCollectionTransitionState state,
                                      const char *stage)
{
    if (error_message != NULL) {
        const MIRSourceLocalType *local =
            mir_routine_source_local_type_fact_by_binding_syntax_id(
                routine, binding_syntax_id);
        const char *call = mir_collection_call_name(inst);
        const ASTNode *site = inst != NULL && inst->expr0 != NULL
            ? inst->expr0 : (inst != NULL ? inst->ast : NULL);
        char detail[768];
        snprintf(detail, sizeof(detail),
            "MIR collection ownership transition is invalid "
            "(routine=%s binding=%u local=%s stage=%s"
            " block=%zu instruction=%zu state=%u effect=%u call=%s"
            " source=%u receiver=%u effect_source=%u line=%u column=%u"
            " path=%s)",
            routine != NULL && routine->name != NULL
                ? routine->name : "<unknown>",
            binding_syntax_id,
            local != NULL && local->name != NULL
                ? local->name : "<unknown>",
            stage != NULL ? stage : "unknown",
            block_id, instruction_id, (unsigned)state,
            inst != NULL
                ? inst->collection_ownership_effect_kind : 0,
            call != NULL ? call : "<unknown>",
            inst != NULL ? inst->source_stable_id : 0,
            inst != NULL
                ? inst->collection_ownership_receiver_binding_id : 0,
            inst != NULL
                ? inst->collection_ownership_source_binding_id : 0,
            site != NULL ? site->line : 0,
            site != NULL ? site->column : 0,
            site != NULL && site->origin_path != NULL
                ? site->origin_path : "<unknown>");
        *error_message = pergyra_strdup(detail);
    }
    return false;
}
