#include "mir_call_fact.h"
#include "mir_resource_runtime_population.h"

#include <stdlib.h>
#include <string.h>

#include "../../common/string_compat.h"
#include "../../parser/ast_api.h"
#include "../../semantic/lifecycle_state.h"
#include "../../semantic/builtin_kind.h"
#include "mir_type_helpers.h"
#include "mir_abi_layout.h"
#include "mir_nominal_abi_layout.h"
#include "mir_base_helpers.h"

const MIRRoutine *mir_direct_callee(const MIRRoutine *r, const ASTNode *call)
{
    if (!r || !r->program || !call || call->type != AST_CALL) return NULL;
    uint32_t id = ast_call_semantic_callee_decl_id(call);
    if (!id || ast_call_semantic_callee_value_binding_id(call)) return NULL;
    MIRRoutineInventory inventory;
    mir_routine_inventory_from_program(r->program, &inventory);
    MIRRoutineSourceLookup found =
        mir_routine_inventory_find_unique_by_source_syntax_id(&inventory, id);
    return found.status == MIR_ROUTINE_SOURCE_LOOKUP_UNIQUE ? found.routine : NULL;
}

bool mir_checked_stdlib_call(const ASTNode *call)
{
    uint32_t kind;
    if (call == NULL || call->type != AST_CALL || !ast_call_semantic_callee_is_stdlib(call))
        return false;
    const ASTNode *callee = ast_call_callee(call);
    return callee && callee->type == AST_IDENTIFIER && !ast_identifier_binding_syntax_id(callee) &&
        !ast_call_semantic_callee_decl_id(call) && !ast_call_semantic_callee_declared_callable(call) &&
        !ast_call_semantic_callee_value_binding_id(call) &&
        ast_call_semantic_callee_builtin_kind(call, &kind) && kind == BUILTIN_NOT_BUILTIN;
}

static void
mir_attach_text_builder_runtime_row(MIRInstruction *inst,
                                    const ASTNode *call)
{
    ASTNode *callee;
    const char *source_name;

    if (inst == NULL || call == NULL || call->type != AST_CALL)
        return;
    callee = ast_call_callee(call);
    if (callee == NULL || callee->type != AST_IDENTIFIER)
        return;
    source_name = ast_identifier_name(callee);
    inst->text_builder_runtime_row =
        mir_text_builder_runtime_row_by_source_name(source_name);
}

static void
mir_attach_lifecycle_guard_fact(MIRInstruction *inst, const ASTNode *stmt)
{
    ASTNode *callee;
    ASTNode *receiver = NULL;
    const LcGuardSite *guard;

    if (inst == NULL || stmt == NULL)
        return;
    guard = lc_guard_find(stmt);
    if (guard == NULL)
        return;
    inst->has_lifecycle_guard_fact = true;
    inst->lifecycle_guard_kind =
        guard->kind == LC_GUARD_CHECK
            ? MIR_LIFECYCLE_GUARD_CHECK
            : MIR_LIFECYCLE_GUARD_SET;
    inst->lifecycle_valid_mask = guard->valid_mask;
    inst->lifecycle_to_state = guard->to_state;
    if (stmt->type == AST_CALL) {
        callee = ast_call_callee(stmt);
        receiver = callee != NULL && callee->type == AST_MEMBER_ACCESS
            ? ast_member_object(callee)
            : NULL;
    }
    free(inst->lifecycle_receiver_name);
    free(inst->lifecycle_op);
    free(inst->lifecycle_subject);
    inst->lifecycle_receiver_name =
        receiver != NULL && receiver->type == AST_IDENTIFIER
            && ast_identifier_name(receiver) != NULL
                ? pergyra_strdup(ast_identifier_name(receiver))
                : NULL;
    inst->lifecycle_op = guard->op[0] != '\0'
        ? pergyra_strdup(guard->op)
        : NULL;
    inst->lifecycle_subject = guard->subject[0] != '\0'
        ? pergyra_strdup(guard->subject)
        : NULL;
}

/* The body statement this instruction runs. A defer body of n statements
 * becomes n instructions, so the row's part index selects the statement
 * whose facts and expression graph it carries (docs/205 F5). */
ASTNode *
mir_defer_part_statement(const MIRInstruction *inst)
{
    ASTNode *body;
    size_t   part;

    if (inst == NULL)
        return NULL;
    body = inst->expr0;
    if (body == NULL)
        return NULL;
    part = inst->defer_part_count > 0 ? inst->defer_part_index : 0;
    if (part >= ast_block_statement_count(body))
        return NULL;
    return ast_block_statement(body, part);
}

/* "Log", "Call", "Assign", or NULL for a statement this rung does not
 * carry; the MIR consumers rebuild the body from this routing. */
const char *
mir_defer_statement_routing(const ASTNode *stmt)
{
    ASTNode *callee;

    if (stmt == NULL)
        return NULL;
    if (stmt->type == AST_ASSIGNMENT)
        return "Assign";
    if (stmt->type != AST_CALL)
        return NULL;
    callee = ast_call_callee((ASTNode *)stmt);
    if (callee != NULL && callee->type == AST_IDENTIFIER
        && ast_identifier_name(callee) != NULL
        && strcmp(ast_identifier_name(callee), "Log") == 0
        && ast_call_arg_count((ASTNode *)stmt) == 1) {
        return "Log";
    }
    return "Call";
}

ASTNode *
mir_defer_log_expression_fact(const MIRInstruction *inst)
{
    ASTNode *stmt;

    if (inst == NULL || inst->arg0 == NULL
        || strcmp(inst->arg0, "Log") != 0)
        return NULL;
    stmt = mir_defer_part_statement(inst);
    return stmt != NULL && ast_call_arg_count(stmt) > 0
        ? ast_call_argument(stmt, 0)
        : NULL;
}

ASTNode *
mir_defer_call_expression_fact(const MIRInstruction *inst)
{
    ASTNode *stmt;

    if (inst == NULL || inst->arg0 == NULL
        || strcmp(inst->arg0, "Call") != 0)
        return NULL;
    stmt = mir_defer_part_statement(inst);
    return stmt != NULL && stmt->type == AST_CALL ? stmt : NULL;
}

/* An assignment body statement carries its value as the primary graph and
 * its target as the secondary one, like an ordinary assignment row. */
ASTNode *
mir_defer_assignment_value_fact(const MIRInstruction *inst)
{
    ASTNode *stmt;

    if (inst == NULL || inst->arg0 == NULL
        || strcmp(inst->arg0, "Assign") != 0)
        return NULL;
    stmt = mir_defer_part_statement(inst);
    return stmt != NULL && stmt->type == AST_ASSIGNMENT
        ? ast_assignment_value(stmt)
        : NULL;
}

ASTNode *
mir_defer_assignment_target_fact(const MIRInstruction *inst)
{
    ASTNode *stmt;

    if (inst == NULL || inst->arg0 == NULL
        || strcmp(inst->arg0, "Assign") != 0)
        return NULL;
    stmt = mir_defer_part_statement(inst);
    return stmt != NULL && stmt->type == AST_ASSIGNMENT
        ? ast_assignment_target(stmt)
        : NULL;
}

bool mir_instruction_executable_roots(const MIRRoutine *routine,
    const MIRInstruction *inst, ASTNode *roots[2], bool *resource_summary, char **error_message)
{
    if (routine == NULL || inst == NULL || roots == NULL) return false;
    if (resource_summary != NULL) *resource_summary = false;
    roots[0] = inst->kind == MIR_INST_BRANCH && inst->branch_shape == MIR_BRANCH_FOR_RANGE
        ? inst->expr1 : (inst->expr0 != NULL ? inst->expr0 : inst->expr1);
    roots[1] = NULL;
    if (inst->kind == MIR_INST_DEF && mir_instruction_source_is_assignment(inst)) {
        AstAssignmentOperation operation;
        if (mir_assignment_operation(inst, &operation) && operation != AST_ASSIGN_SET) {
            roots[0] = inst->expr1;
            roots[1] = inst->expr0;
        }
    }
    /* RIR summaries carry ABI/effect evidence, not another lexical evaluation. */
    if (inst->kind == MIR_INST_RESOURCE_OP && !mir_instruction_source_is_with_slot_claim(inst) &&
        !mir_instruction_source_is_with_slot_release(inst)) {
        roots[0] = NULL;
        if (resource_summary != NULL) *resource_summary = true;
        return true;
    }
    if (inst->kind == MIR_INST_ASSIGN || inst->kind == MIR_INST_LOOP_INIT) {
        if (inst->expr0 == NULL || inst->expr1 == NULL) {
            if (error_message != NULL && *error_message == NULL)
                *error_message = mir_strdup_fmt(
                    "MIR routine '%s' instruction[%zu] %s is missing MIR expression facts for SSA use edges",
                    routine->name != NULL ? routine->name : "(anonymous)", inst->id,
                    inst->kind == MIR_INST_ASSIGN ? "ASSIGN" : "LOOP_INIT");
            return false;
        }
        roots[0] = inst->expr0;
        roots[1] = inst->expr1;
    }
    if (inst->kind == MIR_INST_BRANCH && inst->branch_shape == MIR_BRANCH_MATCH_CASE)
        roots[1] = inst->match_case_guard;
    if (roots[1] == roots[0]) roots[1] = NULL;
    return true;
}

bool mir_instruction_evaluation_roots(const MIRRoutine *routine,
    const MIRInstruction *inst, ASTNode *roots[2])
{
    if (!mir_instruction_executable_roots(routine, inst, roots, NULL, NULL)) return false;
    if (inst->kind == MIR_INST_LOOP_INIT) roots[1] = NULL;
    if (inst->kind == MIR_INST_BRANCH && inst->branch_shape == MIR_BRANCH_FOR_IN)
        roots[0] = roots[1] = NULL;
    if (mir_instruction_source_is_defer_stmt(inst)) {
        if (inst->kind != MIR_INST_STMT || inst->ast == NULL || inst->ast->type != AST_DEFER_STMT ||
            inst->expr0 != ast_defer_body(inst->ast) || inst->expr0 == NULL ||
            inst->expr0->type != AST_BLOCK || inst->defer_part_count == 0 ||
            inst->defer_part_count != ast_block_statement_count(inst->expr0) ||
            inst->defer_part_index >= inst->defer_part_count) return false;
        roots[0] = mir_defer_part_statement(inst);
        roots[1] = NULL;
        if (roots[0] == NULL) return false;
    }
    return true;
}

void
mir_attach_statement_call_fact(MIRInstruction *inst, const ASTNode *stmt)
{
    if (inst == NULL || stmt == NULL)
        return;
    if (stmt->type == AST_DEFER_STMT) {
        ASTNode    *part;
        const char *routing;

        inst->expr0 = ast_defer_body(stmt);
        part = mir_defer_part_statement(inst);
        routing = mir_defer_statement_routing(part);
        if (routing != NULL)
            inst->arg0 = routing;
        if (part != NULL && part->type == AST_ASSIGNMENT
            && ast_assignment_operation(part) != AST_ASSIGN_SET)
            inst->name = mir_compound_assignment_opcode(ast_assignment_operation(part));
        mir_attach_text_builder_runtime_row(inst,
            part != NULL && part->type == AST_CALL ? part : NULL);
        return;
    }
    if (stmt->type == AST_LET_DECL) {
        inst->arg0 = ast_let_name(stmt);
        inst->expr0 = ast_let_initializer(stmt);
        inst->expr1 = ast_let_type(stmt);
        return;
    }
    if (stmt->type == AST_ASSIGNMENT) {
        ASTNode *target = ast_assignment_target(stmt);
        if (target != NULL
            && target->type == AST_IDENTIFIER)
            inst->arg0 = ast_identifier_name(target);
        if (inst->kind != MIR_INST_ASSIGN)
            inst->expr0 = ast_assignment_value(stmt);
        return;
    }
    if (stmt->type != AST_CALL)
    {
        switch (stmt->type) {
        case AST_SPAWN_EXPR:
        case AST_AWAIT_EXPR:
        case AST_CHANNEL_SEND:
        case AST_CHANNEL_RECV:
        case AST_EVENT_SUBSCRIBE:
        case AST_EVENT_UNSUBSCRIBE:
        case AST_EVENT_INVOKE:
        case AST_PARALLEL_BLOCK:
        case AST_ASYNC_BLOCK:
        case AST_UNSAFE_BLOCK:
        case AST_TRANSACTION_BLOCK:
            inst->expr0 = (ASTNode *)stmt;
            break;
        default:
            break;
        }
        return;
    }
    inst->expr0 = (ASTNode *)stmt;
    {
        uint32_t kind = 0;
        uint32_t receiver_binding_id = 0;
        uint32_t source_binding_id = 0;
        if (ast_call_semantic_collection_effect(
                stmt, &kind, &receiver_binding_id, &source_binding_id)) {
            inst->has_collection_ownership_receipt = true;
            inst->collection_ownership_effect_kind = kind;
            inst->collection_ownership_receiver_binding_id =
                receiver_binding_id;
            inst->collection_ownership_source_binding_id = source_binding_id;
        }
    }
    mir_attach_lifecycle_guard_fact(inst, stmt);
    if (ast_call_callee(stmt) == NULL
        || ast_call_callee(stmt)->type != AST_IDENTIFIER) {
        return;
    }
    inst->arg0 = ast_identifier_name(ast_call_callee(stmt));
    mir_attach_text_builder_runtime_row(inst, stmt);
}

static void
mir_attach_def_type_name_fact(MIRRoutine *routine,
                              MIRInstruction *inst,
                              ASTNode *type_node,
                              const ASTNode *source)
{
    const char *type_name;
    char *rendered = NULL;

    if (routine == NULL || inst == NULL)
        return;

    if (type_node != NULL) {
        if (type_node->type != AST_TYPE)
            return;
        rendered = mir_capture_type_name(type_node, NULL);
        type_name = rendered;
    } else if (source != NULL && source->type == AST_ASSIGNMENT &&
               ast_assignment_target(source) != NULL &&
               ast_assignment_target(source)->type == AST_IDENTIFIER) {
        // The checker resolved this exact lexical binding. Rejoining by name
        // would select an unrelated shadowed local in the routine inventory.
        type_name = ast_assignment_semantic_binding_type_name(source);
    } else {
        const char *local_name = inst->arg0 != NULL
            ? inst->arg0
            : inst->slot_anchor;

        /* An inferred let has no annotation node.  Carry the already-owned
         * routine local-type fact onto its DEF here so MIR consumers never
         * need a source-local compatibility read. */
        type_name = mir_routine_source_local_type_name(routine, local_name);
    }

    if (type_name == NULL)
        return;
    inst->abi_type_name = pgy_arena_strdup(&routine->scratch, type_name);
    if (inst->abi_type_name != NULL) {
        inst->type_layout = mir_program_abi_layout_for_type_name(
            routine->program, inst->abi_type_name);
        inst->abi_layout_id = mir_abi_layout_id(inst->type_layout);
    }
    free(rendered);
}

static void
mir_attach_def_resource_runtime_owner(MIRRoutine *routine,
                                      MIRInstruction *inst)
{
    if (routine == NULL || inst == NULL || inst->abi_type_name == NULL
        || (strncmp(inst->abi_type_name, "Slot<", 5) != 0
            && strncmp(inst->abi_type_name, "SecureSlot<", 11) != 0
            && strncmp(inst->abi_type_name, "DeviceSlot<", 11) != 0))
        return;
    (void)mir_materialize_resource_runtime_fact(routine, inst);
}

void
mir_attach_def_initializer_call_fact(MIRRoutine *routine,
                                     MIRInstruction *inst,
                                     const ASTNode *stmt)
{
    ASTNode *expr = NULL;

    if (inst == NULL || inst->kind != MIR_INST_DEF || stmt == NULL)
        return;
    if (stmt->type == AST_LET_DECL) {
        ASTNode *type_node = ast_let_type(stmt);
        expr = ast_let_initializer(stmt);
        inst->expr1 = type_node;
        mir_attach_def_type_name_fact(routine, inst, type_node, stmt);
        mir_attach_def_resource_runtime_owner(routine, inst);
        inst->requires_source_statement_emit = true;
        inst->requires_source_local_decl_emit = true;
    } else if (stmt->type == AST_ASSIGNMENT) {
        inst->expr1 = ast_assignment_target(stmt);
        expr = ast_assignment_value(stmt);
        mir_attach_def_type_name_fact(routine, inst, NULL, stmt);
        inst->requires_source_statement_emit = true;
    }
    if (expr != NULL && expr->type == AST_CHANNEL_RECV)
        inst->requires_channel_receive_statement_emit = true;
    inst->expr0 = expr;
    if (expr == NULL || expr->type != AST_CALL)
        return;
    if (ast_call_callee(expr) == NULL
        || ast_call_callee(expr)->type != AST_IDENTIFIER) {
        return;
    }
    inst->arg1 = ast_identifier_name(ast_call_callee(expr));
    mir_attach_text_builder_runtime_row(inst, expr);
}

void
mir_mark_select_receive_statement_emit(const MIRBasicBlock *block,
                                       MIRInstruction *inst)
{
    if (block == NULL
        || !block->is_select_case_body
        || inst == NULL
        || inst->kind != MIR_INST_DEF
        || !inst->requires_channel_receive_statement_emit
        || !mir_instruction_is_first_source_statement(inst)) {
        return;
    }
    inst->requires_select_receive_statement_emit = true;
}
