#include "transpiler_expr_core_emit.h"
#include "../../semantic/operator_overload_rules.h"

#include <stdlib.h>
#include <string.h>

#include "../codegen_match_variant_policy.h"
#include "../codegen_scalar_arithmetic_policy.h"
#include "parser/ast_api.h"
#include "transpiler_context.h"
#include "transpiler_inventory_view.h"
#include "transpiler_decl_lookup.h"
#include "transpiler_expr_type_infer.h"
#include "transpiler_format.h"
#include "transpiler_operator.h"
#include "transpiler_symbols.h"
#include "transpiler_mangled_name.h"
#include "../../common/string_compat.h"
#include "../../semantic/diag_codes.h"

static const char *
binary_op_to_c(PgyTokenType op)
{
    switch (op) {
    case TOKEN_PLUS:          return "+";
    case TOKEN_MINUS:         return "-";
    case TOKEN_STAR:          return "*";
    case TOKEN_SLASH:         return "/";
    case TOKEN_PERCENT:       return "%";
    case TOKEN_EQUAL:         return "==";
    case TOKEN_NOT_EQUAL:     return "!=";
    case TOKEN_LESS:          return "<";
    case TOKEN_LESS_EQUAL:    return "<=";
    case TOKEN_GREATER:       return ">";
    case TOKEN_GREATER_EQUAL: return ">=";
    case TOKEN_AND:           return "&&";
    case TOKEN_OR:            return "||";
    default:                  return "?";
    }
}

static char *
transpiler_binary_emit_operand(TranspilerCtx *ctx,
                               ASTNode *operand,
                               const char *role)
{
    char *lowered = emit_expression(operand, ctx);
    if (lowered != NULL)
        return lowered;

    transpiler_set_backend_error_with_hints(ctx,
        PGY_CODE_C_TYPE_UNSUPPORTED,
        PGY_CAUSE_C_TYPE_UNSUPPORTED,
        PGY_FIX_USE_LLVM_BACKEND_OR_EXTEND_TRANSPILER,
        "C backend: binary expression could not lower %s operand",
        role != NULL ? role : "unknown");
    return NULL;
}

static char *
transpiler_binary_operation(ASTNode *expr, TranspilerCtx *ctx,
                            const char *left, const char *right,
                            ASTNode **out_overload)
{
    if (out_overload != NULL)
        *out_overload = NULL;
    ASTNode *left_expr = ast_binary_left(expr);
    ASTNode *right_expr = ast_binary_right(expr);
    PgyTokenType op_type = ast_binary_operator(expr).type;

    if (op_type == TOKEN_PLUS) {
        bool is_string_literal_chain = false;
        const char *lt = infer_expression_type_name(ctx, left_expr);
        const char *rt = infer_expression_type_name(ctx, right_expr);
        bool is_string =
            (lt != NULL && strcmp(lt, "String") == 0)
            || (rt != NULL && strcmp(rt, "String") == 0);
        if (left_expr != NULL && left_expr->type == AST_STRING)
            is_string_literal_chain = true;
        if (right_expr != NULL && right_expr->type == AST_STRING)
            is_string_literal_chain = true;

        if (!is_string) {
            ASTNode *cursor = expr;
            while (cursor != NULL && cursor->type == AST_BINARY
                   && ast_binary_operator(cursor).type == TOKEN_PLUS) {
                ASTNode *cursor_left = ast_binary_left(cursor);
                ASTNode *cursor_right = ast_binary_right(cursor);
                const char *left_leaf_t =
                    infer_expression_type_name(ctx, cursor_left);
                const char *right_leaf_t =
                    infer_expression_type_name(ctx, cursor_right);
                if ((cursor_left != NULL && cursor_left->type == AST_STRING)
                    || (cursor_right != NULL
                        && cursor_right->type == AST_STRING)) {
                    is_string_literal_chain = true;
                }
                if ((left_leaf_t != NULL && strcmp(left_leaf_t, "String") == 0)
                    || (right_leaf_t != NULL
                        && strcmp(right_leaf_t, "String") == 0)) {
                    is_string = true;
                    break;
                }
                cursor = cursor_left;
            }
        }
        if (is_string || is_string_literal_chain) {
            return transpiler_region_concat(ctx, expr, left, right);
        }
    }

    if (op_type == TOKEN_EQUAL || op_type == TOKEN_NOT_EQUAL) {
        const char *lt = infer_expression_type_name(ctx, left_expr);
        const char *rt = infer_expression_type_name(ctx, right_expr);
        if ((lt != NULL && strcmp(lt, "String") == 0)
            || (rt != NULL && strcmp(rt, "String") == 0)) {
            char *result = NULL;
            if (op_type == TOKEN_EQUAL)
                result = strdup_fmt("pgy_string_equals(%s, %s)", left, right);
            else
                result = strdup_fmt("(!pgy_string_equals(%s, %s))", left, right);
            return result;
        }
    }

    if (op_type == TOKEN_LESS || op_type == TOKEN_LESS_EQUAL
        || op_type == TOKEN_GREATER || op_type == TOKEN_GREATER_EQUAL) {
        const char *lt = infer_expression_type_name(ctx, left_expr);
        const char *rt = infer_expression_type_name(ctx, right_expr);
        if ((lt != NULL && strcmp(lt, "String") == 0)
            || (rt != NULL && strcmp(rt, "String") == 0)) {
            const char *comparison = op_type == TOKEN_LESS ? "<" :
                op_type == TOKEN_LESS_EQUAL ? "<=" :
                op_type == TOKEN_GREATER ? ">" : ">=";
            return strdup_fmt("(pgy_string_compare(%s, %s) %s 0)",
                left, right, comparison);
        }
    }

    {
        const char *lt = infer_expression_type_name(ctx, left_expr);
        char lt_buf[128];
        const char *stable_lt = lt;
        ASTNode *overload;

        if (lt != NULL) {
            snprintf(lt_buf, sizeof(lt_buf), "%s", lt);
            stable_lt = lt_buf;
        }

        overload = find_operator_overload_decl(ctx, stable_lt, op_type);
        if (overload != NULL) {
            if (out_overload != NULL)
                *out_overload = overload;
            const char *suffix = pgy_operator_overload_suffix(op_type);
            char *operator_name = strdup_fmt("operator_%s_%s",
                suffix, stable_lt);
            const char *callable_symbol = operator_name != NULL
                ? transpiler_c_user_callable_reference_symbol(ctx,
                      operator_name)
                : NULL;
            char *result = operator_name != NULL
                ? strdup_fmt("%s(%s, %s)",
                      callable_symbol != NULL ? callable_symbol : operator_name,
                      left, right)
                : NULL;
            free(operator_name);
            return result;
        }
    }

    if (op_type == TOKEN_COALESCE) {
        const char *some_tag =
            pgy_codegen_match_variant_c_option_tag(PGY_MATCH_VARIANT_SOME);
        char *result = strdup_fmt(
            "(({ __auto_type _pgy_coalesce = %s; "
            "_pgy_coalesce.tag == %s ? _pgy_coalesce.value : (%s); }))",
            left, some_tag, right);
        return result;
    }

    return transpiler_emit_scalar_operation(op_type,
        infer_expression_type_name(ctx, left_expr),
        infer_expression_type_name(ctx, right_expr), left, right, right_expr);
}

char *
transpiler_emit_scalar_operation(PgyTokenType op_type, const char *lt,
    const char *rt, const char *left, const char *right, const ASTNode *right_expr)
{
    if (left == NULL || right == NULL || lt == NULL || rt == NULL)
        return NULL;
    const char *op = binary_op_to_c(op_type);
    if (strcmp(op, "?") == 0)
        return NULL;
    char *result;
    if (op_type == TOKEN_SLASH || op_type == TOKEN_PERCENT) {
        bool is_float_div = (lt != NULL
                && (strcmp(lt, "Float") == 0 || strcmp(lt, "Double") == 0))
            || (rt != NULL
                && (strcmp(rt, "Float") == 0 || strcmp(rt, "Double") == 0));
        /* Duration rides the i64 lane like Long (docs/181 SS2.3); the
         * i32 checked helpers would silently truncate the operands. */
        bool is_long_div = (lt != NULL && (strcmp(lt, "Long") == 0
                || strcmp(lt, "Duration") == 0))
            || (rt != NULL && (strcmp(rt, "Long") == 0
                || strcmp(rt, "Duration") == 0));
        bool rhs_is_safe_divisor_literal =
            !is_long_div
            && pgy_codegen_ast_number_is_safe_divisor_i32_literal(right_expr);
        if (!is_float_div && !rhs_is_safe_divisor_literal) {
            const char *helper = op_type == TOKEN_SLASH
                ? (is_long_div ? "pgy_checked_div_i64_export"
                               : "pgy_checked_div_i32_export")
                : (is_long_div ? "pgy_checked_mod_i64_export"
                               : "pgy_checked_mod_i32_export");
            result = strdup_fmt("%s(%s, %s)", helper, left, right);
        } else {
            result = strdup_fmt("(%s %s %s)", left, op, right);
        }
    } else {
        result = strdup_fmt("(%s %s %s)", left, op, right);
    }
    return result;
}

static bool
transpiler_binary_literal_operand(const ASTNode *operand)
{
    return operand != NULL && (operand->type == AST_NUMBER
        || operand->type == AST_STRING || operand->type == AST_BOOLEAN);
}

char *
transpiler_sequence_scalar_operation(TranspilerCtx *ctx, PgyTokenType op,
    const char *type, const char *left, const char *right, const ASTNode *right_expr)
{
    if (left == NULL || right == NULL || type == NULL)
        return NULL;
    char names[2][64];
    do {
        int id = ++ctx->tmp_counter;
        snprintf(names[0], sizeof(names[0]), "__pgy_update_left_%d", id);
        snprintf(names[1], sizeof(names[1]), "__pgy_update_right_%d", id);
    } while (lookup_typed_entry(ctx, names[0]) != NULL
        || lookup_typed_entry(ctx, names[1]) != NULL
        || strstr(left, names[0]) != NULL || strstr(left, names[1]) != NULL
        || strstr(right, names[0]) != NULL || strstr(right, names[1]) != NULL);
    char *operation = transpiler_emit_scalar_operation(op, type, type,
        names[0], names[1], right_expr);
    if (operation == NULL)
        return NULL;
    char *result = strdup_fmt(
        "({ __auto_type %s = (%s); __auto_type %s = (%s); %s; })",
        names[0], left, names[1], right, operation);
    free(operation);
    return result;
}

unsigned
transpiler_string_releases(TranspilerCtx *ctx, const ASTNode *expr)
{
    const MIRProgram *mir = transpiler_active_mir_identity(ctx);
    return mir ? pgy_string_site(mir->string_lifetime, ast_node_stable_id(expr)) : 0;
}

/* Operands are already sequenced. Save the consumer's result before retiring
 * its inputs, including when the result is itself the next temporary. */
char *
transpiler_consume_string_operands(const ASTNode *expr, unsigned plan,
    const char *operation, const char *const operands[])
{
    CodeBuf *buf = codebuf_create();
    if (!buf) return NULL;
    unsigned id = ast_node_stable_id(expr);
    if (plan & PGY_STRING_VOID)
        codebuf_write(buf, "({ %s; ", operation);
    else
        codebuf_write(buf, "({ __auto_type __pgy_result_%u = (%s); ", id, operation);
    for (unsigned i = 0; i < PGY_STRING_OPERANDS; i++) {
        if (!(plan & (1u << i))) continue;
        if (!operands[i]) { codebuf_destroy(buf); return NULL; }
        codebuf_write(buf, "free((void *)%s); ", operands[i]);
    }
    if (!(plan & PGY_STRING_VOID)) codebuf_write(buf, "__pgy_result_%u; ", id);
    codebuf_write(buf, "})");
    char *result = strdup_fmt("%s", buf->data);
    codebuf_destroy(buf);
    return result;
}

char *
emit_binary(ASTNode *expr, TranspilerCtx *ctx)
{
    ASTNode *left_expr = ast_binary_left(expr);
    ASTNode *right_expr = ast_binary_right(expr);
    PgyTokenType op = ast_binary_operator(expr).type;
    char *left = transpiler_binary_emit_operand(ctx, left_expr, "left");
    char *right = left != NULL
        ? transpiler_binary_emit_operand(ctx, right_expr, "right") : NULL;
    char *result = NULL;
    if (left == NULL || right == NULL)
        goto done;

    /* C already sequences these lazy operators. Literal pairs need no
     * storage and must remain usable in constant-expression contexts. */
    if (op == TOKEN_AND || op == TOKEN_OR || op == TOKEN_COALESCE
        || (transpiler_binary_literal_operand(left_expr)
            && transpiler_binary_literal_operand(right_expr))) {
        result = transpiler_binary_operation(expr, ctx, left, right, NULL);
    } else {
        char *names[2] = {NULL, NULL};
        for (unsigned i = 0; i < 2; ++i) {
            unsigned salt = 0;
            do {
                free(names[i]);
                names[i] = strdup_fmt("__pgy_binary_%u_%u_%u",
                    (unsigned)ast_node_stable_id(expr), i, salt++);
                if (names[i] == NULL)
                    break;
            } while (lookup_typed_entry(ctx, names[i]) != NULL
                     || find_callable_decl(ctx, names[i]) != NULL
                     || strstr(left, names[i]) != NULL
                     || strstr(right, names[i]) != NULL);
        }
        if (names[0] != NULL && names[1] != NULL) {
            ASTNode *overload = NULL;
            char *operation = transpiler_binary_operation(
                expr, ctx, names[0], names[1], &overload);
            if (operation != NULL && transpiler_operator_prepare_arguments(
                    ctx, expr, overload, &left, &right)) {
                unsigned plan = transpiler_string_releases(ctx, expr);
                if (plan & PGY_STRING_RELEASE_MASK) {
                    const char *operands[PGY_STRING_OPERANDS] = {names[0], names[1]};
                    char *consumed = transpiler_consume_string_operands(
                        expr, plan, operation, operands);
                    free(operation);
                    operation = consumed;
                }
                if (operation)
                    result = strdup_fmt(
                        "({ __auto_type %s = (%s); __auto_type %s = (%s); %s; })",
                        names[0], left, names[1], right, operation);
            }
            free(operation);
        }
        free(names[0]);
        free(names[1]);
    }
done:
    free(left);
    free(right);
    return result;
}
