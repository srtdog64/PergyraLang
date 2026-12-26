/*
 * Copyright (c) 2025 Pergyra Language Project
 * All rights reserved.
 *
 * C backend declarator rendering for function and event-handler types.
 */

#include <stdbool.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "transpiler_type_declarator.h"
#include "transpiler_context.h"
#include "transpiler_type_require.h"
#include "transpiler_type_render.h"
#include "../../common/string_compat.h"
#include "../../semantic/diag_codes.h"

static bool
declarator_ast_type_to_c_copy_in_ctx(TranspilerCtx *ctx, ASTNode *type_node,
                                     char *out, size_t out_size)
{
    if (out == NULL || out_size == 0)
        return false;
    return pergyra_ast_type_to_c_copy_in_ctx(ctx, type_node, out, out_size);
}

static char *
declarator_heap_fmt(TranspilerCtx *ctx, const char *fmt, ...)
{
    va_list ap;
    va_list ap2;
    int n;
    char *buf;

    va_start(ap, fmt);
    va_copy(ap2, ap);
    n = vsnprintf(NULL, 0, fmt, ap);
    va_end(ap);

    if (n < 0) {
        va_end(ap2);
        transpiler_set_backend_error_with_hints(ctx,
            PGY_CODE_C_TYPE_UNSUPPORTED,
            PGY_CAUSE_C_TYPE_UNSUPPORTED,
            PGY_FIX_USE_LLVM_BACKEND_OR_EXTEND_TRANSPILER,
            "C backend declarator formatting failed");
        return NULL;
    }

    buf = malloc((size_t)n + 1);
    if (buf == NULL) {
        va_end(ap2);
        transpiler_set_backend_error_with_hints(ctx,
            PGY_CODE_C_TYPE_UNSUPPORTED,
            PGY_CAUSE_C_TYPE_UNSUPPORTED,
            PGY_FIX_USE_LLVM_BACKEND_OR_EXTEND_TRANSPILER,
            "C backend declarator allocation failed");
        return NULL;
    }

    vsnprintf(buf, (size_t)n + 1, fmt, ap2);
    va_end(ap2);
    return buf;
}

static bool
declarator_require_ast_c_type_copy(TranspilerCtx *ctx,
                                   ASTNode *type_node,
                                   const char *surface,
                                   char *out,
                                   size_t out_size)
{
    if (declarator_ast_type_to_c_copy_in_ctx(ctx, type_node, out, out_size))
        return true;
    transpiler_set_backend_error_with_hints(ctx,
        PGY_CODE_C_TYPE_UNSUPPORTED,
        PGY_CAUSE_C_TYPE_UNSUPPORTED,
        PGY_FIX_ANNOTATE_CONCRETE_TYPE,
        "C backend declarator cannot render C type for %s",
        surface != NULL ? surface : "typed declaration");
    return false;
}

char *
pergyra_ast_typed_declarator_in_ctx(TranspilerCtx *ctx,
                                    ASTNode *type_node,
                                    const char *name)
{
    char type_buf[256];

    if (type_node == NULL)
        return declarator_heap_fmt(ctx, "void %s",
            name != NULL ? name : "value");

    if (type_node->type == AST_EVENT_HANDLER_TYPE) {
        char ret_type_buf[256];
        const char *ret_type = "void";
        CodeBuf *params = codebuf_create();
        char *result;

        ASTNode *return_type = ast_event_handler_return_type(type_node);
        if (return_type != NULL) {
            if (declarator_require_ast_c_type_copy(ctx,
                    return_type,
                    "event handler return type",
                    ret_type_buf, sizeof(ret_type_buf)))
                ret_type = ret_type_buf;
            else {
                codebuf_destroy(params);
                return NULL;
            }
        }

        if (params == NULL) {
            transpiler_set_backend_error_with_hints(ctx,
                PGY_CODE_C_TYPE_UNSUPPORTED,
                PGY_CAUSE_C_TYPE_UNSUPPORTED,
                PGY_FIX_USE_LLVM_BACKEND_OR_EXTEND_TRANSPILER,
                "C backend declarator parameter buffer allocation failed");
            return NULL;
        }

        size_t param_count = ast_event_handler_param_count(type_node);
        if (param_count == 0) {
            codebuf_write(params, "void");
        } else {
            for (size_t i = 0; i < param_count; i++) {
                char param_buf[256];
                if (i > 0)
                    codebuf_write(params, ", ");
                if (declarator_require_ast_c_type_copy(ctx,
                        ast_event_handler_param_type(type_node, i),
                        "event handler parameter type",
                        param_buf, sizeof(param_buf))) {
                    codebuf_write(params, "%s", param_buf);
                } else {
                    codebuf_destroy(params);
                    return NULL;
                }
            }
        }

        result = declarator_heap_fmt(ctx, "%s (*%s)(%s)", ret_type,
            name != NULL ? name : "value", params->data);
        codebuf_destroy(params);
        return result;
    }

    if (!declarator_require_ast_c_type_copy(ctx, type_node,
            "typed declarator", type_buf, sizeof(type_buf)))
        return NULL;
    return declarator_heap_fmt(ctx, "%s %s", type_buf,
        name != NULL ? name : "value");
}

char *
pergyra_ast_typed_declarator(ASTNode *type_node, const char *name)
{
    return pergyra_ast_typed_declarator_in_ctx(NULL, type_node, name);
}

char *
pergyra_func_pointer_declarator_from_decl_in_ctx(TranspilerCtx *ctx,
                                                 ASTNode *func_decl,
                                                 const char *name)
{
    CodeBuf *params = NULL;
    char ret_type_buf[256];
    const char *ret_type = "void";
    char *result = NULL;

    if (func_decl == NULL || func_decl->type != AST_FUNC_DECL)
        return declarator_heap_fmt(ctx, "void (*%s)(void)",
            name != NULL ? name : "value");

    params = codebuf_create();
    ASTNode *return_type = ast_func_return_type(func_decl);
    if (return_type != NULL) {
        if (declarator_require_ast_c_type_copy(ctx,
                return_type, "function pointer return type",
                ret_type_buf, sizeof(ret_type_buf)))
            ret_type = ret_type_buf;
        else {
            codebuf_destroy(params);
            return NULL;
        }
    }

    if (params == NULL) {
        transpiler_set_backend_error_with_hints(ctx,
            PGY_CODE_C_TYPE_UNSUPPORTED,
            PGY_CAUSE_C_TYPE_UNSUPPORTED,
            PGY_FIX_USE_LLVM_BACKEND_OR_EXTEND_TRANSPILER,
            "C backend declarator parameter buffer allocation failed");
        return NULL;
    }

    size_t param_count = ast_func_param_count(func_decl);
    if (param_count == 0) {
        codebuf_write(params, "void");
    } else {
        for (size_t i = 0; i < param_count; i++) {
            FuncParam *p = ast_func_param(func_decl, i);
            char param_buf[256];
            if (i > 0)
                codebuf_write(params, ", ");
            if (p == NULL || p->type == NULL
                || !declarator_require_ast_c_type_copy(ctx,
                    p->type, "function pointer parameter type",
                    param_buf, sizeof(param_buf))) {
                codebuf_destroy(params);
                return NULL;
            }
            codebuf_write(params, "%s", param_buf);
        }
    }

    result = declarator_heap_fmt(ctx, "%s (*%s)(%s)", ret_type,
        name != NULL ? name : "value", params->data);
    codebuf_destroy(params);
    return result;
}

char *
pergyra_func_pointer_declarator_from_decl(ASTNode *func_decl, const char *name)
{
    return pergyra_func_pointer_declarator_from_decl_in_ctx(
        NULL, func_decl, name);
}

/* Canonical callable signatures are sealed by MIR (not inferred from source
 * names). The semantic receipt admits only default-mode scalar/function
 * trees. Render C declarators inside-out so a returned function pointer
 * retains its own ordered parameter list. Match those same bounded trees. */
static char *
declarator_callable_tree(TranspilerCtx *ctx, const char **cursor,
                         const char *name, unsigned depth, size_t *nodes,
                         bool parameter)
{
    const char *p = *cursor;
    char *result = NULL;
    if (depth >= 32 || *nodes >= 256 || p == NULL)
        return NULL;
    ++*nodes;
    if (strncmp(p, "func(", 5) == 0) {
        CodeBuf *params = codebuf_create();
        char *derived = NULL;
        if (params == NULL) return NULL;
        p += 5;
        if (*p == ')') {
            codebuf_write(params, "void");
            if (params->len != 4) goto done;
        } else {
            for (;;) {
                char *param = declarator_callable_tree(ctx, &p, "",
                    depth + 1, nodes, true);
                if (param == NULL) goto done;
                size_t before = params->len;
                size_t len = strlen(param);
                codebuf_write(params, "%s%s", before ? ", " : "", param);
                free(param);
                if (params->len != before + len + (before ? 2 : 0))
                    goto done;
                if (*p != ',') break;
                ++p;
            }
        }
        if (strncmp(p, ")->", 3) != 0) goto done;
        p += 3;
        derived = declarator_heap_fmt(ctx, "(*%s)(%s)", name, params->data);
        if (derived != NULL)
            result = declarator_callable_tree(ctx, &p, derived,
                depth + 1, nodes, false);
    done:
        free(derived);
        codebuf_destroy(params);
        if (result != NULL) *cursor = p;
        return result;
    }

    /* Closed scalar leaf vocabulary from callable_occurrence_receipt.c.
     * No text interpolation or raw unknown type from a nested signature. */
    const char *const leaves[] = {
        "Int", "Long", "Float", "Double", "Bool", "String", "Duration", "Void"
    };
    size_t len = 0;
    while ((p[len] >= 'A' && p[len] <= 'Z') ||
           (p[len] >= 'a' && p[len] <= 'z')) ++len;
    if (len == 0 || (p[len] && p[len] != ',' && p[len] != ')'))
        return NULL;
    for (size_t i = 0; i < sizeof(leaves) / sizeof(leaves[0]); ++i) {
        char type_buf[256];
        const char *leaf = leaves[i];
        if (strlen(leaf) != len || strncmp(p, leaf, len) != 0)
            continue;
        if (parameter && strcmp(leaf, "Void") == 0) return NULL;
        if (!transpiler_require_type_name_c_type_copy(ctx, leaf,
                "nested callable scalar type", type_buf, sizeof(type_buf)))
            return NULL;
        result = declarator_heap_fmt(ctx, "%s%s%s", type_buf,
            name[0] ? " " : "", name);
        if (result != NULL) *cursor = p + len;
        return result;
    }
    return NULL;
}

static char *
declarator_nested_callable(TranspilerCtx *ctx, const char *type, const char *name)
{
    size_t nodes = 0;
    const char *cursor = type;
    char *decl = NULL;
    if (type != NULL && strlen(type) <= 4096)
        decl = declarator_callable_tree(ctx, &cursor, name, 0, &nodes, false);
    if (decl != NULL && *cursor == '\0')
        return decl;
    free(decl);
    transpiler_set_backend_error_with_hints(ctx,
        PGY_CODE_C_TYPE_UNSUPPORTED,
        PGY_CAUSE_C_TYPE_UNSUPPORTED,
        PGY_FIX_INSPECT_MIR_INVENTORY,
        "C backend nested callable type has an invalid or unsupported sealed signature");
    return NULL;
}

static bool
declarator_is_callable_name(const char *type)
{
    return type != NULL && strncmp(type, "func(", 5) == 0;
}

char *
pergyra_func_pointer_declarator_from_type_names_in_ctx(
    TranspilerCtx *ctx,
    const char *return_type_name,
    size_t param_count,
    char *const *param_type_names,
    const char *name)
{
    CodeBuf *params = NULL;
    char ret_type_buf[256];
    const char *ret_type = "void";
    char *result = NULL;

    const bool nested_return = declarator_is_callable_name(return_type_name);
    if (!nested_return && return_type_name != NULL && return_type_name[0] != '\0') {
        if (!transpiler_require_type_name_c_type_copy(ctx, return_type_name,
                "function pointer return type", ret_type_buf,
                sizeof(ret_type_buf))) {
            return NULL;
        }
        ret_type = ret_type_buf;
    }

    params = codebuf_create();
    if (params == NULL) {
        transpiler_set_backend_error_with_hints(ctx,
            PGY_CODE_C_TYPE_UNSUPPORTED,
            PGY_CAUSE_C_TYPE_UNSUPPORTED,
            PGY_FIX_USE_LLVM_BACKEND_OR_EXTEND_TRANSPILER,
            "C backend declarator parameter buffer allocation failed");
        return NULL;
    }

    if (param_count == 0) {
        codebuf_write(params, "void");
    } else {
        for (size_t i = 0; i < param_count; i++) {
            char param_buf[256];
            if (i > 0)
                codebuf_write(params, ", ");
            if (param_type_names == NULL || param_type_names[i] == NULL) {
                codebuf_destroy(params);
                return NULL;
            }
            if (declarator_is_callable_name(param_type_names[i])) {
                char *param = declarator_nested_callable(ctx,
                    param_type_names[i], "");
                if (param == NULL) {
                    codebuf_destroy(params);
                    return NULL;
                }
                size_t before = params->len, len = strlen(param);
                codebuf_write(params, "%s", param);
                free(param);
                if (params->len != before + len) {
                    codebuf_destroy(params);
                    return NULL;
                }
                continue;
            }
            if (!transpiler_require_type_name_c_type_copy(ctx,
                    param_type_names[i],
                    "function pointer parameter type",
                    param_buf, sizeof(param_buf))) {
                codebuf_destroy(params);
                return NULL;
            }
            codebuf_write(params, "%s", param_buf);
        }
    }

    if (nested_return) {
        char *derived = declarator_heap_fmt(ctx, "(*%s)(%s)",
            name != NULL ? name : "value", params->data);
        if (derived != NULL)
            result = declarator_nested_callable(ctx, return_type_name, derived);
        free(derived);
    } else {
        result = declarator_heap_fmt(ctx, "%s (*%s)(%s)", ret_type,
            name != NULL ? name : "value", params->data);
    }
    codebuf_destroy(params);
    return result;
}

char *
pergyra_func_signature_declarator_from_callable_sig_in_ctx(
    TranspilerCtx *ctx,
    const MIRCallableSig *return_sig,
    const char *name,
    const char *params_sig)
{
    const char *outer_params =
        params_sig != NULL && params_sig[0] != '\0' ? params_sig : "void";
    char *derived, *result;
    if (return_sig == NULL || !return_sig->is_callable)
        return NULL;
    if (return_sig->param_count > 0 && return_sig->param_type_names == NULL) {
        transpiler_set_backend_error_with_hints(ctx,
            PGY_CODE_C_TYPE_UNSUPPORTED,
            PGY_CAUSE_C_TYPE_UNSUPPORTED,
            PGY_FIX_INSPECT_MIR_INVENTORY,
            "C backend returned callable signature is missing parameter type facts");
        return NULL;
    }
    derived = declarator_heap_fmt(ctx, "%s(%s)",
        name != NULL ? name : "value", outer_params);
    if (derived == NULL) return NULL;
    result = pergyra_func_pointer_declarator_from_type_names_in_ctx(
        ctx, return_sig->return_type_name, return_sig->param_count,
        return_sig->param_type_names, derived);
    free(derived);
    return result;
}

char *
pergyra_func_signature_declarator_in_ctx(TranspilerCtx *ctx,
                                         ASTNode *return_type,
                                         const char *name,
                                         const char *params_sig)
{
    const char *fn_name = name != NULL ? name : "value";
    const char *sig = (params_sig != NULL && params_sig[0] != '\0')
        ? params_sig : "void";
    char return_type_buf[256];

    if (return_type != NULL && return_type->type == AST_EVENT_HANDLER_TYPE) {
        CodeBuf *handler_params = codebuf_create();
        char ret_type_buf[256];
        const char *ret_type = "void";
        char *result;

        ASTNode *handler_return_type =
            ast_event_handler_return_type(return_type);
        if (handler_return_type != NULL) {
            if (declarator_require_ast_c_type_copy(ctx,
                    handler_return_type,
                    "returned event handler return type",
                    ret_type_buf, sizeof(ret_type_buf)))
                ret_type = ret_type_buf;
            else {
                codebuf_destroy(handler_params);
                return NULL;
            }
        }

        if (handler_params == NULL) {
            transpiler_set_backend_error_with_hints(ctx,
                PGY_CODE_C_TYPE_UNSUPPORTED,
                PGY_CAUSE_C_TYPE_UNSUPPORTED,
                PGY_FIX_USE_LLVM_BACKEND_OR_EXTEND_TRANSPILER,
                "C backend declarator parameter buffer allocation failed");
            return NULL;
        }

        size_t handler_param_count =
            ast_event_handler_param_count(return_type);
        if (handler_param_count == 0) {
            codebuf_write(handler_params, "void");
        } else {
            for (size_t i = 0; i < handler_param_count; i++) {
                char param_buf[256];
                if (i > 0)
                    codebuf_write(handler_params, ", ");
                if (declarator_require_ast_c_type_copy(ctx,
                        ast_event_handler_param_type(return_type, i),
                        "returned event handler parameter type",
                        param_buf, sizeof(param_buf))) {
                    codebuf_write(handler_params, "%s", param_buf);
                } else {
                    codebuf_destroy(handler_params);
                    return NULL;
                }
            }
        }

        result = declarator_heap_fmt(ctx, "%s (*%s(%s))(%s)", ret_type,
            fn_name, sig, handler_params->data);
        codebuf_destroy(handler_params);
        return result;
    }

    if (return_type == NULL) {
        memcpy(return_type_buf, "void", sizeof("void"));
    } else if (!declarator_require_ast_c_type_copy(ctx, return_type,
            "function return type",
            return_type_buf, sizeof(return_type_buf))) {
        return NULL;
    }
    /* A `-> Never` function never returns to its caller (docs/205 L1b). */
    if (return_type != NULL && ast_type_name(return_type) != NULL
        && strcmp(ast_type_name(return_type), "Never") == 0) {
        return declarator_heap_fmt(ctx, "PGY_RUNTIME_NORETURN %s %s(%s)",
            return_type_buf, fn_name, sig);
    }
    return declarator_heap_fmt(ctx, "%s %s(%s)",
        return_type_buf, fn_name, sig);
}

char *
pergyra_func_signature_declarator(ASTNode *return_type, const char *name,
                                  const char *params_sig)
{
    return pergyra_func_signature_declarator_in_ctx(
        NULL, return_type, name, params_sig);
}
