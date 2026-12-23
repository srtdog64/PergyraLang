/*
 * Expression operator type checking.
 *
 * Operator overload, binary, and unary rules stay together here.
 */

#include <stdio.h>
#include <string.h>

#include "type_checker_internal.h"
#include "../operator_overload_rules.h"
#include "type_checker_decls_a_helpers_internal.h"
#include "type_checker_flow_resources.h"
#include "../function_param_flow/function_param_publication_owner.h"
#include "../diag_codes.h"
#include "../../common/string_compat.h"

static ASTNode *
find_role_operator_method(ASTNode *role, SemanticContext *ctx, PgyTokenType op,
                          int depth)
{
    if (role == NULL || role->type != AST_ROLE_DECL || depth > 16)
        return NULL;

    for (size_t i = 0; i < ast_role_impl_count(role); i++) {
        ASTNode *impl = ast_role_impl(role, i);
        if (impl == NULL || impl->type != AST_IMPL_ABILITY)
            continue;

        for (size_t j = 0; j < ast_impl_ability_method_count(impl); j++) {
            ASTNode *method = ast_impl_ability_method(impl, j);
            const char *method_name = ast_declaration_name(method);
            if (method != NULL && method->type == AST_FUNC_DECL
                && pgy_operator_method_name_matches(op, method_name)) {
                return method;
            }
        }
    }

    for (size_t i = 0; i < ast_role_include_count(role); i++) {
        ASTNode *inc = ast_role_include(role, i);
        const char *role_name = ast_include_role_name(inc);
        if (role_name == NULL)
            continue;
        ASTNode *included = semantic_find_role_decl_by_name(ctx, role_name);
        ASTNode *method = find_role_operator_method(included, ctx, op, depth + 1);
        if (method != NULL)
            return method;
    }

    return NULL;
}

static Type *
type_check_role_operator_overload(ASTNode *expr, SemanticContext *ctx,
                                  Type *left, Type *right)
{
    if (ctx == NULL || left == NULL || left->name == NULL)
        return NULL;

    ASTNode *stmt = NULL;
    while ((stmt = semantic_find_next_role_decl_for_type_name(
                ctx, left->name, stmt)) != NULL) {
        ASTNode *method = find_role_operator_method(
            stmt, ctx, ast_binary_operator(expr).type, 0);
        if (method == NULL)
            continue;

        FuncParam *rhs_param = NULL;
        size_t rhs_param_count = 0;
        for (size_t j = 0; j < ast_func_param_count(method); j++) {
            FuncParam *p = ast_func_param(method, j);
            if (p != NULL && !(p->type == NULL && strcmp(p->name, "self") == 0)) {
                rhs_param = p;
                rhs_param_count++;
            }
        }
        if (rhs_param_count != 1)
            continue;

        Type *rhs_type = TYPE_INT;
        if (rhs_param != NULL && rhs_param->type != NULL)
            rhs_type = type_check_func_resolve_param_type(rhs_param, ctx);
        if (!type_is_assignable(right, rhs_type))
            continue;

        if (ast_func_return_type(method) != NULL)
            return type_check_func_resolve_return_type(method, ctx);
        return TYPE_VOID;
    }

    return NULL;
}

static Type *
type_check_operator_overload(ASTNode *expr, SemanticContext *ctx,
                             Type *left, Type *right)
{
    const char *suffix = pgy_operator_overload_suffix(ast_binary_operator(expr).type);
    if (suffix == NULL || left == NULL || right == NULL || left->name == NULL)
        return NULL;

    char fn_name[256];
    snprintf(fn_name, sizeof(fn_name), "operator_%s_%s", suffix, left->name);

    Symbol *sym = scope_lookup(ctx->scope, fn_name);
    if (sym == NULL || sym->kind != SYMBOL_FUNCTION
        || sym->type == NULL || sym->type->kind != TYPE_KIND_FUNCTION)
        return NULL;

    if (type_function_param_count(sym->type) != 2)
        return NULL;

    Type *lhs = type_function_param_type(sym->type, 0);
    Type *rhs = type_function_param_type(sym->type, 1);
    if (!type_is_assignable(left, lhs) || !type_is_assignable(right, rhs))
        return NULL;

    sym->is_used = true;
    return type_function_return_type(sym->type);
}

static Type *
expr_ops_normalize_type(Type *type)
{
    return type != NULL ? type : TYPE_UNKNOWN;
}

static Type *
type_check_conditional_operand(ASTNode *expr, SemanticContext *ctx, Type *left)
{
    PgyTokenType op = ast_binary_operator(expr).type;
    ASTNode *left_expr = ast_binary_left(expr);
    bool logical = (op == TOKEN_AND || op == TOKEN_OR) && left == TYPE_BOOL;
    bool coalescing = op == TOKEN_COALESCE
        && type_is_constructed_named(left, "Option");
    bool known = logical && left_expr != NULL && left_expr->type == AST_BOOLEAN;
    bool taken = known && (ast_boolean_value(left_expr) == (op == TOKEN_AND));
    ResourceConsumeSnapshot before, after;
    Type *right;

    if ((!logical && !coalescing) || taken)
        return expr_ops_normalize_type(type_check_expression(ast_binary_right(expr), ctx));
    before = snapshot_resource_states(ctx);
    if (!before.valid) {
        semantic_error(ctx, expr, "Conditional operand resource snapshot failed");
        destroy_resource_snapshot(&before);
        return TYPE_UNKNOWN;
    }
    /* Still type-check the RHS. Its runtime-conditional ownership changes
     * must not become unconditional consumption on the skipped path. */
    right = expr_ops_normalize_type(type_check_expression(ast_binary_right(expr), ctx));
    if (!known) {
        after = snapshot_resource_states(ctx);
        if (!after.valid) {
            semantic_error(ctx, expr, "Conditional operand result snapshot failed");
        } else {
            merge_resource_states_or(&before, &after);
            if (!before.valid)
                semantic_error(ctx, expr, "Conditional operand resource identity merge failed");
        }
        destroy_resource_snapshot(&after);
    }
    if (before.valid)
        restore_resource_states_for_context(&before, ctx);
    destroy_resource_snapshot(&before);
    return right;
}

bool
semantic_check_numeric_operands(ASTNode *node, PgyTokenType op,
                                Type *left, Type *right, SemanticContext *ctx)
{
    if (left == TYPE_UNKNOWN || right == TYPE_UNKNOWN)
        return false;
    bool numeric = left == TYPE_INT || left == TYPE_LONG || left == TYPE_FLOAT
        || left == TYPE_DOUBLE || left == TYPE_DURATION;
    bool supported = op == TOKEN_PLUS || op == TOKEN_MINUS || op == TOKEN_STAR
        || op == TOKEN_SLASH || op == TOKEN_PERCENT;
    if (op == TOKEN_PERCENT && (left == TYPE_FLOAT || left == TYPE_DOUBLE)) {
        semantic_error_with_hints(ctx, PGY_CODE_SEM_BINOP_TYPE_MISMATCH,
            PGY_CAUSE_BINOP_OPERAND_TYPES, PGY_FIX_ALIGN_OPERAND_TYPES_OR_OVERLOAD,
            node, "Operator '%%' requires Int or Long operands, got '%s'",
            type_name_or_unknown(left));
        return false;
    }
    if (!numeric || !supported || !type_equals(left, right)) {
        semantic_error_with_hints(ctx, PGY_CODE_SEM_BINOP_TYPE_MISMATCH,
            PGY_CAUSE_BINOP_OPERAND_TYPES, PGY_FIX_ALIGN_OPERAND_TYPES_OR_OVERLOAD,
            node, "Arithmetic requires matching numeric operands (remainder requires integers), got '%s' and '%s'",
            type_name_or_unknown(left), type_name_or_unknown(right));
        return false;
    }
    return true;
}

Type *
type_check_binary(ASTNode *expr, SemanticContext *ctx)
{
    Type *left  = expr_ops_normalize_type(
        type_check_expression(ast_binary_left(expr),  ctx));
    Type *right = type_check_conditional_operand(expr, ctx, left);

    if (type_is_slot_handle(left) && type_slot_inner_type(left) != NULL)
        left = type_slot_inner_type(left);
    if (type_is_slot_handle(right) && type_slot_inner_type(right) != NULL)
        right = type_slot_inner_type(right);

    Type *overloaded = type_check_operator_overload(expr, ctx, left, right);
    if (overloaded == NULL)
        overloaded = type_check_role_operator_overload(expr, ctx, left, right);
    if (overloaded != NULL)
        return overloaded;

    if (left == TYPE_UNKNOWN || right == TYPE_UNKNOWN) {
        PgyTokenType op = ast_binary_operator(expr).type;
        if (op == TOKEN_EQUAL || op == TOKEN_NOT_EQUAL
            || op == TOKEN_LESS     || op == TOKEN_LESS_EQUAL
            || op == TOKEN_GREATER  || op == TOKEN_GREATER_EQUAL
            || op == TOKEN_AND      || op == TOKEN_OR)
            return TYPE_BOOL;
        return (left != TYPE_UNKNOWN) ? left : right;
    }

    PgyTokenType op = ast_binary_operator(expr).type;
    if (op == TOKEN_COALESCE) {
        Type *inner;
        if (!type_is_constructed_named(left, "Option")) {
            semantic_error_with_hints(ctx,
                PGY_CODE_SEM_BINOP_TYPE_MISMATCH,
                PGY_CAUSE_BINOP_OPERAND_TYPES,
                PGY_FIX_ALIGN_OPERAND_TYPES_OR_OVERLOAD,
                expr,
                "Option coalescing requires Option<T> on the left, got '%s'",
                type_name_or_unknown(left));
            return TYPE_UNKNOWN;
        }
        inner = expr_ops_normalize_type(type_get_constructed_arg(left, 0));
        if (!type_is_assignable(right, inner)) {
            semantic_error_with_hints(ctx,
                PGY_CODE_SEM_BINOP_TYPE_MISMATCH,
                PGY_CAUSE_BINOP_OPERAND_TYPES,
                PGY_FIX_ALIGN_OPERAND_TYPES_OR_OVERLOAD,
                expr,
                "Option coalescing fallback type '%s' is not assignable to '%s'",
                type_name_or_unknown(right), type_name_or_unknown(inner));
            return TYPE_UNKNOWN;
        }
        return inner;
    }

    if (op == TOKEN_EQUAL || op == TOKEN_NOT_EQUAL
        || op == TOKEN_LESS     || op == TOKEN_LESS_EQUAL
        || op == TOKEN_GREATER  || op == TOKEN_GREATER_EQUAL) {
        if (!type_equals(left, right)) {
            semantic_error_with_hints(ctx,
                PGY_CODE_SEM_BINOP_TYPE_MISMATCH,
                PGY_CAUSE_BINOP_OPERAND_TYPES,
                PGY_FIX_ALIGN_OPERAND_TYPES_OR_OVERLOAD,
                expr,
                "Cannot compare '%s' and '%s'",
                type_name_or_unknown(left), type_name_or_unknown(right));
        }
        return TYPE_BOOL;
    }

    if (op == TOKEN_AND || op == TOKEN_OR) {
        if (!type_equals(left, TYPE_BOOL) || !type_equals(right, TYPE_BOOL)) {
            semantic_error_with_hints(ctx,
                PGY_CODE_SEM_BINOP_TYPE_MISMATCH,
                PGY_CAUSE_BINOP_OPERAND_TYPES,
                PGY_FIX_ALIGN_OPERAND_TYPES_OR_OVERLOAD,
                expr,
                "Logical operator requires Bool operands, got '%s' and '%s'",
                type_name_or_unknown(left), type_name_or_unknown(right));
        }
        return TYPE_BOOL;
    }

    if (!type_equals(left, right)) {
        semantic_error_with_hints(ctx,
            PGY_CODE_SEM_BINOP_TYPE_MISMATCH,
            PGY_CAUSE_BINOP_OPERAND_TYPES,
            PGY_FIX_ALIGN_OPERAND_TYPES_OR_OVERLOAD,
            expr,
            "Type mismatch in binary operation: '%s' and '%s'",
            type_name_or_unknown(left), type_name_or_unknown(right));
        return TYPE_UNKNOWN;
    }

    if ((op == TOKEN_PLUS || op == TOKEN_MINUS || op == TOKEN_STAR
            || op == TOKEN_SLASH || op == TOKEN_PERCENT)
        && !(op == TOKEN_PLUS && left == TYPE_STRING)) {
        if (!semantic_check_numeric_operands(expr, op, left, right, ctx))
            return TYPE_UNKNOWN;
    }

    if (op == TOKEN_PLUS && left == TYPE_STRING && right == TYPE_STRING &&
        !ctx->has_error && semantic_param_publication_pending(ctx) &&
        !semantic_param_publication_record_string_concat(ctx, expr)) {
        semantic_error(ctx, expr, "Checked String concatenation publication failed");
        return TYPE_UNKNOWN;
    }
    return left;
}

/* The error a Result carries: its declared E, or String for the
 * one-argument Result<T>, whose Err takes a message. */
static Type *
expr_ops_result_error_type(Type *result)
{
    size_t arg_count = type_constructed_arg_count(result);

    if (arg_count == 2)
        return expr_ops_normalize_type(type_get_constructed_arg(result, 1));
    if (arg_count == 1)
        return TYPE_STRING;
    return TYPE_UNKNOWN;
}

/*
 * `result?` inside a function returning Result leaves with the operand's
 * error, so the operand's error type must be the function's. Payloads may
 * differ: the backends rebuild the error in the return's Result. Before this
 * check a mismatch ran on native LLVM (enum errors share a representation)
 * and failed in the C compiler on native C. Functions that do not return a
 * Result keep their existing contract (panic on Err, or Option None
 * propagation); an unknown error type was already reported where it arose.
 */
static void
type_check_try_error_type(ASTNode *expr, Type *operand, SemanticContext *ctx)
{
    Type *returned = ctx->current_return;
    /* The parser gives the `?` node a line only; its operand has a column. */
    ASTNode *site = ast_unary_operand(expr) != NULL
        ? ast_unary_operand(expr) : expr;
    Type *operand_error;
    Type *return_error;

    if (ctx->inferring_return || returned == NULL
        || !type_is_constructed_named(operand, "Result")
        || !type_is_constructed_named(returned, "Result"))
        return;
    operand_error = expr_ops_result_error_type(operand);
    return_error = expr_ops_result_error_type(returned);
    if (operand_error == TYPE_UNKNOWN || return_error == TYPE_UNKNOWN
        || type_equals(operand_error, return_error))
        return;
    semantic_error_with_hints(ctx, PGY_CODE_SEM_TYPE_MISMATCH,
        PGY_CAUSE_ASSIGNABILITY_CHECK, PGY_FIX_ALIGN_RESULT_ERROR_TYPE, site,
        "'?' cannot propagate error type '%s' out of a function returning '%s'.\n"
        "Reason:\n"
        "- '?' returns the operand's error unchanged, so it must be the function's error type '%s'\n"
        "Fix:\n"
        "- declare the function's Result with error type '%s'\n"
        "- or match the operand and return Err(...) of the function's error type",
        type_name_or_unknown(operand_error),
        type_name_or_unknown(returned),
        type_name_or_unknown(return_error),
        type_name_or_unknown(operand_error));
}

/* The exit is a return in front of the let. Anywhere else the values an
 * expression had already computed would be lost, and a defer runs after the
 * function has chosen its result. */
static bool
type_check_try_placement(ASTNode *expr, SemanticContext *ctx)
{
    ASTNode *site = ast_unary_operand(expr) != NULL
        ? ast_unary_operand(expr) : expr;

    if (ctx->inferring_return
        || (expr == ctx->try_let_initializer && !ctx->in_defer_cleanup))
        return true;
    semantic_error_with_hints(ctx, PGY_CODE_SEM_TRY_PLACEMENT_INVALID,
        PGY_CAUSE_TRY_PLACEMENT, PGY_FIX_BIND_TRY_IN_LET, site,
        ctx->in_defer_cleanup
            ? "'?' cannot leave a function from its defer; test the value there"
            : "'?' must be the whole initializer of a let; write 'let value = result?;' and use the name");
    return false;
}

static AstTryExit
try_exit_for(Type *operand, Type *returned)
{
    if (returned == NULL)
        return AST_TRY_EXIT_PANIC;
    if (type_is_constructed_named(operand, "Option"))
        return type_is_constructed_named(returned, "Option")
            ? AST_TRY_EXIT_NONE : AST_TRY_EXIT_PANIC;
    if (!type_is_constructed_named(returned, "Result"))
        return AST_TRY_EXIT_PANIC;
    return type_equals(operand, returned)
        ? AST_TRY_EXIT_SAME_RESULT : AST_TRY_EXIT_REBUILT_ERROR;
}

/* Keeps one row per `?`. A generic body is checked once per instance: where
 * only some return the operand's own type, rebuilding the error fits all. */
static void
type_check_try_record(ASTNode *expr, Type *operand, SemanticContext *ctx)
{
    uint32_t node_id = ast_node_stable_id(expr);
    bool is_option = type_is_constructed_named(operand, "Option");
    AstTryExit exit = try_exit_for(operand,
        expr_ops_normalize_type(ctx->current_return));

    if (ctx->inferring_return || node_id == 0)
        return;
    for (size_t i = 0; i < ctx->try_row_count; i++) {
        AstTryRow *row = &ctx->try_rows[i];
        if (row->node_id != node_id)
            continue;
        if (row->is_option == is_option && row->exit == exit)
            return;
        if (row->is_option || is_option || row->exit == AST_TRY_EXIT_PANIC
            || exit == AST_TRY_EXIT_PANIC) {
            semantic_error(ctx, expr,
                "'?' leaves its function in more than one way");
            return;
        }
        row->exit = AST_TRY_EXIT_REBUILT_ERROR;
        return;
    }
    if (ctx->try_row_count == ctx->try_row_capacity) {
        size_t capacity = ctx->try_row_capacity == 0
            ? 8 : ctx->try_row_capacity * 2;
        AstTryRow *grown = realloc(ctx->try_rows, capacity * sizeof(*grown));
        if (grown == NULL) {
            semantic_error(ctx, expr, "Out of memory while recording a '?'");
            return;
        }
        ctx->try_rows = grown;
        ctx->try_row_capacity = capacity;
    }
    ctx->try_rows[ctx->try_row_count++] = (AstTryRow){
        .node_id = node_id, .is_option = is_option, .exit = exit };
}

Type *
type_check_unary(ASTNode *expr, SemanticContext *ctx)
{
    PgyTokenType op = ast_unary_operator(expr).type;
    if (op == TOKEN_REFLECT) {
        ASTNode *reflect_target = ast_unary_operand(expr);
        if (reflect_target == NULL
            || reflect_target->type != AST_IDENTIFIER) {
            semantic_error_with_hints(ctx, PGY_CODE_SEM_UNOP_TYPE_MISMATCH,
                PGY_CAUSE_UNARY_OPERATOR_OPERAND,
                PGY_FIX_CHECK_INTENT_STEP_LOWERING, expr,
                "'reflect' currently supports only a type name; richer targets "
                "are not lowered yet (docs/language/reflect_operator_design.md)");
            return TYPE_UNKNOWN;
        }

        /*
         * Compile-time fold: rewrite `reflect TypeName` in place into the type
         * name as a String literal, so later lowering and both backends see a
         * plain constant and reflect leaves no runtime trace.
         */
        const char *reflect_name = ast_identifier_name(reflect_target);
        ast_morph_to_string(expr, reflect_name);
        return TYPE_PROJECTION;
    }

    Type *operand = expr_ops_normalize_type(
        type_check_expression(ast_unary_operand(expr), ctx));

    if (op == TOKEN_NOT) {
        if (!type_equals(operand, TYPE_BOOL)) {
            semantic_error_with_hints(ctx, PGY_CODE_SEM_UNOP_TYPE_MISMATCH,
                PGY_CAUSE_UNARY_OPERATOR_OPERAND, PGY_FIX_ALIGN_OPERAND_TYPE,
                expr,
                "'!' operator requires Bool, got '%s'",
                type_name_or_unknown(operand));
        }
        return TYPE_BOOL;
    }

    if (op == TOKEN_MINUS) {
        if (!type_equals(operand, TYPE_INT)
            && !type_equals(operand, TYPE_LONG)
            && !type_equals(operand, TYPE_FLOAT)
            && !type_equals(operand, TYPE_DOUBLE)) {
            semantic_error_with_hints(ctx, PGY_CODE_SEM_UNOP_TYPE_MISMATCH,
                PGY_CAUSE_UNARY_OPERATOR_OPERAND, PGY_FIX_ALIGN_OPERAND_TYPE,
                expr,
                "Unary '-' requires numeric type, got '%s'",
                type_name_or_unknown(operand));
        }
        return operand;
    }

    if (op == TOKEN_QUESTION) {
        if (!type_is_constructed_named(operand, "Result")
            && !type_is_constructed_named(operand, "Option")) {
            semantic_error_with_hints(ctx, PGY_CODE_SEM_UNOP_TYPE_MISMATCH,
                PGY_CAUSE_UNARY_OPERATOR_OPERAND, PGY_FIX_ALIGN_OPERAND_TYPE,
                expr,
                "'?' operator requires Result<T>, Result<T, E>, or Option<T>, got '%s'",
                type_name_or_unknown(operand));
            return TYPE_UNKNOWN;
        }
        if (type_check_try_placement(expr, ctx)) {
            type_check_try_error_type(expr, operand, ctx);
            type_check_try_record(expr, operand, ctx);
        }
        return expr_ops_normalize_type(type_get_constructed_arg(operand, 0));
    }

    return operand;
}

/* reflect projection field folding is owned by type_checker_reflect.c. */
