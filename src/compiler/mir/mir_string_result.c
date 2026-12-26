/* A mixed Result need not clone its borrowed paths. Carry just the fresh
 * allocation, on the edge that produced it, to a proven final match read. */
#include "mir_string_result.h"
#include "mir_branch_source_facts.h"
#include "mir_liveness_dce.h"
#include "mir_program_fact_validate.h"
#include "../../semantic/slot_summary.h"
#include "../../common/match_variant_policy.h"
#include "../../parser/ast_api.h"
#include "../../semantic/builtin_kind.h"
#include <string.h>

static unsigned site(const MIRRoutine *r, const ASTNode *node)
{
    return node ? pgy_string_site(r->program->string_lifetime, ast_node_stable_id(node)) : 0;
}

/* Only primitive operands reach built-in operators. A user overload that
 * returns a scalar may still retain its record argument. */
static bool reads_only(const MIRRoutine *r, const ASTNode *node)
{
    if (!node || !(site(r, node) & (PGY_STRING_SCALAR | PGY_STRING_VALUE)))
        return false;
    switch (node->type) {
    case AST_IDENTIFIER:
    case AST_BOOLEAN:
    case AST_NUMBER:
    case AST_STRING:
        return true;
    case AST_MEMBER_ACCESS:
        return ast_member_object(node) && ast_member_object(node)->type == AST_IDENTIFIER;
    case AST_BINARY:
        switch (ast_binary_operator(node).type) {
        case TOKEN_EQUAL: case TOKEN_NOT_EQUAL:
        case TOKEN_AND: case TOKEN_OR: case TOKEN_PLUS:
        case TOKEN_LESS: case TOKEN_LESS_EQUAL: case TOKEN_GREATER: case TOKEN_GREATER_EQUAL:
            return reads_only(r, ast_binary_left(node)) && reads_only(r, ast_binary_right(node));
        default:
            return false;
        }
    case AST_CALL: {
        uint32_t kind;
        return ast_call_semantic_callee_builtin_kind(node, &kind) &&
            kind == BUILTIN_STRING_LENGTH && ast_call_arg_count(node) == 1 &&
            reads_only(r, ast_call_argument(node, 0));
    }
    default:
        return false;
    }
}

static bool fresh_field(const MIRRoutine *r, const MIRBasicBlock *block,
                        const ASTNode *value)
{
    if (site(r, value) & PGY_STRING_HEAP) return true;
    if (!value || value->type != AST_IDENTIFIER || block->instruction_count < 2 ||
        !r->has_use_def_summary) return false;
    /* No intervening store or alias. SSA use counts alone may coalesce two
     * reads in one return, so siblings must also be storage-free reads. */
    const MIRInstruction *def = &block->instructions[block->instruction_count - 2];
    if (def->kind != MIR_INST_DEF || !def->binding_syntax_id ||
        def->binding_syntax_id != ast_identifier_binding_syntax_id(value) ||
        !(site(r, def->expr0) & PGY_STRING_HEAP)) return false;
    int i = mir_find_value_summary(r, def->result_name);
    if (i < 0) return false;
    const MIRValueSummary *uses = &r->value_summaries[i];
    return uses->use_count == 1 && uses->last_use_block == block->id &&
        !uses->used_by_phi && !uses->has_ast_reassignment && !uses->reaches_cleanup;
}

static const char *transferred_field(const MIRRoutine *r, const MIRBasicBlock *block)
{
    if (!block->is_reachable || !block->instruction_count) return NULL;
    const MIRInstruction *ret = &block->instructions[block->instruction_count - 1];
    if (ret->kind != MIR_INST_RETURN || !(site(r, ret->expr0) & PGY_STRING_RESULT_OK))
        return NULL;
    const ASTNode *payload = ast_call_argument(ret->expr0, 0);
    if (!(site(r, payload) & PGY_STRING_RECORD)) return NULL;
    const MIRDeclHeader *decl = mir_find_decl_header(r->program,
        ast_call_semantic_value_type_name(payload));
    if (!decl || !decl->source_syntax_id || !decl->field_metadata ||
        decl->source_syntax_id != ast_call_semantic_callee_decl_id(payload) ||
        decl->field_metadata_count != ast_call_arg_count(payload)) return NULL;
    const char *field = NULL;
    for (size_t i = 0; i < decl->field_metadata_count; i++) {
        const MIRDeclField *f = &decl->field_metadata[i];
        const ASTNode *arg = ast_call_argument(payload, i);
        if (!f->type_name || !f->name) return NULL;
        if (strcmp(f->type_name, "String") == 0) {
            if (field || !fresh_field(r, block, arg)) return NULL;
            field = f->name;
        } else if (!reads_only(r, arg)) return NULL;
    }
    return field;
}

static bool plain_function(const MIRRoutine *r)
{
    return r->kind == MIR_SCOPE_FUNCTION && r->ast && r->ast->type == AST_FUNC_DECL &&
        !r->ast->is_async_decl && r->has_signature && !r->generic_param_count &&
        !r->is_action_like && !r->used_non_cfg_body_fallback && r->has_use_def_summary;
}

static const MIRRoutine *direct_callee(const MIRRoutine *r, const ASTNode *call)
{
    uint32_t id = ast_call_semantic_callee_decl_id(call);
    if (!id || ast_call_semantic_callee_value_binding_id(call)) return NULL;
    MIRRoutineInventory inventory;
    mir_routine_inventory_from_program(r->program, &inventory);
    MIRRoutineSourceLookup found =
        mir_routine_inventory_find_unique_by_source_syntax_id(&inventory, id);
    return found.status == MIR_ROUTINE_SOURCE_LOOKUP_UNIQUE ? found.routine : NULL;
}

/* A Void call can still hand the String to an external sink. Every String
 * actual needs its own admitted, non-escaping formal. No argument reordering,
 * implicit receiver, callback or mutable output may bypass the proof. */
static bool declared_reader(const MIRRoutine *r, const ASTNode *call)
{
    const ASTNode *target = ast_call_callee(call);
    if (!r->program->has_function_param_flow_facts || !target ||
        target->type != AST_IDENTIFIER) return false;
    const MIRRoutine *fn = direct_callee(r, call);
    if (!fn || !plain_function(fn) || !fn->hir_routine || fn->owner_name ||
        !fn->return_type_name || strcmp(fn->return_type_name, "Void") != 0 ||
        fn->param_count != ast_call_arg_count(call) || !fn->param_type_names ||
        !fn->param_abi_facts || !mir_validate_function_param_flow_summaries(fn, NULL))
        return false;
    bool saw_string = false;
    for (size_t i = 0; i < fn->param_count; i++) {
        const MIRParamAbiFact *abi = &fn->param_abi_facts[i];
        const ASTNode *arg = ast_call_argument(call, i);
        if (ast_call_argument_name(call, i) || !reads_only(r, arg) ||
            !fn->param_type_names[i] || abi->resource_kind != MIR_PARAM_RESOURCE_NONE ||
            (abi->carriage != MIR_PARAM_CARRIAGE_VALUE &&
             abi->carriage != MIR_PARAM_CARRIAGE_READONLY_REF)) return false;
        if (site(r, arg) & PGY_STRING_SCALAR) continue;
        if (strcmp(fn->param_type_names[i], "String") != 0) return false;
        bool read = false;
        for (size_t p = 0; p < fn->function_param_flow_summary_count; p++) {
            const MIRFunctionParamFlowSummary *row = &fn->function_param_flow_summaries[p];
            if (row->parameter_index == i) read = !(row->mask & ~SLOT_PARAM_SUMMARY_READ);
        }
        if (!read) return false;
        saw_string = true;
    }
    return saw_string;
}

static bool is_read_statement(const MIRRoutine *r, const MIRInstruction *inst)
{
    const ASTNode *call = inst->expr0;
    uint32_t kind;
    if (inst->kind != MIR_INST_STMT || !call || call->type != AST_CALL ||
        inst->defer_part_count) return false;
    if (site(r, call) & PGY_STRING_COPY_INPUT)
        return ast_call_arg_count(call) == 2 &&
            ast_call_argument(call, 0)->type == AST_IDENTIFIER &&
            reads_only(r, ast_call_argument(call, 1));
    if (ast_call_semantic_callee_decl_id(call)) return declared_reader(r, call);
    return ast_call_semantic_callee_builtin_kind(call, &kind) &&
        (kind == BUILTIN_LOG || kind == BUILTIN_PRINT || kind == BUILTIN_LOG_RAW) &&
        ast_call_arg_count(call) == 1 && reads_only(r, ast_call_argument(call, 0));
}

static bool scalar_read(const MIRRoutine *r, const ASTNode *expr)
{
    return (site(r, expr) & PGY_STRING_SCALAR) && reads_only(r, expr);
}

/* In a non-returning arm, require one exit to the match continuation.
 * Admit only forward edges and joins whose inputs are all in this arm.
 * A loop, store of the payload, deferred use or unknown call cannot borrow
 * this receipt. Block numbering is only a topological bound: every edge
 * and predecessor is checked against the actual CFG. */
static MIRBasicBlock *last_read(MIRRoutine *r, size_t first, size_t join)
{
    if (first >= r->block_count || r->blocks[first].predecessor_count != 1)
        return NULL;
    size_t end = first;
    for (size_t i = first; i <= end; i++) {
        MIRBasicBlock *b = &r->blocks[i];
        if (!b->is_reachable || b->is_cleanup || b->is_pin_region ||
            b->has_cleanup_succ || b->has_rollback_succ || b->has_invalidation_succ)
            return NULL;
        if (i > first) {
            if (!b->predecessor_count) return NULL;
            for (size_t p = 0; p < b->predecessor_count; p++)
                if (b->predecessors[p] < first || b->predecessors[p] >= i) return NULL;
        }
        for (size_t j = 0; j < b->instruction_count; j++) {
            const MIRInstruction *inst = &b->instructions[j];
            if (inst->kind == MIR_INST_RETURN)
                return i == first && i == end && j + 1 == b->instruction_count &&
                    (!inst->expr0 || scalar_read(r, inst->expr0)) ? b : NULL;
            if (inst->kind == MIR_INST_DEF && scalar_read(r, inst->expr0)) continue;
            if (inst->kind == MIR_INST_BRANCH && inst->branch_shape == MIR_BRANCH_EXPR &&
                j + 1 == b->instruction_count && scalar_read(r, inst->expr0)) continue;
            if (!is_read_statement(r, inst)) return NULL;
        }
        if (!b->has_succ_true || b->succ_true >= r->block_count) return NULL;
        if (b->succ_true == join)
            return i == end && !b->has_succ_false ? b : NULL;
        if (b->succ_true <= i) return NULL;
        if (b->succ_true > end) end = b->succ_true;
        if (b->has_succ_false) {
            if (b->succ_false <= i || b->succ_false == join ||
                b->succ_false >= r->block_count) return NULL;
            if (b->succ_false > end) end = b->succ_false;
        }
    }
    return NULL;
}

/* A synthesized subject is evaluated exactly once. Follow the two tests
 * in dispatch order, using the checked family before interpreting variants. */
static MIRBasicBlock *last_match_read(MIRRoutine *r, const MIRInstruction *def,
    const MIRBasicBlock *dispatch, PgyMatchSubjectFamily family)
{
    if (!def->ast || def->ast->type != AST_LET_DECL ||
        !def->ast->data.let_decl.is_match_subject || !def->result_name) return NULL;
    int index = mir_find_value_summary(r, def->result_name);
    if (index < 0 || r->value_summaries[index].used_by_phi ||
        r->value_summaries[index].use_count != 2) return NULL;
    size_t success = SIZE_MAX;
    bool failure = false;
    for (unsigned i = 0; i < 2; i++) {
        if (!dispatch->is_reachable || !dispatch->instruction_count ||
            !dispatch->has_succ_true || !dispatch->has_succ_false ||
            dispatch->succ_true >= r->block_count || dispatch->succ_false >= r->block_count)
            return NULL;
        const MIRInstruction *test = &dispatch->instructions[dispatch->instruction_count - 1];
        if (test->kind != MIR_INST_BRANCH || test->branch_shape != MIR_BRANCH_MATCH_CASE ||
            test->match_subject_family != (int)family || test->use_count != 1 ||
            strcmp(test->uses[0], def->result_name) != 0 || test->match_case_guard ||
            mir_instruction_match_pattern_count(test) != 1) return NULL;
        const ASTNode *pattern = mir_instruction_match_pattern_at(test, 0);
        if (!pattern) return NULL;
        const ASTNode *target = pattern->type == AST_CALL ? ast_call_callee(pattern) : pattern;
        if (!target || target->type != AST_IDENTIFIER) return NULL;
        PgyMatchVariantKind kind = pgy_match_variant_lookup(ast_identifier_name(target));
        if (kind == (family == PGY_MATCH_SUBJECT_RESULT
                ? PGY_MATCH_VARIANT_ERR : PGY_MATCH_VARIANT_NONE_CTOR)) failure = true;
        if (kind == (family == PGY_MATCH_SUBJECT_RESULT
                ? PGY_MATCH_VARIANT_OK : PGY_MATCH_VARIANT_SOME)) {
            const MIRMatchBindingTypeFact *binding =
                mir_routine_match_binding_type_fact(r, test->source_stable_id, 0);
            if (!binding || !binding->binding_syntax_id || binding->binding_count != 1)
                return NULL;
            success = dispatch->succ_true;
        }
        dispatch = &r->blocks[dispatch->succ_false];
    }
    return failure && success != SIZE_MAX ? last_read(r, success, dispatch->id) : NULL;
}

static bool publish_returns(MIRRoutine *r)
{
    if (r->produces_string_receipt) return true;
    if (!plain_function(r) || !r->return_type_name) return false;
    for (size_t i = 0; i < r->param_count; i++) {
        if (!r->params || !r->param_abi_facts || !r->param_callable_sigs ||
            !r->params[i] || !r->params[i]->name ||
            r->param_abi_facts[i].carriage != MIR_PARAM_CARRIAGE_VALUE ||
            r->param_abi_facts[i].resource_kind != MIR_PARAM_RESOURCE_NONE ||
            r->param_callable_sigs[i].is_callable) return false;
    }
    for (size_t i = 0; i < r->block_count; i++) {
        MIRBasicBlock *block = &r->blocks[i];
        block->string_receipt_field = transferred_field(r, block);
        if (block->string_receipt_field) r->produces_string_receipt = true;
    }
    return r->produces_string_receipt;
}

void mir_plan_string_result_releases(MIRProgram *program)
{
    for (size_t k = 0; k < program->routine_count; k++) {
        MIRRoutine *r = &program->routines[k];
        if (!plain_function(r)) continue;
        for (size_t i = 0; i < r->block_count; i++) {
            MIRBasicBlock *b = &r->blocks[i];
            if (!b->is_reachable || b->instruction_count < 2) continue;
            MIRInstruction *def = &b->instructions[b->instruction_count - 2];
            const MIRInstruction *branch = &b->instructions[b->instruction_count - 1];
            if (def->kind != MIR_INST_DEF || !def->expr0 || def->expr0->type != AST_CALL ||
                branch->kind != MIR_INST_BRANCH || branch->branch_shape != MIR_BRANCH_MATCH_CASE)
                continue;
            bool option = branch->match_subject_family == PGY_MATCH_SUBJECT_OPTION &&
                (site(r, def->expr0) & PGY_STRING_OPTION_HEAP);
            if (!option && branch->match_subject_family != PGY_MATCH_SUBJECT_RESULT) continue;
            MIRBasicBlock *last = last_match_read(r, def, b, branch->match_subject_family);
            if (!last) continue;
            if (option) {
                def->string_receipt_option = true;
            } else {
                const MIRRoutine *found = direct_callee(r, def->expr0);
                if (!found) continue;
                MIRRoutine *callee = &program->routines[found - program->routines];
                if (!publish_returns(callee)) continue;
                def->string_receipt_callee = callee->source_syntax_id;
            }
            r->uses_string_receipt = true;
            last->consumes_string_receipt = true;
        }
    }
}
