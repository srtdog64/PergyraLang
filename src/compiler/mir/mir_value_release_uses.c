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

MIRArrayChange mir_value_array_change(const ASTNode *call)
{
    static const struct { const char *name; size_t arity; MIRArrayChange change; } rows[] = {
        {"ArrayPush", 2, MIR_ARRAY_PUSH}, {"ArraySet", 3, MIR_ARRAY_SET}, {"ArrayPop", 1, MIR_ARRAY_POP},
        {"ArrayDrop", 1, MIR_ARRAY_DROP}, {"ArrayDropOwnedStrings", 1, MIR_ARRAY_DROP}};
    const char *name = call != NULL && call->type == AST_CALL ? fixed_callee(call) : NULL;
    for (size_t i = 0; name != NULL && i < sizeof(rows) / sizeof(rows[0]); i++)
        if (strcmp(rows[i].name, name) == 0 && ast_call_arg_count(call) == rows[i].arity) return rows[i].change;
    return MIR_ARRAY_KEPT;
}

const char *mir_value_literal_part(const MIRRoutine *r, const ASTNode *expr, const char *type_name)
{
    MIRSourceLocalTypeScratch scratch = {0};
    if (expr == NULL || expr->type != AST_ARRAY_LITERAL) return NULL;
    const char *part = mir_storage_element(r->program, type_name != NULL ? type_name
        : mir_source_local_expr_type_name(r->program, r, &scratch, (ASTNode *)expr));
    return mir_storage_kind(r->program, part) == MIR_STORAGE_OWNED ? part : NULL;
}

/* An index a place is reached by: names, numbers, and what is read or
 * computed from them. */
static bool is_quiet(const MIRRoutine *r, const ASTNode *node)
{
    if (node == NULL) return false;
    switch (node->type) {
    case AST_IDENTIFIER: case AST_NUMBER: case AST_BOOLEAN: case AST_STRING: return true;
    case AST_MEMBER_ACCESS: return is_quiet(r, ast_member_object(node));
    case AST_ARRAY_ACCESS:
        return is_quiet(r, ast_array_access_array(node)) && is_quiet(r, ast_array_access_index(node));
    case AST_BINARY: return is_quiet(r, ast_binary_left(node)) && is_quiet(r, ast_binary_right(node));
    case AST_UNARY: return is_quiet(r, ast_unary_operand(node));
    case AST_CALL: {
        const char *name = fixed_callee(node);
        return name != NULL && ast_call_arg_count(node) == 1 && is_quiet(r, ast_call_argument(node, 0)) &&
            (strcmp(name, "ArrayLength") == 0 || strcmp(name, "StringLength") == 0);
    }
    default: return false;
    }
}

bool mir_value_place_is_quiet(const MIRRoutine *r, const ASTNode *place)
{
    return is_quiet(r, place);
}

static MIRValueUse fixed_use(const char *name, size_t ordinal, size_t arity)
{
    static const char *const in_place[] = {"ArrayPush", "ArrayPop", "ArraySet", "ArrayDrop",
        "ArrayDropOwnedStrings", "ArrayPushOwnedString", "ArraySetOwnedString"};
    static const char *const tests[] = {"IsSome", "IsNone", "IsOk", "IsErr"};
    if (strcmp(name, "Clone") == 0) return arity == 1 ? MIR_VALUE_USE_READ : MIR_VALUE_USE_UNKNOWN;
    for (size_t i = 0; arity == 1 && i < sizeof(tests) / sizeof(tests[0]); i++)
        if (strcmp(name, tests[i]) == 0) return MIR_VALUE_USE_READ;
    for (size_t i = 0; ordinal == 0 && i < sizeof(in_place) / sizeof(in_place[0]); i++)
        if (strcmp(name, in_place[i]) == 0) return MIR_VALUE_USE_HOLD;
    return mir_builtin_borrows_argument(name, ordinal, arity)
        ? MIR_VALUE_USE_READ : MIR_VALUE_USE_UNKNOWN;
}

#define receivers mir_value_receivers

/* A method has its receiver before the parameters that a call lists. */
size_t mir_value_receivers(const MIRRoutine *callee)
{
    const FuncParam *first = callee->param_count > 0 && callee->params != NULL ? callee->params[0] : NULL;
    return callee->kind == MIR_SCOPE_METHOD && first != NULL && first->type == NULL &&
        first->name != NULL && strcmp(first->name, "self") == 0 ? 1 : 0;
}

/* The parameter this argument goes to. SIZE_MAX: the call does not list one
 * argument for each. */
static size_t parameter_of(const MIRRoutine *callee, const ASTNode *call, size_t ordinal)
{
    if (callee == NULL) return SIZE_MAX;
    size_t first = receivers(callee);
    return callee->param_count == ast_call_arg_count(call) + first && ordinal + first < callee->param_count
        ? ordinal + first : SIZE_MAX;
}

const ASTNode *mir_value_call_actual(const MIRRoutine *callee, const ASTNode *call, size_t param)
{
    size_t first = receivers(callee);
    if (param >= first) return param - first < ast_call_arg_count(call) ? ast_call_argument(call, param - first) : NULL;
    const ASTNode *name = ast_call_callee(call);
    return name != NULL && name->type == AST_MEMBER_ACCESS ? ast_member_object(name) : NULL;
}

/* A declared function leaves the storage with its caller exactly when the
 * published summary of that parameter says so. */
static MIRValueUse declared_use(const MIRRoutine *r, const ASTNode *call, size_t argument)
{
    const MIRRoutine *callee = mir_direct_callee(r, call);
    size_t ordinal = parameter_of(callee, call, argument);
    if (ordinal == SIZE_MAX || mir_storage_has_slices(r->program, callee->return_type_name) ||
        (callee->owner_name != NULL) != (callee->kind == MIR_SCOPE_METHOD) || callee->generic_param_count != 0 || callee->param_abi_facts == NULL ||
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

const char *mir_value_param_type(const MIRRoutine *r, size_t p)
{
    const char *type = r->param_type_names[p];
    return type == NULL && p < receivers(r) ? r->owner_name : type;
}

bool mir_value_param_is_followed(const MIRRoutine *r, size_t p)
{
    if (p >= MIR_VALUE_OBJECTS || (r->owner_name != NULL) != (r->kind == MIR_SCOPE_METHOD) || r->params == NULL || r->param_type_names == NULL ||
        r->param_abi_facts == NULL || r->generic_param_count != 0 ||
        r->params[p] == NULL || r->params[p]->stable_id == 0 || mir_value_param_type(r, p) == NULL ||
        r->param_abi_facts[p].resource_kind != MIR_PARAM_RESOURCE_NONE) return false;
    const char *type = mir_value_param_type(r, p);
    if (mir_storage_kind(r->program, type) < MIR_STORAGE_VIEW) return false;
    switch (r->param_abi_facts[p].carriage) {
    case MIR_PARAM_CARRIAGE_VALUE: case MIR_PARAM_CARRIAGE_READONLY_REF: case MIR_PARAM_CARRIAGE_OWNER_HANDLE:
        return r->params[p]->mode != PARAM_MODE_MUT_REF;
    case MIR_PARAM_CARRIAGE_VALUE_RESULT: return r->params[p]->mode == PARAM_MODE_MUT_REF;
    default: return false;
    }
}

/* The followed parameter of a program function this argument goes to, when
 * the function keeps nothing of it. */
static bool reads_argument(const MIRRoutine *callee, const ASTNode *call, size_t ordinal)
{
    size_t param = parameter_of(callee, call, ordinal);
    if (param >= 64) return false;
    for (size_t i = 0; i < ast_call_arg_count(call); i++)
        if (ast_call_argument_name(call, i) != NULL) return false;
    return (callee->params_read >> param) & 1;
}

uint64_t mir_value_call_sees(const MIRRoutine *r, const ASTNode *call)
{
    const MIRRoutine *callee = mir_direct_callee(r, call);
    return callee == NULL || callee->returns_owned_value ? 0 : callee->result_sees;
}

MIRValueUse mir_value_receiver_use(const MIRRoutine *r, const ASTNode *call)
{
    const MIRRoutine *callee = mir_direct_callee(r, call);
    if (callee == NULL || receivers(callee) == 0 || !(callee->params_read & 1) ||
        !mir_value_param_is_followed(callee, 0)) return MIR_VALUE_USE_UNKNOWN;
    return callee->param_abi_facts[0].carriage == MIR_PARAM_CARRIAGE_VALUE_RESULT
        ? MIR_VALUE_USE_HOLD : MIR_VALUE_USE_READ;
}

bool mir_value_callee_reads_text(const MIRRoutine *callee, const ASTNode *call, size_t ordinal)
{
    return reads_argument(callee, call, ordinal) && callee->kind == MIR_SCOPE_FUNCTION &&
        strcmp(callee->param_type_names[ordinal], "String") == 0 &&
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
    size_t param = parameter_of(callee, call, ordinal);
    if (param != SIZE_MAX && mir_value_param_is_followed(callee, param)) {
        if (!reads_argument(callee, call, ordinal))
            return !is_text && !mir_storage_has_parts(r->program, callee->param_type_names[param])
                ? declared_use(r, call, ordinal) : MIR_VALUE_USE_UNKNOWN;
        return callee->param_abi_facts[param].carriage == MIR_PARAM_CARRIAGE_VALUE_RESULT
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

/* The name of the variant or struct, when the checker says that the
 * expression makes a value of this declaration. */
static const char *maker_name(const MIRRoutine *r, const ASTNode *expr, const MIRDeclHeader *decl)
{
    uint32_t id = mir_decl_header_source_syntax_id(decl);
    const ASTNode *name = expr->type == AST_CALL ? ast_call_callee(expr) : expr;
    if (id == 0 || name == NULL) return NULL;
    if (expr->type == AST_CALL && (ast_call_semantic_callee_decl_id(expr) != id ||
            ast_call_semantic_callee_value_binding_id(expr) != 0)) return NULL;
    if (mir_decl_header_ast_type_or(decl, AST_PROGRAM) == AST_CLASS_DECL)
        return expr->type == AST_CALL ? decl->name : NULL;
    if (name->type == AST_IDENTIFIER)
        return expr->type == AST_CALL || ast_identifier_binding_syntax_id(name) == id ? ast_identifier_name(name) : NULL;
    return name->type == AST_MEMBER_ACCESS && (expr->type == AST_CALL ||
            (pgy_string_site(r->program->string_lifetime, ast_node_stable_id(expr)) & PGY_STRING_INERT_VALUE))
        ? ast_member_name(name) : NULL;
}

const char *mir_value_argument_part(const MIRStorageCase *made, const ASTNode *call, size_t i)
{
    const char *name = ast_call_argument_name(call, i);
    if (name == NULL) return mir_storage_case_part(made, i);
    for (size_t f = 0; made->record != NULL && f < made->count; f++)
        if (strcmp(mir_decl_field_name(mir_decl_header_field(made->record, f)), name) == 0)
            return mir_storage_case_part(made, f);
    return NULL;
}

bool mir_value_constructed(const MIRRoutine *r, const ASTNode *expr, const char *type_name, MIRStorageCase *made)
{
    if (expr == NULL || mir_storage_kind(r->program, type_name) < MIR_STORAGE_VIEW) return false;
    const MIRDeclHeader *decl = mir_storage_declaration(r->program, type_name);
    size_t arity = expr->type == AST_CALL ? ast_call_arg_count(expr) : 0;
    const char *name = decl != NULL ? maker_name(r, expr, decl) : expr->type == AST_CALL ? fixed_callee(expr) : NULL;
    for (size_t i = 0; name != NULL && mir_storage_case(r->program, type_name, i, made); i++) {
        if (strcmp(made->name, name) != 0) continue;
        for (size_t a = 0; a < arity; a++)
            if (mir_value_argument_part(made, expr, a) == NULL) return false;
        return made->count == arity;
    }
    return false;
}

size_t mir_value_opens(const ASTNode *node)
{
    static const struct { const char *name; size_t arity; } rows[] = {
        {"Unwrap", 1}, {"UnwrapErr", 1}, {"UnwrapOption", 1}, {"UnwrapOr", 2}};
    if (node != NULL && node->type == AST_BINARY) return ast_binary_operator(node).type == TOKEN_COALESCE ? 2 : 0;
    const char *name = node != NULL && node->type == AST_CALL ? fixed_callee(node) : NULL;
    for (size_t i = 0; name != NULL && i < sizeof(rows) / sizeof(rows[0]); i++)
        if (strcmp(rows[i].name, name) == 0 && ast_call_arg_count(node) == rows[i].arity) return rows[i].arity;
    return 0;
}

const ASTNode *mir_value_opened(const ASTNode *node, size_t i)
{
    if (node->type == AST_CALL) return ast_call_argument(node, i);
    return i == 0 ? ast_binary_left(node) : ast_binary_right(node);
}

bool mir_value_holds_nothing(const MIRRoutine *r, const ASTNode *expr, const char *type_name)
{
    MIRStorageKind kind = mir_storage_kind(r->program, type_name);
    MIRStorageCase made;
    if (expr == NULL || kind == MIR_STORAGE_OPEN) return false;
    if (kind != MIR_STORAGE_OWNED || expr->type == AST_STRING) return true;
    if (expr->type == AST_ARRAY_LITERAL) return ast_array_literal_count(expr) == 0;
    if (!mir_value_constructed(r, expr, type_name, &made)) {
        const MIRRoutine *callee = mir_direct_callee(r, expr);
        return callee != NULL && callee->returns_empty && mir_storage_same_type(callee->return_type_name, type_name);
    }
    for (size_t i = 0; i < made.count; i++)
        if (!mir_value_holds_nothing(r, ast_call_argument(expr, i), mir_value_argument_part(&made, expr, i))) return false;
    return true;
}

/* The runtime allocated this text, or a builder that is finished hands over
 * the text it held. */
static bool makes_text(const MIRRoutine *r, const ASTNode *expr)
{
    return (pgy_string_site(r->program->string_lifetime, ast_node_stable_id(expr)) &
        (PGY_STRING_HEAP | PGY_STRING_RESULT_BUFFER)) != 0;
}

bool mir_value_is_born(const MIRRoutine *r, const ASTNode *expr, const char *type_name)
{
    if (expr == NULL) return false;
    if (strcmp(type_name, "String") == 0) {
        const MIRRoutine *maker = mir_direct_callee(r, expr);
        if (maker != NULL) return maker->returns_owned_value &&
            mir_storage_same_type(maker->return_type_name, type_name);
        return makes_text(r, expr);
    }
    if (expr->type == AST_ARRAY_LITERAL) return mir_value_literal_part(r, expr, type_name) == NULL;
    if (ast_parallel_is_join_form(expr))
        return !ast_parallel_join_is_any(expr) && ast_parallel_join_reduce_op(expr) == NULL;
    if (expr->type != AST_CALL) return false;
    /* The runtime makes the texts in these Arrays for their caller. */
    static const char *const makers[] = {"Split", "StringSplit", "Args", "DirWalk", "SetValues", "MapKeys"};
    const char *name = fixed_callee(expr);
    for (size_t i = 0; name != NULL && i < sizeof(makers) / sizeof(makers[0]); i++)
        if (strcmp(name, makers[i]) == 0) return strncmp(type_name, "Array<", 6) == 0;
    if (pgy_string_site(r->program->string_lifetime, ast_node_stable_id(expr)) & PGY_STRING_OPTION_HEAP) return true;
    if (name != NULL) return strcmp(name, "Clone") == 0 && ast_call_arg_count(expr) == 1;
    const MIRRoutine *callee = mir_direct_callee(r, expr);
    return callee != NULL && callee->returns_owned_value && mir_storage_same_type(callee->return_type_name, type_name);
}

const char *mir_value_made_type(const MIRRoutine *r, const ASTNode *expr)
{
    const char *type = NULL;
    MIRSourceLocalTypeScratch scratch = {0};
    if (expr->type == AST_BINARY) {
        type = "String";
    } else if (expr->type == AST_ARRAY_LITERAL) {
        type = mir_storage_type_name(r->program,
            mir_source_local_expr_type_name(r->program, r, &scratch, (ASTNode *)expr));
        return type;
    } else if (expr->type == AST_CALL) {
        const MIRRoutine *callee = mir_direct_callee(r, expr);
        type = callee != NULL ? callee->return_type_name : ast_call_semantic_value_type_name(expr);
        if (makes_text(r, expr)) type = "String";
    }
    type = mir_storage_type_name(r->program, type);
    return type != NULL && mir_value_is_born(r, expr, type) ? type : NULL;
}

/* A slice has no storage. It looks at the Array it was taken from. */
bool mir_value_is_slice(const char *type_name)
{
    return type_name != NULL && strncmp(type_name, "Slice<", 6) == 0;
}

const ASTNode *mir_value_slice_source(const ASTNode *expr)
{
    if (expr == NULL || expr->type != AST_CALL || ast_call_arg_count(expr) != 2 ||
        ast_call_semantic_callee_decl_id(expr) || ast_call_semantic_callee_declared_callable(expr) ||
        ast_call_semantic_callee_value_binding_id(expr)) return NULL;
    const ASTNode *callee = ast_call_callee(expr);
    if (callee == NULL || callee->type != AST_MEMBER_ACCESS || ast_member_name(callee) == NULL ||
        strcmp(ast_member_name(callee), "Slice") != 0) return NULL;
    return ast_member_object(callee);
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
