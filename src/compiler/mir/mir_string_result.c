/* A mixed Result need not clone its borrowed paths. Carry just the fresh
 * allocation, on the edge that produced it, to a proven final match read. */
#include "mir_string_result.h"
#include "mir_branch_source_facts.h"
#include "mir_liveness_dce.h"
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

static bool is_read_statement(const MIRRoutine *r, const MIRInstruction *inst)
{
    const ASTNode *call = inst->expr0;
    uint32_t kind;
    return inst->kind == MIR_INST_STMT && call && call->type == AST_CALL &&
        ast_call_semantic_callee_builtin_kind(call, &kind) &&
        (kind == BUILTIN_LOG || kind == BUILTIN_PRINT || kind == BUILTIN_LOG_RAW) &&
        ast_call_arg_count(call) == 1 && reads_only(r, ast_call_argument(call, 0));
}

static bool final_reads(const MIRRoutine *r, const MIRBasicBlock *block)
{
    if (block->predecessor_count != 1 || block->has_succ_false ||
        !block->instruction_count || block->is_cleanup) return false;
    for (size_t i = 0; i < block->instruction_count; i++) {
        const MIRInstruction *inst = &block->instructions[i];
        if (inst->kind == MIR_INST_RETURN)
            return i + 1 == block->instruction_count &&
                (!inst->expr0 || ((site(r, inst->expr0) & PGY_STRING_SCALAR) &&
                    reads_only(r, inst->expr0)));
        if (!is_read_statement(r, inst)) return false;
    }
    if (!block->has_succ_true || block->succ_true >= r->block_count) return false;
    const MIRBasicBlock *exit = &r->blocks[block->succ_true];
    return exit->instruction_count == 1 && exit->instructions[0].kind == MIR_INST_RETURN &&
           !exit->instructions[0].expr0;
}

/* Only the ephemeral match subject, with one unguarded Ok and Err test.
 * A binding, forwarding arm, guard, storing call, or extra use stays outside
 * this contract. No spelling of a generated subject participates. */
static MIRBasicBlock *last_match_read(MIRRoutine *r, const MIRInstruction *def)
{
    if (!def->ast || def->ast->type != AST_LET_DECL ||
        !def->ast->data.let_decl.is_match_subject || !def->result_name) return NULL;
    int index = mir_find_value_summary(r, def->result_name);
    if (index < 0 || r->value_summaries[index].used_by_phi ||
        r->value_summaries[index].use_count != 2) return NULL;
    MIRBasicBlock *ok = NULL;
    bool err = false;
    for (size_t i = 0; i < r->block_count; i++) {
        MIRBasicBlock *b = &r->blocks[i];
        if (!b->is_reachable || !b->instruction_count) continue;
        const MIRInstruction *test = &b->instructions[b->instruction_count - 1];
        if (test->kind != MIR_INST_BRANCH || test->branch_shape != MIR_BRANCH_MATCH_CASE ||
            test->match_subject_family != PGY_MATCH_SUBJECT_RESULT ||
            test->use_count != 1 || strcmp(test->uses[0], def->result_name) != 0 ||
            test->match_case_guard || mir_instruction_match_pattern_count(test) != 1 ||
            !b->has_succ_true || b->succ_true >= r->block_count) continue;
        const ASTNode *pattern = mir_instruction_match_pattern_at(test, 0);
        if (!pattern || pattern->type != AST_CALL) return NULL;
        const ASTNode *target = ast_call_callee(pattern);
        if (!target || target->type != AST_IDENTIFIER) return NULL;
        PgyMatchVariantKind kind = pgy_match_variant_lookup(ast_identifier_name(target));
        if (kind == PGY_MATCH_VARIANT_ERR) err = true;
        if (kind == PGY_MATCH_VARIANT_OK) {
            const MIRMatchBindingTypeFact *binding =
                mir_routine_match_binding_type_fact(r, test->source_stable_id, 0);
            if (!binding || !binding->binding_syntax_id || binding->binding_count != 1)
                return NULL;
            ok = &r->blocks[b->succ_true];
        }
    }
    return err && ok && final_reads(r, ok) ? ok : NULL;
}

static bool plain_function(const MIRRoutine *r)
{
    return r->kind == MIR_SCOPE_FUNCTION && r->ast && r->ast->type == AST_FUNC_DECL &&
        !r->ast->is_async_decl && r->has_signature && !r->generic_param_count &&
        !r->is_action_like && !r->used_non_cfg_body_fallback && r->has_use_def_summary;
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
    MIRRoutineInventory inventory;
    mir_routine_inventory_from_program(program, &inventory);
    for (size_t k = 0; k < program->routine_count; k++) {
        MIRRoutine *r = &program->routines[k];
        if (!plain_function(r)) continue;
        for (size_t i = 0; i < r->block_count; i++) {
            MIRBasicBlock *b = &r->blocks[i];
            if (!b->is_reachable || b->instruction_count < 2) continue;
            MIRInstruction *def = &b->instructions[b->instruction_count - 2];
            const MIRInstruction *branch = &b->instructions[b->instruction_count - 1];
            if (def->kind != MIR_INST_DEF || !def->expr0 || def->expr0->type != AST_CALL ||
                branch->kind != MIR_INST_BRANCH || branch->branch_shape != MIR_BRANCH_MATCH_CASE ||
                branch->match_subject_family != PGY_MATCH_SUBJECT_RESULT)
                continue;
            uint32_t id = ast_call_semantic_callee_decl_id(def->expr0);
            if (!id || ast_call_semantic_callee_value_binding_id(def->expr0)) continue;
            MIRBasicBlock *last = last_match_read(r, def);
            if (!last) continue;
            MIRRoutineSourceLookup found =
                mir_routine_inventory_find_unique_by_source_syntax_id(&inventory, id);
            if (found.status != MIR_ROUTINE_SOURCE_LOOKUP_UNIQUE) continue;
            MIRRoutine *callee = &program->routines[found.routine - program->routines];
            if (!publish_returns(callee)) continue;
            def->string_receipt_callee = id;
            r->uses_string_receipt = true;
            last->consumes_string_receipt = true;
        }
    }
}
