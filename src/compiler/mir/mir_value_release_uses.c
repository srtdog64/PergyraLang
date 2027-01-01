/* What an expression does with the storage of a value it names.
 *
 * Every answer is a grant: an argument, operator or call this file does not
 * name keeps the value, and a value that may be kept is not released. */

#include "mir_value_release_internal.h"

#include <string.h>

#include "../../semantic/builtin_kind.h"
#include "mir_call_fact.h"
#include "mir_decl_headers.h"
#include "mir_loop_collection_cleanup.h"
#include "mir_program_fact_validate.h"
#include "mir_source_local_expr_types.h"
#include "mir_string_result_internal.h"

/* A call to a builtin or a standard function, by its checked identity. */
static const char *fixed_callee(const ASTNode *call)
{
    uint32_t kind;
    const ASTNode *callee = ast_call_callee(call);
    if (callee == NULL || callee->type != AST_IDENTIFIER ||
        ast_identifier_binding_syntax_id(callee) || ast_call_semantic_callee_decl_id(call) ||
        ast_call_semantic_callee_declared_callable(call) ||
        ast_call_semantic_callee_value_binding_id(call) ||
        !ast_call_semantic_callee_builtin_kind(call, &kind) ||
        (kind == BUILTIN_NOT_BUILTIN && !mir_checked_stdlib_call(call))) return NULL;
    return ast_identifier_name(callee);
}

static MIRValueUse fixed_use(const char *name, size_t ordinal, size_t arity)
{
    static const char *const in_place[] = {"ArrayPush", "ArrayPop", "ArraySet", "ArrayDrop"};
    if (strcmp(name, "Clone") == 0) return arity == 1 ? MIR_VALUE_USE_READ : MIR_VALUE_USE_UNKNOWN;
    for (size_t i = 0; i < sizeof(in_place) / sizeof(in_place[0]); i++)
        if (strcmp(name, in_place[i]) == 0)
            return ordinal == 0 ? MIR_VALUE_USE_HOLD : MIR_VALUE_USE_UNKNOWN;
    return mir_builtin_borrows_argument(name, ordinal, arity)
        ? MIR_VALUE_USE_READ : MIR_VALUE_USE_UNKNOWN;
}

/* A declared function leaves the storage with its caller exactly when the
 * published summary of that parameter says so. */
static MIRValueUse declared_use(const MIRRoutine *r, const ASTNode *call, size_t ordinal)
{
    const MIRRoutine *callee = mir_direct_callee(r, call);
    if (callee == NULL || callee->kind != MIR_SCOPE_FUNCTION || callee->owner_name != NULL ||
        callee->is_action_like || callee->generic_param_count != 0 ||
        callee->param_count != ast_call_arg_count(call) || ordinal >= callee->param_count ||
        callee->param_abi_facts == NULL ||
        callee->param_abi_facts[ordinal].resource_kind != MIR_PARAM_RESOURCE_NONE ||
        !mir_validate_function_param_flow_summaries(callee, NULL)) return MIR_VALUE_USE_UNKNOWN;
    for (size_t i = 0; i < callee->function_param_flow_summary_count; i++) {
        const MIRFunctionParamFlowSummary *row = &callee->function_param_flow_summaries[i];
        if (row->parameter_index != ordinal) continue;
        if (!(row->array_preserved & PGY_FUNCTION_PARAM_ARRAY_DESCRIPTOR_PRESERVED))
            return MIR_VALUE_USE_UNKNOWN;
        switch (callee->param_abi_facts[ordinal].carriage) {
        case MIR_PARAM_CARRIAGE_VALUE:
        case MIR_PARAM_CARRIAGE_READONLY_REF: return MIR_VALUE_USE_READ;
        case MIR_PARAM_CARRIAGE_VALUE_RESULT: return MIR_VALUE_USE_HOLD;
        default: return MIR_VALUE_USE_UNKNOWN;
        }
    }
    return MIR_VALUE_USE_UNKNOWN;
}

bool mir_value_operand_is_read(const MIRRoutine *r, const ASTNode *node, size_t ordinal)
{
    return ordinal < PGY_STRING_OPERANDS &&
        (pgy_string_site(r->program->string_lifetime, ast_node_stable_id(node)) &
         PGY_STRING_READS(ordinal));
}

bool mir_value_param_is_followed(const MIRRoutine *r, size_t p)
{
    if (p >= 64 || r->owner_name != NULL || r->params == NULL || r->param_type_names == NULL ||
        r->param_abi_facts == NULL || r->generic_param_count != 0 || r->is_action_like ||
        r->params[p] == NULL || r->params[p]->stable_id == 0 || r->param_type_names[p] == NULL ||
        r->param_abi_facts[p].resource_kind != MIR_PARAM_RESOURCE_NONE) return false;
    bool record = mir_storage_record(r->program, r->param_type_names[p]) != NULL;
    if (mir_storage_kind(r->program, r->param_type_names[p]) != MIR_STORAGE_OWNED) return false;
    switch (r->param_abi_facts[p].carriage) {
    case MIR_PARAM_CARRIAGE_VALUE: case MIR_PARAM_CARRIAGE_READONLY_REF:
        return r->params[p]->mode == PARAM_MODE_DEFAULT || r->params[p]->mode == PARAM_MODE_REF;
    case MIR_PARAM_CARRIAGE_VALUE_RESULT: return record && r->params[p]->mode == PARAM_MODE_MUT_REF;
    default: return false;
    }
}

/* The followed parameter of a program function this argument goes to, when
 * the function keeps nothing of it. */
static const MIRRoutine *reading_callee(const MIRRoutine *callee, const ASTNode *call, size_t ordinal)
{
    if (callee == NULL || ordinal >= callee->param_count || ordinal >= 64 ||
        callee->param_count != ast_call_arg_count(call)) return NULL;
    for (size_t i = 0; i < callee->param_count; i++)
        if (ast_call_argument_name(call, i) != NULL) return NULL;
    return (callee->params_read >> ordinal) & 1 ? callee : NULL;
}

uint64_t mir_value_call_sees(const MIRRoutine *r, const ASTNode *call)
{
    const MIRRoutine *callee = mir_direct_callee(r, call);
    return callee == NULL || callee->returns_owned_value ? 0 : callee->result_sees;
}

bool mir_value_callee_reads_text(const MIRRoutine *callee, const ASTNode *call, size_t ordinal)
{
    callee = reading_callee(callee, call, ordinal);
    return callee != NULL && strcmp(callee->param_type_names[ordinal], "String") == 0 &&
        (callee->returns_owned_value || !((callee->result_sees >> ordinal) & 1));
}

MIRValueUse mir_value_call_use(const MIRRoutine *r, const MIRInstruction *inst,
                               const ASTNode *call, size_t ordinal, bool is_text)
{
    size_t arity = ast_call_arg_count(call);
    for (size_t i = 0; i < arity; i++)
        if (ast_call_argument_name(call, i) != NULL) return MIR_VALUE_USE_UNKNOWN;
    const MIRRoutine *callee = mir_direct_callee(r, call);
    if (is_text && mir_value_operand_is_read(r, call, ordinal)) return MIR_VALUE_USE_READ;
    if (callee != NULL && ordinal < callee->param_count && mir_value_param_is_followed(callee, ordinal)) {
        if (reading_callee(callee, call, ordinal) == NULL)
            return strncmp(callee->param_type_names[ordinal], "Array<", 6) == 0
                ? declared_use(r, call, ordinal) : MIR_VALUE_USE_UNKNOWN;
        return callee->param_abi_facts[ordinal].carriage == MIR_PARAM_CARRIAGE_VALUE_RESULT
            ? MIR_VALUE_USE_HOLD : MIR_VALUE_USE_READ;
    }
    if (is_text) return MIR_VALUE_USE_UNKNOWN;
    const char *name = fixed_callee(call);
    if (name == NULL) return declared_use(r, call, ordinal);
    MIRValueUse use = fixed_use(name, ordinal, arity);
    const ASTNode *argument = ast_call_argument(call, ordinal);
    if (use == MIR_VALUE_USE_UNKNOWN && argument->type == AST_IDENTIFIER &&
        mir_local_array_store(r, inst, ast_identifier_binding_syntax_id(argument))) return MIR_VALUE_USE_KEPT;
    return use;
}

const ASTNode *mir_value_text_source(const MIRRoutine *r, const ASTNode *expr)
{
    while (expr != NULL && expr->type == AST_CALL && ast_call_arg_count(expr) == 1 &&
        !(pgy_string_site(r->program->string_lifetime, ast_node_stable_id(expr)) & PGY_STRING_HEAP)) {
        const char *name = fixed_callee(expr);
        if (name == NULL || strcmp(name, "ToString") != 0) break;
        expr = ast_call_argument(expr, 0);
    }
    return expr;
}

const MIRDeclHeader *mir_value_constructed(const MIRRoutine *r, const ASTNode *expr, const char *type_name)
{
    if (expr == NULL || expr->type != AST_CALL || type_name == NULL) return NULL;
    const MIRDeclHeader *decl = mir_storage_record(r->program, type_name);
    if (decl == NULL || mir_decl_header_source_syntax_id(decl) == 0 ||
        ast_call_semantic_callee_decl_id(expr) != mir_decl_header_source_syntax_id(decl) ||
        ast_call_semantic_callee_value_binding_id(expr) != 0 ||
        mir_decl_header_field_count(decl) != ast_call_arg_count(expr)) return NULL;
    for (size_t i = 0; i < ast_call_arg_count(expr); i++)
        if (ast_call_argument_name(expr, i) != NULL) return NULL;
    return decl;
}

bool mir_value_is_born(const MIRRoutine *r, const ASTNode *expr, const char *type_name)
{
    if (expr == NULL) return false;
    if (strcmp(type_name, "String") == 0) {
        const MIRRoutine *maker = mir_direct_callee(r, expr);
        if (maker != NULL) return maker->returns_owned_value && maker->return_type_name != NULL &&
            strcmp(maker->return_type_name, type_name) == 0;
        return pgy_string_site(r->program->string_lifetime, ast_node_stable_id(expr)) & PGY_STRING_HEAP;
    }
    if (expr->type == AST_ARRAY_LITERAL) return true;
    if (ast_parallel_is_join_form(expr))
        return !ast_parallel_join_is_any(expr) && ast_parallel_join_reduce_op(expr) == NULL;
    if (expr->type != AST_CALL) return false;
    const char *name = fixed_callee(expr);
    if (name != NULL) return strcmp(name, "Clone") == 0 && ast_call_arg_count(expr) == 1;
    const MIRRoutine *callee = mir_direct_callee(r, expr);
    return callee != NULL && callee->returns_owned_value && callee->return_type_name != NULL &&
        strcmp(callee->return_type_name, type_name) == 0;
}

const char *mir_value_made_type(const MIRRoutine *r, const ASTNode *expr)
{
    const char *type = NULL;
    MIRSourceLocalTypeScratch scratch = {0};
    if (expr->type == AST_BINARY) {
        type = "String";
    } else if (expr->type == AST_ARRAY_LITERAL) {
        type = mir_source_local_expr_type_name(r->program, r, &scratch, (ASTNode *)expr);
    } else if (expr->type == AST_CALL) {
        const MIRRoutine *callee = mir_direct_callee(r, expr);
        type = callee != NULL ? callee->return_type_name : ast_call_semantic_value_type_name(expr);
        if (pgy_string_site(r->program->string_lifetime, ast_node_stable_id(expr)) & PGY_STRING_HEAP)
            type = "String";
    }
    type = mir_storage_type_name(r->program, type);
    return type != NULL && mir_value_is_born(r, expr, type) ? type : NULL;
}

const ASTNode *mir_value_slice_source(const ASTNode *expr)
{
    if (expr == NULL || expr->type != AST_CALL || ast_call_arg_count(expr) != 2 ||
        ast_call_semantic_callee_decl_id(expr)) return NULL;
    const ASTNode *callee = ast_call_callee(expr);
    if (callee == NULL || callee->type != AST_MEMBER_ACCESS || ast_member_name(callee) == NULL ||
        strcmp(ast_member_name(callee), "Slice") != 0) return NULL;
    const ASTNode *source = ast_member_object(callee);
    return source != NULL && source->type == AST_IDENTIFIER ? source : NULL;
}

bool mir_value_node_is_plain(const ASTNode *node)
{
    switch (node->type) {
    case AST_IDENTIFIER: case AST_NUMBER: case AST_STRING: case AST_BOOLEAN:
    case AST_BINARY: case AST_UNARY: case AST_CALL: case AST_MEMBER_ACCESS:
    case AST_ARRAY_ACCESS: case AST_ARRAY_LITERAL: case AST_TUPLE_LITERAL:
    case AST_MAP_LITERAL: case AST_SET_LITERAL: case AST_CAST: case AST_TYPE_TEST:
    case AST_ASSIGNMENT: case AST_TYPE: return true;
    /* The workers of a join are done when its value is there, so what its
     * body reads is read inside the expression. */
    case AST_PARALLEL_BLOCK: return ast_parallel_is_join_form(node);
    case AST_BLOCK: case AST_GIVE_STMT: case AST_LET_DECL: case AST_LET_DESTRUCTURE:
    case AST_IF_STMT: case AST_WHILE_LOOP: case AST_FOR_LOOP: case AST_MATCH_STMT:
    case AST_MATCH_CASE: case AST_RETURN: case AST_BREAK: case AST_CONTINUE:
    case AST_CHANNEL_SEND: case AST_CHANNEL_RECV: case AST_AWAIT_EXPR: return true;
    default: return false;
    }
}
