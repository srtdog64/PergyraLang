#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "../transpiler.h"
#include "transpiler_context.h"
#include "transpiler_expr_type_infer.h"
#include "transpiler_format.h"
#include "transpiler_mir_emit_state.h"
#include "transpiler_mir_ssa_names.h"
#include "transpiler_symbols.h"
#include "transpiler_type_render.h"
#include "transpiler_type_require.h"

#include "../../common/string_compat.h"
#include "../../parser/ast_api.h"
#include "../../semantic/diag_codes.h"

static ASTNode *
transpiler_lambda_expected_return_type(TranspilerCtx *ctx, ASTNode *lambda)
{
    ASTNode *expected;

    if (ctx == NULL || lambda == NULL)
        return NULL;
    expected = ctx->expected_callable_type;
    if (expected == NULL || expected->type != AST_EVENT_HANDLER_TYPE)
        return NULL;
    if (ast_event_handler_param_count(expected)
        != ast_lambda_param_count(lambda)) {
        return NULL;
    }
    return ast_event_handler_return_type(expected);
}

static ASTNode *
transpiler_lambda_expected_param_type_at(TranspilerCtx *ctx, ASTNode *lambda,
                                         size_t param_index)
{
    ASTNode *expected;
    size_t param_count;

    if (ctx == NULL || lambda == NULL)
        return NULL;
    expected = ctx->expected_callable_type;
    if (expected == NULL || expected->type != AST_EVENT_HANDLER_TYPE)
        return NULL;
    param_count = ast_lambda_param_count(lambda);
    if (ast_event_handler_param_count(expected) != param_count)
        return NULL;
    if (param_index >= param_count)
        return NULL;
    return ast_event_handler_param_type(expected, param_index);
}

static bool
transpiler_infer_lambda_param_c_type_copy(TranspilerCtx *ctx,
                                          ASTNode *lambda_node,
                                          ASTNode *param_node,
                                          char *out,
                                          size_t out_size)
{
    const char *param_name = NULL;
    ASTNode *body = NULL;
    ASTNode *ret_value = NULL;

    if (out == NULL || out_size == 0)
        return false;
    out[0] = '\0';
    if (lambda_node == NULL || param_node == NULL)
        return false;
    if (param_node->type == AST_IDENTIFIER)
        param_name = ast_identifier_name(param_node);
    else if (param_node->type == AST_LET_DECL)
        param_name = ast_let_name(param_node);
    if (param_name == NULL || ast_lambda_return_type(lambda_node) == NULL)
        return false;

    body = ast_lambda_body(lambda_node);
    if (body == NULL)
        return false;
    if (body->type == AST_IDENTIFIER) {
        ret_value = body;
    } else if (body->type == AST_BLOCK
               && ast_block_statement_count(body) == 1
               && ast_block_statement(body, 0) != NULL
               && ast_block_statement(body, 0)->type == AST_RETURN) {
        ret_value = ast_return_value(ast_block_statement(body, 0));
    }

    if (ret_value != NULL
        && ret_value->type == AST_IDENTIFIER
        && ast_identifier_name(ret_value) != NULL
        && strcmp(ast_identifier_name(ret_value), param_name) == 0) {
        return pergyra_ast_type_to_c_copy_in_ctx(ctx,
            ast_lambda_return_type(lambda_node),
            out,
            out_size);
    }
    return false;
}

static bool
transpiler_lambda_param_c_type_copy(TranspilerCtx *ctx, ASTNode *lambda_node,
                                    ASTNode *param, size_t param_index,
                                    char *out, size_t out_size,
                                    const char **param_name_out)
{
    const char *param_name = NULL;
    const char *param_type = NULL;

    if (param_name_out != NULL)
        *param_name_out = NULL;
    if (param == NULL || out == NULL || out_size == 0)
        return false;
    out[0] = '\0';

    if (param->type == AST_LET_DECL) {
        ASTNode *param_type_ast = ast_let_type(param);
        param_name = ast_let_name(param);
        if (param_type_ast != NULL
            && pergyra_ast_type_to_c_copy_in_ctx(ctx, param_type_ast,
                out,
                out_size)) {
            param_type = out;
        } else {
            ASTNode *expected_param_type =
                transpiler_lambda_expected_param_type_at(ctx, lambda_node,
                    param_index);
            if (expected_param_type != NULL
                && pergyra_ast_type_to_c_copy_in_ctx(ctx, expected_param_type,
                    out, out_size)) {
                param_type = out;
            }
        }
    } else {
        ASTNode *expected_param_type =
            transpiler_lambda_expected_param_type_at(ctx, lambda_node,
                param_index);
        param_name = ast_identifier_name(param);
        if (expected_param_type != NULL
            && pergyra_ast_type_to_c_copy_in_ctx(ctx, expected_param_type,
                out, out_size)) {
            param_type = out;
        } else if (transpiler_infer_lambda_param_c_type_copy(ctx, lambda_node,
                param,
                out,
                out_size)) {
            param_type = out;
        }
    }
    if (param_name_out != NULL)
        *param_name_out = param_name;
    return param_type != NULL;
}

static bool
transpiler_emit_lambda_signature(ASTNode *node, TranspilerCtx *ctx,
                                 CodeBuf *out, const char *return_type,
                                 const char *lambda_name,
                                 bool declaration_only)
{
    codebuf_write(out, "\nstatic %s %s(", return_type, lambda_name);
    for (size_t i = 0; i < ast_lambda_param_count(node); i++) {
        ASTNode *param = ast_lambda_param(node, i);
        const char *param_name = NULL;
        char param_type_buf[256];
        if (i > 0)
            codebuf_write(out, ", ");
        if (!transpiler_lambda_param_c_type_copy(ctx, node, param,
                i,
                param_type_buf, sizeof(param_type_buf), &param_name)) {
            transpiler_set_backend_error_with_hints(ctx,
                PGY_CODE_C_TYPE_UNSUPPORTED,
                PGY_CAUSE_C_TYPE_UNSUPPORTED,
                PGY_FIX_USE_LLVM_BACKEND_OR_EXTEND_TRANSPILER,
                "cannot determine lambda parameter type for '%s' at argument %llu",
                lambda_name,
                (unsigned long long) i);
            return false;
        }
        codebuf_write(out, "%s %s", param_type_buf, param_name);
    }
    codebuf_write(out, declaration_only ? ");\n" : ")\n{\n");
    return true;
}

/* Render a captured name the way the lambda body and the enclosing scope render
 * it: resolve through the active SSA map to the versioned name, then to its C
 * identifier. Returns a malloc'd string the caller frees, or NULL when the name
 * is not SSA-versioned (use the source name verbatim). */
static char *
transpiler_capture_rendered_name(TranspilerCtx *ctx, const char *cap_name)
{
    const char *versioned = transpiler_resolve_active_ssa_name(ctx, cap_name);
    if (versioned == NULL)
        return NULL;
    return transpiler_render_ssa_name(ctx, versioned);
}

/* A hoisted block body is its own C function. Its returns capture into the
 * lambda's return type and run only the lambda's own defers: never the
 * enclosing function's defers, inout write-backs or region release, which
 * are not in scope there. */
typedef struct {
    CodeBuf *out;
    int indent;
    bool pjoin_give;
    bool pjoin_any;
    char return_type[sizeof(((TranspilerCtx *) 0)->current_return_type)];
    ASTNode *return_callable_type;
    bool region_scope_active;
    int mut_ref_param_count;
    int defer_body_counts[TRANSPILE_MAX_SCOPE_DEPTH];
} TranspilerLambdaBodyFrame;

static bool
transpiler_lambda_body_enter(TranspilerCtx *ctx,
                             TranspilerLambdaBodyFrame *frame,
                             const char *return_type_name)
{
    size_t length = return_type_name != NULL ? strlen(return_type_name) : 0;

    if (length == 0 || length >= sizeof(ctx->current_return_type)) {
        transpiler_set_backend_error_with_hints(ctx,
            PGY_CODE_C_TYPE_UNSUPPORTED, PGY_CAUSE_C_TYPE_UNSUPPORTED,
            PGY_FIX_USE_LLVM_BACKEND_OR_EXTEND_TRANSPILER,
            "C lambda block body has no bounded return type name");
        return false;
    }
    frame->out = ctx->out;
    frame->indent = ctx->indent;
    frame->pjoin_give = ctx->in_pjoin_give;
    frame->pjoin_any = ctx->in_pjoin_any;
    memcpy(frame->return_type, ctx->current_return_type,
        sizeof(frame->return_type));
    frame->return_callable_type = ctx->current_return_callable_type;
    frame->region_scope_active = ctx->region_scope_active;
    frame->mut_ref_param_count = ctx->mut_ref_param_count;
    memcpy(frame->defer_body_counts, ctx->defer_body_counts,
        sizeof(frame->defer_body_counts));
    ctx->out = ctx->wrappers;
    ctx->indent = 1;
    /* No join wrapper either: the body has no _pctx and its loops are not
     * join back-edges. */
    ctx->in_pjoin_give = false;
    ctx->in_pjoin_any = false;
    memcpy(ctx->current_return_type, return_type_name, length + 1);
    ctx->current_return_callable_type = NULL;
    ctx->region_scope_active = false;
    ctx->mut_ref_param_count = 0;
    for (int depth = 0; depth < ctx->defer_scope_depth
            && depth < TRANSPILE_MAX_SCOPE_DEPTH; depth++)
        ctx->defer_body_counts[depth] = 0;
    return true;
}

static void
transpiler_lambda_body_leave(TranspilerCtx *ctx,
                             const TranspilerLambdaBodyFrame *frame)
{
    ctx->out = frame->out;
    ctx->indent = frame->indent;
    ctx->in_pjoin_give = frame->pjoin_give;
    ctx->in_pjoin_any = frame->pjoin_any;
    memcpy(ctx->current_return_type, frame->return_type,
        sizeof(frame->return_type));
    ctx->current_return_callable_type = frame->return_callable_type;
    ctx->region_scope_active = frame->region_scope_active;
    ctx->mut_ref_param_count = frame->mut_ref_param_count;
    memcpy(ctx->defer_body_counts, frame->defer_body_counts,
        sizeof(frame->defer_body_counts));
}

/* Stage A closure environment ABI (docs/135). A lambda with recorded captures
 * lowers to: a per-lambda env struct, a closure struct {fn, env}, a hoisted
 * body that takes the env as a hidden leading parameter and reads each capture
 * through a shadow local, and a closure-literal value. The let-binding declares
 * the variable with the closure struct type and the call dispatches through
 * `clo.fn(&clo.env, args)`. Copy-capture only (value types); no aliasing. */
static char *
transpiler_emit_captured_lambda(ASTNode *node, TranspilerCtx *ctx,
                                int lambda_id, const char *return_type,
                                const char *return_type_name,
                                const char *lambda_name)
{
    size_t cap_count = ast_lambda_capture_count(node);
    /* Type names are keyed off the lambda's stable_id so the let-binding site
     * can recompute the closure struct type without threading codegen state. */
    char *env_type = strdup_fmt("pgy_lambda_env_%u", (unsigned) node->stable_id);
    char *clo_type = strdup_fmt("pgy_lambda_clo_%u", (unsigned) node->stable_id);
    CodeBuf *sig_params = codebuf_create();
    CodeBuf *fnptr_params = codebuf_create();
    CodeBuf *lit = NULL;
    char *result = NULL;
    ASTNode *body;

    if (env_type == NULL || clo_type == NULL
        || sig_params == NULL || fnptr_params == NULL)
        goto done;

    for (size_t i = 0; i < ast_lambda_param_count(node); i++) {
        ASTNode *param = ast_lambda_param(node, i);
        const char *param_name = NULL;
        char param_type_buf[256];
        if (!transpiler_lambda_param_c_type_copy(ctx, node, param, i,
                param_type_buf, sizeof(param_type_buf), &param_name)) {
            transpiler_set_backend_error_with_hints(ctx,
                PGY_CODE_C_TYPE_UNSUPPORTED, PGY_CAUSE_C_TYPE_UNSUPPORTED,
                PGY_FIX_USE_LLVM_BACKEND_OR_EXTEND_TRANSPILER,
                "cannot determine captured lambda parameter type at argument %llu",
                (unsigned long long) i);
            goto done;
        }
        codebuf_write(sig_params, ", %s %s", param_type_buf, param_name);
        codebuf_write(fnptr_params, ", %s", param_type_buf);
    }

    /* env struct + closure struct */
    codebuf_write(ctx->decls, "\ntypedef struct %s {\n", env_type);
    for (size_t i = 0; i < cap_count; i++) {
        char cap_c_type[256];
        if (!transpiler_require_type_name_c_type_copy(ctx,
                ast_lambda_capture_type_name(node, i), "lambda capture",
                cap_c_type, sizeof(cap_c_type)))
            goto done;
        codebuf_write(ctx->decls, "    %s %s;\n", cap_c_type,
            ast_lambda_capture_name(node, i));
    }
    codebuf_write(ctx->decls, "} %s;\n", env_type);
    codebuf_write(ctx->decls, "typedef struct %s {\n", clo_type);
    codebuf_write(ctx->decls, "    %s (*fn)(%s*%s);\n", return_type, env_type,
        fnptr_params->data);
    codebuf_write(ctx->decls, "    %s env;\n", env_type);
    codebuf_write(ctx->decls, "} %s;\n", clo_type);

    /* hoisted body: declaration + definition with the env as leading param */
    codebuf_write(ctx->decls, "static %s %s(%s* __pgy_env%s);\n",
        return_type, lambda_name, env_type, sig_params->data);
    codebuf_write(ctx->wrappers, "\nstatic %s %s(%s* __pgy_env%s)\n{\n",
        return_type, lambda_name, env_type, sig_params->data);
    for (size_t i = 0; i < cap_count; i++) {
        char cap_c_type[256];
        const char *cap_name = ast_lambda_capture_name(node, i);
        /* The body renders the captured name through the enclosing SSA map, so
         * the shadow local must use that rendered name (the env field keeps the
         * source name). */
        char *cap_rendered_owned = transpiler_capture_rendered_name(ctx, cap_name);
        const char *cap_ref = cap_rendered_owned != NULL
            ? cap_rendered_owned : cap_name;
        if (!transpiler_require_type_name_c_type_copy(ctx,
                ast_lambda_capture_type_name(node, i), "lambda capture",
                cap_c_type, sizeof(cap_c_type))) {
            free(cap_rendered_owned);
            goto done;
        }
        codebuf_write(ctx->wrappers, "    %s %s = __pgy_env->%s;\n",
            cap_c_type, cap_ref, cap_name);
        free(cap_rendered_owned);
    }

    body = ast_lambda_body(node);
    if (body != NULL && body->type == AST_BLOCK) {
        TranspilerLambdaBodyFrame frame;
        if (!transpiler_lambda_body_enter(ctx, &frame, return_type_name))
            goto done;
        emit_block(body, ctx);
        transpiler_lambda_body_leave(ctx, &frame);
    } else if (body != NULL) {
        char *expr = emit_expression(body, ctx);
        if (expr == NULL) {
            transpiler_set_backend_error_with_hints(ctx,
                PGY_CODE_C_TYPE_UNSUPPORTED, PGY_CAUSE_C_TYPE_UNSUPPORTED,
                PGY_FIX_USE_LLVM_BACKEND_OR_EXTEND_TRANSPILER,
                "captured lambda expression could not lower body expression");
            goto done;
        }
        write_indent_to(ctx->wrappers, 1);
        codebuf_write(ctx->wrappers, "return %s;\n", expr);
        free(expr);
    }
    codebuf_write(ctx->wrappers, "}\n");

    /* closure-literal value */
    lit = codebuf_create();
    if (lit == NULL)
        goto done;
    codebuf_write(lit, "(%s){ %s, { ", clo_type, lambda_name);
    for (size_t i = 0; i < cap_count; i++) {
        /* env init reads the capture in the enclosing scope, which renders
         * through the same SSA map. */
        const char *cap_name = ast_lambda_capture_name(node, i);
        char *cap_rendered_owned = transpiler_capture_rendered_name(ctx, cap_name);
        const char *cap_ref = cap_rendered_owned != NULL
            ? cap_rendered_owned : cap_name;
        if (i > 0)
            codebuf_write(lit, ", ");
        codebuf_write(lit, "%s", cap_ref);
        free(cap_rendered_owned);
    }
    codebuf_write(lit, " } }");
    result = pergyra_strdup(lit->data);

done:
    if (lit != NULL)
        codebuf_destroy(lit);
    if (sig_params != NULL)
        codebuf_destroy(sig_params);
    if (fnptr_params != NULL)
        codebuf_destroy(fnptr_params);
    free(env_type);
    free(clo_type);
    return result;
}

char *
emit_lambda_expr(ASTNode *node, TranspilerCtx *ctx)
{
    int lambda_id = ++ctx->tmp_counter;
    ASTNode *lambda_body = ast_lambda_body(node);
    ASTNode *lambda_return_type = ast_lambda_return_type(node);
    const char *return_type = NULL;
    char inferred_return_c_type_buf[256];
    char *return_type_owned = NULL;
    int saved_slot_var_count = ctx->slot_var_count;
    int saved_typed_var_count = ctx->typed_var_count;
    int saved_alias_var_count = ctx->alias_var_count;

    for (size_t i = 0; i < ast_lambda_param_count(node); i++) {
        ASTNode *param = ast_lambda_param(node, i);
        const char *param_name = NULL;
        char *param_type_name = NULL;

        if (param == NULL)
            continue;
        if (param->type == AST_LET_DECL) {
            param_name = ast_let_name(param);
            if (ast_let_type(param) != NULL)
                param_type_name = render_type_name_in_ctx(
                    ctx, ast_let_type(param));
        } else if (param->type == AST_IDENTIFIER) {
            ASTNode *expected_param_type =
                transpiler_lambda_expected_param_type_at(ctx, node, i);
            param_name = ast_identifier_name(param);
            if (expected_param_type != NULL)
                param_type_name = render_type_name_in_ctx(
                    ctx, expected_param_type);
        }
        if (param_name != NULL && param_type_name != NULL)
            register_typed_var(ctx, param_name, param_type_name);
        free(param_type_name);
    }

    if (lambda_return_type != NULL) {
        if (pergyra_ast_type_to_c_copy_in_ctx(ctx, lambda_return_type,
                inferred_return_c_type_buf,
                sizeof(inferred_return_c_type_buf))) {
            return_type = inferred_return_c_type_buf;
        }
    } else {
        ASTNode *expected_return_type =
            transpiler_lambda_expected_return_type(ctx, node);
        if (expected_return_type != NULL
            && pergyra_ast_type_to_c_copy_in_ctx(ctx,
                expected_return_type,
                inferred_return_c_type_buf,
                sizeof(inferred_return_c_type_buf))) {
            return_type = inferred_return_c_type_buf;
        }
    }
    if (return_type == NULL && lambda_body != NULL
        && lambda_body->type == AST_BLOCK) {
        return_type = "void";
    } else if (return_type == NULL && lambda_body != NULL) {
        const char *inferred_return_type =
            transpiler_expr_infer_type_name(ctx, lambda_body);
        if (inferred_return_type != NULL
            && transpiler_require_type_name_c_type_copy(ctx,
                inferred_return_type,
                "lambda inferred return",
                inferred_return_c_type_buf,
                sizeof(inferred_return_c_type_buf))) {
            return_type = inferred_return_c_type_buf;
        }
    }
    if (return_type == NULL) {
        transpiler_set_backend_error_with_hints(ctx,
            PGY_CODE_C_TYPE_UNSUPPORTED,
            PGY_CAUSE_C_TYPE_UNSUPPORTED,
            PGY_FIX_USE_LLVM_BACKEND_OR_EXTEND_TRANSPILER,
            "cannot determine lambda return type; explicit return type is required for non-block lambda bodies");
        transpiler_restore_local_binding_counts_local(
            ctx, saved_slot_var_count, saved_typed_var_count,
            saved_alias_var_count);
        return NULL;
    }
    return_type_owned = pergyra_strdup(return_type);
    if (return_type_owned == NULL) {
        transpiler_restore_local_binding_counts_local(
            ctx, saved_slot_var_count, saved_typed_var_count,
            saved_alias_var_count);
        return NULL;
    }
    return_type = return_type_owned;

    char *lambda_name = strdup_fmt("pgy_lambda_%d", lambda_id);
    if (lambda_name == NULL) {
        free(return_type_owned);
        transpiler_restore_local_binding_counts_local(
            ctx, saved_slot_var_count, saved_typed_var_count,
            saved_alias_var_count);
        return NULL;
    }

    /* The block body's returns capture into this type; it is chosen the
     * same way as the C return type above. */
    ASTNode *return_type_node = lambda_return_type != NULL
        ? lambda_return_type : transpiler_lambda_expected_return_type(ctx, node);
    char *return_type_name = return_type_node != NULL
        ? render_type_name_in_ctx(ctx, return_type_node) : pergyra_strdup("Void");

    if (ast_lambda_capture_count(node) > 0) {
        char *closure_value = transpiler_emit_captured_lambda(
            node, ctx, lambda_id, return_type, return_type_name, lambda_name);
        free(lambda_name);
        free(return_type_name);
        free(return_type_owned);
        transpiler_restore_local_binding_counts_local(
            ctx, saved_slot_var_count, saved_typed_var_count,
            saved_alias_var_count);
        return closure_value;
    }

    TranspilerLambdaBodyFrame frame;
    bool body_ready = transpiler_emit_lambda_signature(node, ctx, ctx->decls,
            return_type, lambda_name, true)
        && transpiler_emit_lambda_signature(node, ctx, ctx->wrappers,
            return_type, lambda_name, false)
        && (lambda_body == NULL || lambda_body->type != AST_BLOCK
            || transpiler_lambda_body_enter(ctx, &frame, return_type_name));
    free(return_type_name);
    if (!body_ready) {
        free(lambda_name);
        free(return_type_owned);
        transpiler_restore_local_binding_counts_local(
            ctx, saved_slot_var_count, saved_typed_var_count,
            saved_alias_var_count);
        return NULL;
    }

    if (lambda_body != NULL && lambda_body->type == AST_BLOCK) {
        emit_block(lambda_body, ctx);
        transpiler_lambda_body_leave(ctx, &frame);
    } else if (lambda_body != NULL) {
        char *expr = emit_expression(lambda_body, ctx);
        if (expr == NULL) {
            transpiler_set_backend_error_with_hints(ctx,
                PGY_CODE_C_TYPE_UNSUPPORTED,
                PGY_CAUSE_C_TYPE_UNSUPPORTED,
                PGY_FIX_USE_LLVM_BACKEND_OR_EXTEND_TRANSPILER,
                "C lambda expression could not lower body expression");
            free(lambda_name);
            free(return_type_owned);
            transpiler_restore_local_binding_counts_local(
                ctx, saved_slot_var_count, saved_typed_var_count,
                saved_alias_var_count);
            return NULL;
        }
        write_indent_to(ctx->wrappers, 1);
        codebuf_write(ctx->wrappers, "return %s;\n", expr);
        free(expr);
    }

    codebuf_write(ctx->wrappers, "}\n");
    free(return_type_owned);
    transpiler_restore_local_binding_counts_local(
        ctx, saved_slot_var_count, saved_typed_var_count,
        saved_alias_var_count);
    return lambda_name;
}
