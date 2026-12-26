/* A mixed Result need not clone its borrowed paths. Carry just the fresh
 * allocation, on the edge that produced it, to a proven final match read. */
#include "mir_string_result.h"
#include "mir_call_fact.h"
#include "mir_loop_collection_cleanup.h"
#include "../hir/hir_cfg.h"
#include "mir_source_local_type_shape.h"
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
    case AST_MEMBER_ACCESS: {
        const ASTNode *base = ast_member_object(node);
        while (base && base->type == AST_MEMBER_ACCESS) base = ast_member_object(base);
        return base && base->type == AST_IDENTIFIER;
    }
    case AST_ARRAY_ACCESS: {
        const ASTNode *base = ast_array_access_array(node);
        return base && base->type == AST_IDENTIFIER && reads_only(r, ast_array_access_index(node));
    }
    case AST_UNARY:
        return ast_unary_operator(node).type == TOKEN_NOT && reads_only(r, ast_unary_operand(node));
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
        if (mir_checked_stdlib_call(node) && (site(r, node) & PGY_STRING_SCALAR) &&
            ast_call_arg_count(node) && ast_call_argument(node, 0)->type == AST_IDENTIFIER) {
            const char *name = ast_identifier_name(ast_call_callee(node));
            if (name && !strcmp(name, "MapSize")) return ast_call_arg_count(node) == 1;
            if (name && !strcmp(name, "MapHas")) return ast_call_arg_count(node) == 2 &&
                reads_only(r, ast_call_argument(node, 1));
        }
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
        if (!f->type_name || !f->name || ast_call_argument_name(payload, i)) return NULL;
        if (strcmp(f->type_name, "String") == 0) {
            if (field || !fresh_field(r, block, arg)) return NULL;
            field = f->name;
        } else if (!reads_only(r, arg) && !(site(r, arg) & PGY_STRING_INERT_VALUE) &&
            !(arg && arg->type == AST_MEMBER_ACCESS && ast_member_object(arg) &&
              ast_member_object(arg)->type == AST_IDENTIFIER) &&
            !(arg && arg->type == AST_IDENTIFIER && !ast_identifier_binding_syntax_id(arg) &&
              strncmp(f->type_name, "Option<", 7) == 0 && ast_identifier_name(arg) &&
              pgy_match_variant_lookup(ast_identifier_name(arg)) == PGY_MATCH_VARIANT_NONE_CTOR)) return NULL;
    }
    return field;
}

static bool plain_function(const MIRRoutine *r)
{
    return r->kind == MIR_SCOPE_FUNCTION && r->ast && r->ast->type == AST_FUNC_DECL &&
        !r->ast->is_async_decl && r->has_signature && !r->generic_param_count &&
        !r->is_action_like && !r->used_non_cfg_body_fallback && r->has_use_def_summary;
}

/* A Void call can still hand the String to an external sink. Every String
 * actual needs its own admitted, non-escaping formal. No argument reordering,
 * implicit receiver, callback or mutable output may bypass the proof. */
static bool declared_reader(const MIRRoutine *r, const ASTNode *call)
{
    const ASTNode *target = ast_call_callee(call);
    if (!r->program->has_function_param_flow_facts || !target ||
        target->type != AST_IDENTIFIER) return false;
    const MIRRoutine *fn = mir_direct_callee(r, call);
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
        (kind == BUILTIN_LOG || kind == BUILTIN_PRINT || kind == BUILTIN_LOG_RAW || kind == BUILTIN_EXIT) &&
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

static bool receipt_signature(const MIRRoutine *r)
{
    if (!plain_function(r) || !r->source_syntax_id || !r->return_type_name || r->owner_name ||
        r->return_callable_sig.is_callable) return false;
    for (size_t i = 0; i < r->param_count; i++) {
        if (!r->params || !r->param_abi_facts || !r->param_callable_sigs ||
            !r->params[i] || !r->params[i]->name ||
            r->param_abi_facts[i].carriage != MIR_PARAM_CARRIAGE_VALUE ||
            r->param_abi_facts[i].resource_kind != MIR_PARAM_RESOURCE_NONE ||
            r->param_callable_sigs[i].is_callable) return false;
    }
    return true;
}

/* MapGet is a loan. Only the final read of an admitted private table
 * can be detached, and only by a routine with a receipt channel. */
uint32_t mir_string_return_map_binding(const MIRRoutine *r, const MIRInstruction *ret)
{
    if (!ret || ret->kind != MIR_INST_RETURN || ret->defer_part_count ||
        !receipt_signature(r) || strcmp(r->return_type_name, "String")) return 0;
    const ASTNode *call = ret->expr0;
    if (call && call->type == AST_IDENTIFIER) {
        const MIRInstruction *def = mir_immediate_return_binding(r, ret);
        if (!def) return 0;
        call = def->expr0;
    }
    if (!mir_checked_stdlib_call(call) || ast_call_arg_count(call) != 2 ||
        !(site(r, call) & PGY_STRING_VALUE) ||
        strcmp(ast_identifier_name(ast_call_callee(call)), "MapGet")) return 0;
    const ASTNode *receiver = ast_call_argument(call, 0);
    return receiver && receiver->type == AST_IDENTIFIER ?
        ast_identifier_binding_syntax_id(receiver) : 0;
}

static bool intrinsic(const ASTNode *n, uint32_t expected)
{
    uint32_t kind;
    return n && n->type == AST_CALL && ast_call_semantic_callee_builtin_kind(n, &kind)
        && kind == expected && !ast_call_semantic_callee_decl_id(n) &&
        !ast_call_semantic_callee_value_binding_id(n);
}

static bool transfer_summary(const MIRRoutine *fn, size_t p, unsigned allowed)
{
    if (!fn || !plain_function(fn) || fn->owner_name || !fn->param_abi_facts ||
        !fn->params || p >= fn->param_count || !fn->params[p] ||
        (fn->params[p]->mode != PARAM_MODE_DEFAULT && fn->params[p]->mode != PARAM_MODE_REF) ||
        fn->param_abi_facts[p].resource_kind != MIR_PARAM_RESOURCE_NONE ||
        (fn->param_abi_facts[p].carriage != MIR_PARAM_CARRIAGE_VALUE &&
         fn->param_abi_facts[p].carriage != MIR_PARAM_CARRIAGE_READONLY_REF) ||
        !fn->program->has_function_param_flow_facts ||
        !mir_validate_function_param_flow_summaries(fn, NULL)) return false;
    for (size_t i = 0; i < fn->function_param_flow_summary_count; i++) {
        const MIRFunctionParamFlowSummary *row = &fn->function_param_flow_summaries[i];
        if (row->parameter_index == p) return !(row->mask & ~allowed);
    }
    return false;
}

/* A match forwards a receipt only if the success binding is returned intact.
 * The error branch never receives the success allocation. */
static MIRBasicBlock *forwarded_ok(MIRRoutine *r, MIRBasicBlock *block, bool wrapped)
{
    if (block->instruction_count < 2 || !block->has_succ_true || block->succ_true >= r->block_count)
        return NULL;
    const MIRInstruction *def = &block->instructions[block->instruction_count - 2];
    const MIRInstruction *test = &block->instructions[block->instruction_count - 1];
    if (def->kind != MIR_INST_DEF || !def->expr0 || def->expr0->type != AST_CALL ||
        !def->ast || def->ast->type != AST_LET_DECL || !def->ast->data.let_decl.is_match_subject ||
        !def->result_name || test->kind != MIR_INST_BRANCH ||
        test->branch_shape != MIR_BRANCH_MATCH_CASE || test->match_case_guard ||
        test->match_subject_family != PGY_MATCH_SUBJECT_RESULT || test->use_count != 1 ||
        strcmp(test->uses[0], def->result_name) || mir_instruction_match_pattern_count(test) != 1)
        return NULL;
    const ASTNode *pat = mir_instruction_match_pattern_at(test, 0);
    const ASTNode *target = pat && pat->type == AST_CALL ? ast_call_callee(pat) : NULL;
    if (!target || target->type != AST_IDENTIFIER ||
        pgy_match_variant_lookup(ast_identifier_name(target)) != PGY_MATCH_VARIANT_OK) return NULL;
    const MIRMatchBindingTypeFact *row = mir_routine_match_binding_type_fact(r, test->source_stable_id, 0);
    MIRBasicBlock *exit = &r->blocks[block->succ_true];
    if (!row || row->binding_count != 1 || !row->binding_syntax_id || !exit->is_reachable ||
        exit->predecessor_count != 1 || exit->predecessors[0] != block->id ||
        exit->instruction_count != 1 || exit->instructions[0].kind != MIR_INST_RETURN) return NULL;
    const ASTNode *value = exit->instructions[0].expr0;
    if (wrapped) {
        if (!(site(r, value) & PGY_STRING_RESULT_OK)) return NULL;
        value = ast_call_argument(value, 0);
    }
    return value && value->type == AST_IDENTIFIER &&
        ast_identifier_binding_syntax_id(value) == row->binding_syntax_id ? exit : NULL;
}

/* Follow only the unambiguous predecessor chain leading to this successful
 * return. Error arms may have explicitly disposed the buffer. No release or
 * capture of it may intervene on this chain. */
static const char *returned_buffer(const MIRRoutine *r, const MIRBasicBlock *block,
                                   const MIRInstruction *def)
{
    const ASTNode *call = def->expr0;
    const MIRRoutine *fn = mir_direct_callee(r, call);
    if (!fn || !fn->param_type_names || !ast_call_callee(call) ||
        ast_call_callee(call)->type != AST_IDENTIFIER ||
        fn->param_count != ast_call_arg_count(call)) return NULL;
    uint32_t id = 0;
    for (size_t p = 0; p < fn->param_count; ++p) {
        const ASTNode *a = ast_call_argument(call, p);
        if (!a || ast_call_argument_name(call, p) || !fn->param_type_names[p] ||
            (a->type != AST_IDENTIFIER && a->type != AST_NUMBER && a->type != AST_BOOLEAN)) return NULL;
        if (!strcmp(fn->param_type_names[p], "String")) {
            if (id || a->type != AST_IDENTIFIER || !fn->param_abi_facts ||
                fn->param_abi_facts[p].carriage != MIR_PARAM_CARRIAGE_VALUE ||
                !transfer_summary(fn, p, SLOT_PARAM_SUMMARY_READ | SLOT_PARAM_SUMMARY_RETURN_ESCAPE))
                return NULL;
            id = ast_identifier_binding_syntax_id(a);
        }
    }
    if (!id) return NULL;
    size_t end = block->instruction_count - 2;
    for (size_t fuel = r->block_count; fuel > 0; --fuel) {
        while (end) {
            const MIRInstruction *i = &block->instructions[--end];
            if (i->kind == MIR_INST_DEF && i->binding_syntax_id == id &&
                (site(r, i->expr0) & PGY_STRING_RESULT_BUFFER) &&
                i->ast && i->ast->type == AST_LET_DECL && !ast_let_is_mutable(i->ast) &&
                !ast_let_is_alias(i->ast) && !i->defer_part_count) return i->result_name;
            if (i->kind == MIR_INST_STMT && !i->defer_part_count &&
                intrinsic(i->expr0, BUILTIN_ALLOCATOR_DESTROY)) continue;
            if (i->kind != MIR_INST_BRANCH || i->branch_shape != MIR_BRANCH_EXPR ||
                !scalar_read(r, i->expr0)) return NULL;
        }
        if (block->predecessor_count != 1 || block->predecessors[0] >= r->block_count) return NULL;
        block = &r->blocks[block->predecessors[0]];
        end = block->instruction_count;
    }
    return NULL;
}

static const ASTNode *result_call(const ASTNode *expr)
{
    return intrinsic(expr, BUILTIN_CLONE) && ast_call_arg_count(expr) == 1
        ? ast_call_argument(expr, 0) : expr;
}

/* A local reader cannot publish or destroy the backing. Loop-carried
 * values require a separate owner for earlier allocations. */
static bool local_expression(const MIRRoutine *r, const ASTNode *expr)
{
    if (!expr) return false;
    switch (expr->type) {
    case AST_NUMBER: case AST_BOOLEAN: case AST_STRING: case AST_IDENTIFIER:
        return true;
    case AST_ARRAY_ACCESS:
        return reads_only(r, expr);
    case AST_ARRAY_LITERAL:
        for (size_t i = 0; i < ast_array_literal_count(expr); i++)
            if (!scalar_read(r, ast_array_literal_element(expr, i)) &&
                ast_array_literal_element(expr, i)->type != AST_STRING &&
                !(site(r, ast_array_literal_element(expr, i)) & PGY_STRING_HEAP)) return false;
        return true;
    case AST_MEMBER_ACCESS:
        return local_expression(r, ast_member_object(expr));
    case AST_UNARY:
        return ast_unary_operator(expr).type == TOKEN_NOT &&
            local_expression(r, ast_unary_operand(expr));
    case AST_BINARY:
        if (ast_binary_operator(expr).type == TOKEN_AND || ast_binary_operator(expr).type == TOKEN_OR)
            return (site(r, ast_binary_left(expr)) & PGY_STRING_SCALAR) &&
                (site(r, ast_binary_right(expr)) & PGY_STRING_SCALAR) &&
                local_expression(r, ast_binary_left(expr)) && local_expression(r, ast_binary_right(expr));
        if (site(r, expr) & PGY_STRING_HEAP)
            return local_expression(r, ast_binary_left(expr)) && local_expression(r, ast_binary_right(expr));
        return reads_only(r, expr);
    case AST_CALL:
        break;
    default: return false;
    }
    if (site(r, expr) & PGY_STRING_HEAP) {
        for (size_t p = 0; p < ast_call_arg_count(expr); ++p)
            if (!local_expression(r, ast_call_argument(expr, p))) return false;
        return true;
    }
    const MIRRoutine *fn = mir_direct_callee(r, expr);
    size_t arity = ast_call_arg_count(expr);
    if (fn) {
        if (!plain_function(fn) || fn->owner_name || fn->param_count != arity ||
            !ast_call_callee(expr) || ast_call_callee(expr)->type != AST_IDENTIFIER ||
            !fn->hir_routine || !fn->block_count) return false;
    } else if (!(site(r, expr) & (PGY_STRING_VALUE_CONSTRUCTION | PGY_STRING_INERT_VALUE)) &&
        !intrinsic(expr, BUILTIN_CLONE) && !intrinsic(expr, BUILTIN_STRING_LENGTH)) {
        if (!mir_checked_stdlib_call(expr)) return false;
        const char *name = ast_identifier_name(ast_call_callee(expr));
        if (!name || (strcmp(name, "IsNone") && strcmp(name, "IsSome") &&
            strcmp(name, "Some") && strcmp(name, "MapGet") && strcmp(name, "MapHas") &&
            strcmp(name, "MapSize"))) return false;
    }
    for (size_t p = 0; p < arity; p++) {
        const ASTNode *arg = ast_call_argument(expr, p);
        if (ast_call_argument_name(expr, p) || !local_expression(r, arg)) return false;
        if (fn && (!fn->params || !fn->params[p] ||
            (fn->params[p]->mode != PARAM_MODE_DEFAULT && fn->params[p]->mode != PARAM_MODE_REF)))
            return false;
        if (!fn || arg->type == AST_STRING || arg->type == AST_NUMBER || arg->type == AST_BOOLEAN ||
            (site(r, arg) & PGY_STRING_SCALAR) ||
            (site(r, arg) & PGY_STRING_INERT_VALUE)) continue;
        if (!transfer_summary(fn, p, SLOT_PARAM_SUMMARY_READ | SLOT_PARAM_SUMMARY_RETURN_ESCAPE))
            return false;
    }
    return true;
}

static bool local_reader(const MIRRoutine *r, bool *retains, uint32_t returned_map)
{
    if (!plain_function(r) || r->owner_name || !r->hir_routine || !r->hir_routine->has_cfg)
        return false;
    for (size_t b = 0; b < r->block_count; ++b) {
        const MIRBasicBlock *block = &r->blocks[b];
        if (!block->is_reachable) continue;
        for (size_t i = 0; i < block->instruction_count; ++i) {
            const MIRInstruction *inst = &block->instructions[i];
            if (inst->defer_part_count || inst->has_collection_ownership_receipt) return false;
            if (inst->kind == MIR_INST_RETURN) {
                if (!inst->expr0 || scalar_read(r, inst->expr0)) continue;
                if (returned_map && inst->expr0->type == AST_IDENTIFIER &&
                    ast_identifier_binding_syntax_id(inst->expr0) == returned_map) continue;
                return false;
            }
            if (is_read_statement(r, inst)) continue;
            if (inst->kind == MIR_INST_CLEANUP_EDGE && inst->collection_cleanup_kind) continue;
            if (mir_private_map_birth(inst)) continue;
            if (mir_private_map_effect(r, inst)) {
                if (retains && ast_call_arg_count(inst->expr0) == 3 &&
                    !(site(r, inst->expr0) & PGY_STRING_MAP_COPY)) *retains = true;
                for (size_t p = 1; p < ast_call_arg_count(inst->expr0); ++p)
                    if (!local_expression(r, ast_call_argument(inst->expr0, p))) return false;
                continue;
            }
            if (inst->kind == MIR_INST_PHI && mir_scalar_loop_join(r, inst)) continue;
            if (inst->binding_syntax_id &&
                (inst->kind == MIR_INST_PHI || (inst->kind == MIR_INST_DEF &&
                 !(site(r, inst->expr0) & PGY_STRING_SCALAR) &&
                 ((inst->ast && inst->ast->type == AST_LET_DECL && ast_let_is_mutable(inst->ast)) ||
                  (inst->expr1 && inst->expr1->type == AST_IDENTIFIER &&
                   ast_identifier_binding_syntax_id(inst->expr1) == inst->binding_syntax_id)))) &&
                mir_string_local_carrier(r, inst->binding_syntax_id)) {
                if (inst->kind == MIR_INST_DEF && !local_expression(r, inst->expr0)) return false;
                if (retains) *retains = true;
                continue;
            }
            if (inst->kind == MIR_INST_DEF && inst->binding_syntax_id &&
                scalar_read(r, inst->expr0) &&
                ((inst->ast && inst->ast->type == AST_LET_DECL && !ast_let_is_alias(inst->ast)) ||
                 (inst->expr1 && inst->expr1->type == AST_IDENTIFIER &&
                  ast_identifier_binding_syntax_id(inst->expr1) == inst->binding_syntax_id))) continue;
            if (inst->kind == MIR_INST_DEF && inst->ast && inst->ast->type == AST_LET_DECL &&
                !ast_let_is_alias(inst->ast) && !ast_let_is_mutable(inst->ast) &&
                local_expression(r, inst->expr0)) continue;
            if (inst->kind == MIR_INST_BRANCH && !inst->match_case_guard &&
                (inst->branch_shape == MIR_BRANCH_MATCH_CASE || inst->branch_shape == MIR_BRANCH_EXPR) &&
                local_expression(r, inst->expr0)) continue;
            if (inst->kind == MIR_INST_STMT && inst->expr0 && inst->expr0->type == AST_CALL &&
                local_expression(r, inst->expr0)) continue;
            return false;
        }
    }
    return true;
}

bool mir_local_value_reader(const MIRRoutine *r)
{
    return local_reader(r, NULL, 0);
}

/* An independently allocated immutable local need not be leaked just
 * because another binding in the routine mutates a collection. Admit only
 * a checked value construction with all of its explicit SSA reads in the
 * defining block, through non-retaining built-in readers. */
static bool closed_local_result(const MIRRoutine *r, const MIRBasicBlock *block,
                                size_t pos, const MIRInstruction *def)
{
    if (!plain_function(r) || r->loop_flow_summary_count || block->is_cleanup ||
        block->is_pin_region || block->has_cleanup_succ || block->has_rollback_succ ||
        block->has_invalidation_succ || def->kind != MIR_INST_DEF ||
        !def->ast || def->ast->type != AST_LET_DECL || def->defer_part_count ||
        ast_let_is_alias(def->ast) || ast_let_is_mutable(def->ast) ||
        !def->binding_syntax_id || ast_node_stable_id(def->ast) != def->binding_syntax_id ||
        !def->result_name || !def->abi_type_name || !local_expression(r, def->expr0) ||
        !mir_string_partial_roots_closed(r, def->binding_syntax_id))
        return false;
    unsigned facts = site(r, def->expr0);
    if (strcmp(def->abi_type_name, "String") == 0) {
        if (!(facts & PGY_STRING_HEAP)) return false;
    } else {
        size_t leaves = 0;
        if (!(facts & PGY_STRING_VALUE_CONSTRUCTION) ||
            !mir_string_clone_leaves(r->program, def->abi_type_name, 0, &leaves) || !leaves)
            return false;
    }
    int index = mir_find_value_summary(r, def->result_name);
    if (index < 0) return false;
    const MIRValueSummary *uses = &r->value_summaries[index];
    if (!uses->use_count || uses->def_block != block->id || uses->def_inst != pos ||
        uses->crosses_block_boundary || uses->used_by_phi || uses->has_ast_reassignment ||
        uses->ast_write_count != 1 || uses->reaches_cleanup)
        return false;
    size_t seen = 0;
    for (size_t i = pos + 1; i < block->instruction_count; ++i) {
        const MIRInstruction *inst = &block->instructions[i];
        size_t count = 0;
        for (size_t k = 0; k < inst->use_count; ++k)
            if (!strcmp(inst->uses[k], def->result_name)) ++count;
        if (!count) continue;
        uint32_t builtin;
        if (count != 1 || !is_read_statement(r, inst) ||
            !ast_call_semantic_callee_builtin_kind(inst->expr0, &builtin) ||
            (builtin != BUILTIN_LOG && builtin != BUILTIN_PRINT && builtin != BUILTIN_LOG_RAW))
            return false;
        const ASTNode *arg = ast_call_argument(inst->expr0, 0);
        while (arg && arg->type == AST_MEMBER_ACCESS) arg = ast_member_object(arg);
        if (!arg || arg->type != AST_IDENTIFIER ||
            ast_identifier_binding_syntax_id(arg) != def->binding_syntax_id) return false;
        ++seen;
    }
    return seen == uses->use_count;
}

/* Count only current evaluated values. A same-binding PHI joins a version;
 * any other use must be a checked direct read of that binding. */
static bool loop_carrier_version(const MIRRoutine *r, const char *name, uint32_t binding)
{
    int n = name ? mir_find_value_summary(r, name) : -1;
    if (n < 0) return false;
    const MIRValueSummary *s = &r->value_summaries[n];
    if (s->def_block >= r->block_count) return false;
    const MIRBasicBlock *b = &r->blocks[s->def_block];
    if (!b->is_reachable || s->def_inst >= b->instruction_count) return false;
    const MIRInstruction *def = &b->instructions[s->def_inst];
    return def->binding_syntax_id == binding && def->result_name &&
        !strcmp(def->result_name, name) &&
        (def->kind == MIR_INST_DEF || def->kind == MIR_INST_PHI);
}

static bool loop_phi_current(const MIRRoutine *r, const MIRBasicBlock *block,
                             const MIRInstruction *phi, uint32_t binding)
{
    if (phi->binding_syntax_id != binding || !phi->phi_incomings ||
        !phi->phi_incoming_count || phi->phi_incoming_count != phi->use_count ||
        phi->phi_incoming_count != block->predecessor_count) return false;
    for (size_t k = 0; k < phi->phi_incoming_count; ++k) {
        const MIRPhiIncoming *edge = &phi->phi_incomings[k];
        if (!edge->value_name || !phi->uses[k] || strcmp(edge->value_name, phi->uses[k]) ||
            !loop_carrier_version(r, edge->value_name, binding) ||
            edge->predecessor_block >= r->block_count) return false;
        size_t matches = 0;
        for (size_t p = 0; p < block->predecessor_count; ++p)
            matches += block->predecessors[p] == edge->predecessor_block;
        if (matches != 1) return false;
        const MIRBasicBlock *pred = &r->blocks[edge->predecessor_block];
        bool exits = false;
        if (!pred->is_reachable || (pred->ssa_exit_value_count && !pred->ssa_exit_values)) return false;
        for (size_t p = 0; p < pred->ssa_exit_value_count; ++p)
            if (pred->ssa_exit_values[p] && !strcmp(pred->ssa_exit_values[p], edge->value_name)) exits = true;
        if (!exits) return false;
        for (size_t p = 0; p < k; ++p)
            if (phi->phi_incomings[p].predecessor_block == edge->predecessor_block) return false;
    }
    return true;
}

static bool loop_version_dead_after(const MIRBasicBlock *block, size_t pos, const char *name)
{
    bool live = false;
    if (block->live_out_name_count && !block->live_out_names) return false;
    for (size_t k = 0; k < block->live_out_name_count; ++k) {
        if (!block->live_out_names[k]) return false;
        if (!strcmp(block->live_out_names[k], name)) live = true;
    }
    for (size_t j = block->instruction_count; j > pos + 1;) {
        const MIRInstruction *inst = &block->instructions[--j];
        if (inst->result_name && !strcmp(inst->result_name, name)) live = false;
        for (size_t k = 0; k < inst->use_count; ++k)
            if (!strcmp(inst->uses[k], name)) live = true;
    }
    return !live;
}

/* Only the carrier's independent construction edges can allocate into its
 * receipt slots. Other reads within a construction are allowed, but no
 * unmodelled or named result receipt is introduced by this fallback. */
static bool loop_leaf_construction(const MIRRoutine *r, const ASTNode *n)
{
    if (!n) return false;
    if (site(r, n) & PGY_STRING_HEAP) return local_expression(r, n);
    if (n->type == AST_CALL && (site(r, n) & PGY_STRING_VALUE_CONSTRUCTION)) {
        for (size_t p = 0; p < ast_call_arg_count(n); ++p)
            if (!loop_leaf_construction(r, ast_call_argument(n, p))) return false;
        return true;
    }
    return n->type == AST_STRING || n->type == AST_IDENTIFIER || scalar_read(r, n) ||
        (site(r, n) & PGY_STRING_INERT_VALUE);
}

static bool closed_loop_carrier_result(const MIRRoutine *r, const MIRInstruction *target)
{
    uint32_t binding = target->binding_syntax_id;
    size_t layout = 0;
    if (!r->loop_flow_summary_count || target->kind != MIR_INST_DEF ||
        !target->abi_type_name || !mir_string_local_carrier(r, binding) ||
        !mir_string_clone_leaves(r->program, target->abi_type_name, 0, &layout) ||
        !layout || !plain_function(r) || !mir_string_partial_roots_closed(r, binding)) return false;
    const MIRInstruction *versions[64];
    size_t count = 0, births = 0, replacements = 0, phis = 0;
    for (size_t b = 0; b < r->block_count; ++b) {
        const MIRBasicBlock *block = &r->blocks[b];
        if (!block->is_reachable) continue;
        for (size_t j = 0; j < block->instruction_count; ++j) {
            const MIRInstruction *inst = &block->instructions[j];
            if (inst->binding_syntax_id != binding) continue;
            if (count == sizeof(versions) / sizeof(*versions) ||
                !loop_carrier_version(r, inst->result_name, binding)) return false;
            const MIRValueSummary *s = &r->value_summaries[mir_find_value_summary(r, inst->result_name)];
            if (s->def_block != b || s->def_inst != j || s->reaches_cleanup) return false;
            versions[count++] = inst;
            if (inst->kind == MIR_INST_PHI) {
                if (!loop_phi_current(r, block, inst, binding)) return false;
                ++phis;
                continue;
            }
            if (!inst->abi_type_name || strcmp(inst->abi_type_name, target->abi_type_name) ||
                !(site(r, inst->expr0) & (PGY_STRING_HEAP | PGY_STRING_VALUE_CONSTRUCTION)) ||
                !local_expression(r, inst->expr0) || !loop_leaf_construction(r, inst->expr0))
                return false;
            if (inst->ast->type == AST_LET_DECL) {
                if (!ast_let_is_mutable(inst->ast)) return false;
                ++births;
            } else ++replacements;
        }
    }
    if (births != 1 || !replacements || !phis) return false;
    for (size_t v = 0; v < count; ++v) {
        const char *name = versions[v]->result_name;
        const MIRValueSummary *s = &r->value_summaries[mir_find_value_summary(r, name)];
        size_t seen = 0;
        for (size_t b = 0; b < r->block_count; ++b) {
            const MIRBasicBlock *block = &r->blocks[b];
            if (!block->is_reachable) continue;
            for (size_t j = 0; j < block->instruction_count; ++j) {
                const MIRInstruction *inst = &block->instructions[j];
                for (size_t k = 0; k < inst->use_count; ++k) {
                    if (strcmp(inst->uses[k], name)) continue;
                    ++seen;
                    if (inst->kind == MIR_INST_PHI &&
                        inst->binding_syntax_id == binding) continue;
                    uint32_t builtin;
                    if (!is_read_statement(r, inst) ||
                        !ast_call_semantic_callee_builtin_kind(inst->expr0, &builtin) ||
                        (builtin != BUILTIN_LOG && builtin != BUILTIN_PRINT &&
                         builtin != BUILTIN_LOG_RAW)) return false;
                    const ASTNode *arg = ast_call_argument(inst->expr0, 0);
                    while (arg && arg->type == AST_MEMBER_ACCESS) arg = ast_member_object(arg);
                    if (!arg || arg->type != AST_IDENTIFIER ||
                        ast_identifier_binding_syntax_id(arg) != binding) return false;
                }
            }
        }
        if (seen != s->use_count) return false;
        for (size_t w = 0; w < count; ++w) {
            if (v == w || versions[w]->kind != MIR_INST_DEF) continue;
            const MIRValueSummary *def = &r->value_summaries[
                mir_find_value_summary(r, versions[w]->result_name)];
            if (!loop_version_dead_after(&r->blocks[def->def_block], def->def_inst, name))
                return false;
        }
    }
    return true;
}

static bool local_results(MIRRoutine *r)
{
    if (!r->return_type_name || r->owner_name) return true;
    bool checked = r->returned_map_binding != 0, retains = checked;
    bool rejected = false;
    for (size_t b = 0; b < r->block_count; ++b) {
        MIRBasicBlock *block = &r->blocks[b];
        if (!block->is_reachable) continue;
        for (size_t i = 0; i < block->instruction_count; ++i) {
            MIRInstruction *inst = &block->instructions[i];
            const ASTNode *root = inst->expr0;
            if (inst->kind != MIR_INST_DEF) {
                if (!mir_private_map_effect(r, inst) || ast_call_arg_count(root) != 3 ||
                    (site(r, root) & PGY_STRING_MAP_COPY)) continue;
                root = ast_call_argument(root, 2);
            }
            if (inst->kind == MIR_INST_STMT && (site(r, root) & PGY_STRING_INDEPENDENT_CLONE)) {
                const char *type = ast_call_semantic_value_type_name(root);
                if (type && !strncmp(type, "Array<", 6)) {
                    if (!checked && !rejected) {
                        bool local_retains = false;
                        checked = local_reader(r, &local_retains, 0);
                        rejected = !checked;
                        if (checked) retains |= local_retains;
                    }
                    if (!checked) continue;
                    if (!mir_plan_stored_array(r, inst, root, type)) return false;
                    continue;
                }
            }
            if (inst->string_receipt_option || inst->string_receipt_forward ||
                mir_string_call_at(inst, root)) continue;
            const ASTNode *call = result_call(root);
            const MIRRoutine *fn = mir_direct_callee(r, call);
            bool returned = fn && fn->produces_string_receipt;
            size_t leaves = 0;
            if (call != root && inst->abi_type_name && strcmp(inst->abi_type_name, "String") &&
                !mir_string_clone_leaves(r->program, inst->abi_type_name, 0, &leaves)) leaves = 0;
            if (!returned && !leaves &&
                !(site(r, root) & (PGY_STRING_VALUE_CONSTRUCTION | PGY_STRING_HEAP))) continue;
            if (!checked && !rejected) {
                bool local_retains = false;
                checked = local_reader(r, &local_retains, 0);
                rejected = !checked;
                if (checked) retains |= local_retains;
            }
            if (!checked && (returned || leaves ||
                (!closed_local_result(r, block, i, inst) && !closed_loop_carrier_result(r, inst))))
                continue;
            size_t first = r->local_string_count;
            if (returned || !leaves) {
                inst->string_leaf_first = r->local_string_count;
                size_t width = mir_string_plan_leaves(r, inst, returned ? call : root);
                if (width >= SIZE_MAX - r->local_string_count) return false;
                r->local_string_count += width;
                if (!mir_layout_local_calls(r, inst, &r->local_string_count)) return false;
            }
            if (leaves >= SIZE_MAX - r->local_string_count) return false;
            if (leaves) {
                inst->string_clone_first = r->local_string_count;
                inst->string_clone_count = leaves;
                r->local_string_count += leaves;
            }
            if (r->loop_flow_summary_count && first < r->local_string_count) {
                inst->string_reuse_first = first;
                inst->string_reuse_count = r->local_string_count - first;
            }
        }
    }
    r->retains_loop_strings |= retains && r->loop_flow_summary_count && r->local_string_count;
    if (r->local_string_count || r->stored_array_count)
        for (size_t b = 0; b < r->block_count; ++b)
            for (size_t i = 0; i < r->blocks[b].instruction_count; ++i)
                if (r->blocks[b].instructions[i].kind == MIR_INST_RETURN) {
                    r->blocks[b].string_release_count = r->local_string_count;
                    r->blocks[b].retires_stored_arrays = r->stored_array_count != 0;
                }
    return true;
}

static bool publish_returns(MIRRoutine *r)
{
    if (!receipt_signature(r)) return true;
    /* Repeated stores cannot use one fixed slot per syntax site. Only a
     * single proven table returned at all exits can carry that list. */
    if (r->loop_flow_summary_count && !strncmp(r->return_type_name, "HashMap<", 8) &&
        mir_validate_function_param_flow_summaries(r, NULL)) {
        uint32_t binding = mir_private_returned_map(r, r->return_type_name);
        bool retains = false;
        if (binding && local_reader(r, &retains, binding) && retains) {
            r->returned_map_binding = binding;
            r->forwards_carried_strings = true;
            r->string_receipt_general = r->produces_string_receipt = true;
        }
    }
    for (size_t i = 0; i < r->block_count; i++) {
        MIRBasicBlock *block = &r->blocks[i];
        if (!block->is_reachable) continue;
        for (size_t j = 0; j < block->instruction_count; ++j) {
            MIRInstruction *ret = &block->instructions[j];
            uint32_t binding = mir_string_return_map_binding(r, ret);
            if (!binding) continue;
            for (size_t k = 0; k < block->instruction_count; ++k) {
                const MIRInstruction *drop = &block->instructions[k];
                const MIRResourceRuntimeRow *row = mir_collection_retirement_runtime_row(drop);
                if (row && drop->binding_syntax_id == binding &&
                    drop->collection_cleanup_target == SIZE_MAX &&
                    !strcmp(row->call_shape, "owned_string_map_ptr_to_void")) {
                    ret->string_detach_map_value = true;
                    r->produces_string_receipt = true;
                }
            }
        }
        block->string_receipt_field = transferred_field(r, block);
        /* The one-field success projection also supports a preceding
         * named allocation. General receipts never use that projection. */
        if (!block->string_receipt_field) {
            for (size_t j = 0; j < block->instruction_count; ++j) {
                MIRInstruction *ret = &block->instructions[j];
                if (ret->kind != MIR_INST_RETURN || ret->defer_part_count) continue;
                size_t width = mir_string_plan_leaves(r, ret, ret->expr0);
                if (!width && !ret->string_call_count) width = mir_forward_stored_leaves(r, block, j);
                if (width == SIZE_MAX) return false;
                if (!width) continue;
                if (width > r->string_receipt_width) r->string_receipt_width = width;
                r->string_receipt_general = r->produces_string_receipt = true;
            }
        }
        if (block->string_receipt_field) r->produces_string_receipt = true;
        if (i == r->entry_block && forwarded_ok(r, block, false) &&
            !mir_string_single_call(r, &block->instructions[block->instruction_count - 2],
                MIR_STRING_PROJECT)) return false;
        MIRBasicBlock *exit = forwarded_ok(r, block, true);
        if (exit) {
            exit->string_receipt_local = returned_buffer(r, block,
                &block->instructions[block->instruction_count - 2]);
            if (exit->string_receipt_local) r->produces_string_receipt = true;
        }
    }
    if (r->produces_string_receipt && !r->string_receipt_width) r->string_receipt_width = 1;
    return true;
}

bool mir_plan_string_result_releases(MIRProgram *program)
{
    bool producer = false;
    for (size_t k = 0; k < program->routine_count; ++k) {
        if (!publish_returns(&program->routines[k])) return false;
        producer |= program->routines[k].produces_string_receipt;
    }
    if (producer && !mir_layout_string_returns(program)) return false;
    for (size_t k = 0; k < program->routine_count; k++) {
        MIRRoutine *r = &program->routines[k];
        if (!plain_function(r)) continue;
        for (size_t i = 0; i < r->block_count; i++) {
            MIRBasicBlock *b = &r->blocks[i];
            if (!b->is_reachable || b->instruction_count < 2) continue;
            MIRInstruction *def = &b->instructions[b->instruction_count - 2];
            const MIRInstruction *branch = &b->instructions[b->instruction_count - 1];
            if (def->string_receipt_forward || def->kind != MIR_INST_DEF || !def->expr0 || def->expr0->type != AST_CALL ||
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
                const MIRRoutine *found = mir_direct_callee(r, def->expr0);
                if (!found || !found->produces_string_receipt || found->string_receipt_general)
                    continue;
                if (!mir_string_single_call(r, def, MIR_STRING_MATCH)) return false;
            }
            r->uses_string_receipt = true;
            last->consumes_string_receipt = true;
        }
        if (!local_results(r)) return false;
    }
    return true;
}
