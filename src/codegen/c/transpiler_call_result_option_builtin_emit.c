/*
 * Copyright (c) 2026 Pergyra Language Project
 * C backend Result/Option builtin call lowering.
 */

#include "transpiler_expr_stdlib_collection_support.h"
#include "transpiler_call_result_option_builtin_emit.h"

#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#include "../../common/string_compat.h"
#include "../../parser/ast_api.h"
#include "../../semantic/diag_codes.h"
#include "../codegen_match_variant_policy.h"
#include "transpiler_call_subject_arg_policy.h"
#include "transpiler_context.h"
#include "transpiler_expr_type_infer.h"
#include "transpiler_format.h"
#include "transpiler_option_context.h"
#include "transpiler_specialization_registry.h"
#include "../codegen_type_mapping.h"
#include "transpiler_type_require.h"
#include "transpiler_type_result_mapping_helpers.h"

typedef enum TranspilerResultOptionOp {
    TRANS_RESULT_OPTION_OP_NONE = 0,
    TRANS_RESULT_OPTION_OP_ERR,
    TRANS_RESULT_OPTION_OP_IS_ERR,
    TRANS_RESULT_OPTION_OP_IS_NONE,
    TRANS_RESULT_OPTION_OP_IS_OK,
    TRANS_RESULT_OPTION_OP_IS_SOME,
    TRANS_RESULT_OPTION_OP_NONE_VALUE,
    TRANS_RESULT_OPTION_OP_OK,
    TRANS_RESULT_OPTION_OP_SOME,
    TRANS_RESULT_OPTION_OP_UNWRAP,
    TRANS_RESULT_OPTION_OP_UNWRAP_ERR,
    TRANS_RESULT_OPTION_OP_UNWRAP_OPTION,
    TRANS_RESULT_OPTION_OP_UNWRAP_OR,
} TranspilerResultOptionOp;

typedef struct TranspilerResultOptionSpec {
    const char *name;
    TranspilerResultOptionOp op;
} TranspilerResultOptionSpec;

static int
transpiler_result_option_spec_compare(const void *key, const void *entry)
{
    const char *name = *(const char * const *)key;
    const TranspilerResultOptionSpec *spec =
        (const TranspilerResultOptionSpec *)entry;

    return strcmp(name, spec->name);
}

static TranspilerResultOptionOp
transpiler_result_option_lookup(const char *fn)
{
    static const TranspilerResultOptionSpec kTranspilerResultOptionSpecs[] = {
        { "IsErr", TRANS_RESULT_OPTION_OP_IS_ERR },
        { "IsNone", TRANS_RESULT_OPTION_OP_IS_NONE },
        { "IsOk", TRANS_RESULT_OPTION_OP_IS_OK },
        { "IsSome", TRANS_RESULT_OPTION_OP_IS_SOME },
        { "Unwrap", TRANS_RESULT_OPTION_OP_UNWRAP },
        { "UnwrapErr", TRANS_RESULT_OPTION_OP_UNWRAP_ERR },
        { "UnwrapOption", TRANS_RESULT_OPTION_OP_UNWRAP_OPTION },
        { "UnwrapOr", TRANS_RESULT_OPTION_OP_UNWRAP_OR },
    };
    const TranspilerResultOptionSpec *match;
    PgyCodegenMatchVariantKind variant_kind;

    if (fn == NULL)
        return TRANS_RESULT_OPTION_OP_NONE;
    variant_kind = pgy_codegen_match_variant_lookup(fn);
    switch (variant_kind) {
    case PGY_MATCH_VARIANT_ERR:
        return TRANS_RESULT_OPTION_OP_ERR;
    case PGY_MATCH_VARIANT_NONE_CTOR:
        return TRANS_RESULT_OPTION_OP_NONE_VALUE;
    case PGY_MATCH_VARIANT_OK:
        return TRANS_RESULT_OPTION_OP_OK;
    case PGY_MATCH_VARIANT_SOME:
        return TRANS_RESULT_OPTION_OP_SOME;
    default:
        break;
    }

    match = (const TranspilerResultOptionSpec *)bsearch(&fn,
        kTranspilerResultOptionSpecs,
        sizeof(kTranspilerResultOptionSpecs)
            / sizeof(kTranspilerResultOptionSpecs[0]),
        sizeof(kTranspilerResultOptionSpecs[0]),
        transpiler_result_option_spec_compare);
    return match != NULL ? match->op : TRANS_RESULT_OPTION_OP_NONE;
}

static char *
transpiler_result_option_emit_arg(TranspilerCtx *ctx,
                                  ASTNode *expr,
                                  const char *fn,
                                  const char *role)
{
    char *lowered = emit_expression(expr, ctx);
    if (lowered != NULL)
        return lowered;

    transpiler_set_backend_error_with_hints(ctx,
        PGY_CODE_C_TYPE_UNSUPPORTED,
        PGY_CAUSE_C_TYPE_UNSUPPORTED,
        PGY_FIX_USE_LLVM_BACKEND_OR_EXTEND_TRANSPILER,
        "C backend: %s could not lower %s expression",
        fn != NULL ? fn : "<Result/Option builtin>",
        role != NULL ? role : "argument");
    return NULL;
}

/* What Some, Ok or Err holds: an argument of the type its place declares, or
 * else of the type the checker sealed on the call. */
static const char *
transpiler_variant_payload_type(TranspilerCtx *ctx, ASTNode *call,
                                bool (*is_family)(const char *),
                                int argument, char *buf, size_t buf_size)
{
    char alias_buf[256];
    const char *type = ctx->expected_type != NULL
        ? transpiler_type_name_resolve_aliases(ctx, ctx->expected_type,
              alias_buf, sizeof(alias_buf)) : NULL;

    if (type == NULL || !is_family(type))
        type = ast_call_semantic_value_type_name(call);
    if (type == NULL || !is_family(type))
        return NULL;
    copy_constructed_arg_name_at(type, argument, buf, buf_size);
    return buf[0] != '\0' ? buf : NULL;
}

char *
emit_call_result_option_builtin(ASTNode *call,
                                ASTNode *callee,
                                TranspilerCtx *ctx,
                                bool *handled)
{
    /* Result<T, E> built-in functions:
     * - Ok/Err require explicit Result context from the surrounding type.
     * - IsOk/IsErr/Unwrap/UnwrapErr/UnwrapOr may also derive suffix from their Result
     *   operand when the surrounding expression context is not specific. */
    if (handled != NULL)
        *handled = false;
    if (callee->type == AST_IDENTIFIER) {
        const char *fn = ast_identifier_name(callee);
        size_t argc = ast_call_arg_count(call);
        ASTNode *arg0 = ast_call_argument(call, 0);
        ASTNode *arg1 = ast_call_argument(call, 1);
        TranspilerResultOptionOp op = transpiler_result_option_lookup(fn);
        bool is_result_ctor = op == TRANS_RESULT_OPTION_OP_OK
            || op == TRANS_RESULT_OPTION_OP_ERR;
        bool is_result_consumer = op == TRANS_RESULT_OPTION_OP_IS_OK
            || op == TRANS_RESULT_OPTION_OP_IS_ERR
            || op == TRANS_RESULT_OPTION_OP_UNWRAP
            || op == TRANS_RESULT_OPTION_OP_UNWRAP_ERR
            || op == TRANS_RESULT_OPTION_OP_UNWRAP_OR;
        char result_suffix[128] = {0};
        bool have_result_suffix = false;

        if (op == TRANS_RESULT_OPTION_OP_NONE)
            return NULL;
        if (handled != NULL)
            *handled = true;

        /* A consumer takes its specialization from the Result it reads; the
         * expected or return type around the call belongs to another value
         * (`let a: Int = UnwrapOr(r, 7)` inside a function returning
         * Result<Bool, String>). A constructor takes it from that context. */
        if (is_result_consumer) {
            char operand_alias[256];
            if (argc >= 1 && arg0 != NULL)
                have_result_suffix = transpiler_result_suffix_from_type_name(
                    transpiler_type_name_resolve_aliases(ctx,
                        transpiler_expr_infer_type_name(ctx, arg0),
                        operand_alias, sizeof(operand_alias)),
                    result_suffix, sizeof(result_suffix));
        } else if (is_result_ctor) {
            have_result_suffix = transpiler_result_suffix_from_context(
                ctx, result_suffix, sizeof(result_suffix));
        }

        if ((is_result_ctor || is_result_consumer) && !have_result_suffix) {
            transpiler_set_backend_error_with_hints(ctx, PGY_CODE_C_TYPE_UNSUPPORTED, PGY_CAUSE_C_TYPE_UNSUPPORTED, PGY_FIX_USE_LLVM_BACKEND_OR_EXTEND_TRANSPILER, "cannot derive Result<T, E> specialization for %s(); add explicit Result<T, E> type context",
                fn);
            return NULL;
        }

        if (op == TRANS_RESULT_OPTION_OP_OK && argc == 1) {
            char payload_buf[128];
            char *arg = transpiler_emit_stored_element(ctx, arg0,
                transpiler_variant_payload_type(ctx, call,
                    transpiler_type_name_is_result, 0, payload_buf,
                    sizeof(payload_buf)), fn);
            if (arg == NULL)
                return NULL;
            char *result = strdup_fmt("Ok_%s(%s)", result_suffix, arg);
            free(arg);
            return result;
        }
        if (op == TRANS_RESULT_OPTION_OP_ERR && argc == 1) {
            char payload_buf[128];
            char *arg = transpiler_emit_stored_element(ctx, arg0,
                transpiler_variant_payload_type(ctx, call,
                    transpiler_type_name_is_result, 1, payload_buf,
                    sizeof(payload_buf)), fn);
            if (arg == NULL)
                return NULL;
            char *result = strdup_fmt("Err_%s(%s)", result_suffix, arg);
            free(arg);
            return result;
        }
        if (op == TRANS_RESULT_OPTION_OP_IS_OK && argc == 1) {
            char *arg = transpiler_result_option_emit_arg(ctx, arg0, fn,
                "operand");
            if (arg == NULL)
                return NULL;
            char *result = strdup_fmt("IsOk_%s(%s)", result_suffix, arg);
            free(arg);
            return result;
        }
        if (op == TRANS_RESULT_OPTION_OP_IS_ERR && argc == 1) {
            char *arg = transpiler_result_option_emit_arg(ctx, arg0, fn,
                "operand");
            if (arg == NULL)
                return NULL;
            char *result = strdup_fmt("IsErr_%s(%s)", result_suffix, arg);
            free(arg);
            return result;
        }
        if (op == TRANS_RESULT_OPTION_OP_UNWRAP && argc == 1) {
            char *arg = transpiler_result_option_emit_arg(ctx, arg0, fn,
                "operand");
            if (arg == NULL)
                return NULL;
            char *result = strdup_fmt("Unwrap_%s(%s)", result_suffix, arg);
            free(arg);
            return result;
        }
        if (op == TRANS_RESULT_OPTION_OP_UNWRAP_ERR && argc == 1) {
            char *arg = transpiler_result_option_emit_arg(ctx, arg0, fn,
                "operand");
            if (arg == NULL)
                return NULL;
            char *result = strdup_fmt("UnwrapErr_%s(%s)", result_suffix, arg);
            free(arg);
            return result;
        }
        if (op == TRANS_RESULT_OPTION_OP_UNWRAP_OR && argc == 2) {
            char *arg = transpiler_result_option_emit_arg(ctx, arg0, fn,
                "operand");
            char *fallback = transpiler_result_option_emit_arg(ctx, arg1,
                fn, "fallback");
            if (arg == NULL || fallback == NULL) {
                free(arg);
                free(fallback);
                return NULL;
            }
            char *result = strdup_fmt("UnwrapOr_%s(%s, %s)", result_suffix, arg, fallback);
            free(arg);
            free(fallback);
            return result;
        }
        if (op == TRANS_RESULT_OPTION_OP_SOME && argc == 1) {
            char payload_buf[128];
            const char *payload = transpiler_variant_payload_type(ctx, call,
                transpiler_type_name_is_option, 0, payload_buf,
                sizeof(payload_buf));
            char *arg = transpiler_emit_stored_element(ctx, arg0, payload, fn);
            if (arg == NULL)
                return NULL;
            const char *inner = transpiler_expr_infer_type_name(ctx, arg0);
            if (inner == NULL || strstr(inner, "Unknown") != NULL)
                inner = payload;
            char inner_buf[128];
            char inner_alias[256];
            if (inner == NULL || inner[0] == '\0'
                || strcmp(inner, "Unknown") == 0) {
                if (transpiler_contextual_option_inner_type_copy(ctx,
                        inner_buf, sizeof(inner_buf))) {
                    inner = inner_buf;
                }
            }
            inner = transpiler_type_name_resolve_aliases(ctx, inner,
                inner_alias, sizeof(inner_alias));
            char suffix[128];
            if (!transpiler_option_suffix_from_inner_type_name(inner,
                    suffix, sizeof(suffix))) {
                free(arg);
                transpiler_set_backend_error_with_hints(ctx,
                    PGY_CODE_C_TYPE_UNSUPPORTED,
                    PGY_CAUSE_C_TYPE_UNSUPPORTED,
                    PGY_FIX_ANNOTATE_CONCRETE_TYPE,
                    "Some requires concrete payload type during C emission");
                return NULL;
            }
            /* Expression-only Option<T> values do not necessarily appear in
             * a routine signature or named local inventory.  Register the
             * specialization at the constructor that owns the concrete T so
             * later Some_/UnwrapOption_ emission cannot outrun its C ABI. */
            ensure_option_specialization_to(ctx, ctx->decls, inner);
            if (ctx->backend_error != NULL) {
                free(arg);
                return NULL;
            }
            /* A subject parameter, and self in a subject body, are carried
             * by address; Option<Subject> stores the value, as a subject
             * field does. */
            char *result = strdup_fmt(
                transpiler_call_arg_is_carried_by_address(ctx, arg0)
                    ? "Some_%s(*%s)" : "Some_%s(%s)",
                suffix, arg);
            free(arg);
            return result;
        }
        if (op == TRANS_RESULT_OPTION_OP_NONE_VALUE && argc == 0) {
            return transpiler_emit_none_with_context(ctx, call);
        }
        /* IsSome/IsNone/UnwrapOption take their specialization from the
         * whole Option<T> they read, named as the registry names it. */
        if ((op == TRANS_RESULT_OPTION_OP_IS_SOME
             || op == TRANS_RESULT_OPTION_OP_IS_NONE
             || op == TRANS_RESULT_OPTION_OP_UNWRAP_OPTION)
            && argc == 1) {
            const char *opt_type = transpiler_expr_infer_type_name(ctx, arg0);
            char option_suffix[128];
            if (!transpiler_option_suffix_from_type_name(opt_type,
                    option_suffix, sizeof(option_suffix))) {
                transpiler_set_backend_error_with_hints(ctx,
                    PGY_CODE_C_TYPE_UNSUPPORTED,
                    PGY_CAUSE_C_TYPE_UNSUPPORTED,
                    PGY_FIX_ANNOTATE_CONCRETE_TYPE,
                    "C backend: %s requires concrete Option<T>; inferred '%s'",
                    fn,
                    opt_type != NULL ? opt_type : "<unknown>");
                return NULL;
            }
            ensure_type_specializations_from_type_name_to(
                ctx, ctx->decls, opt_type);
            if (ctx->backend_error != NULL)
                return NULL;
            char *arg = transpiler_result_option_emit_arg(ctx, arg0, fn,
                "operand");
            if (arg == NULL)
                return NULL;
            char *result = strdup_fmt("%s_%s(%s)", fn, option_suffix, arg);
            free(arg);
            return result;
        }

        transpiler_set_backend_error_with_hints(ctx,
            PGY_CODE_C_TYPE_UNSUPPORTED,
            PGY_CAUSE_C_TYPE_UNSUPPORTED,
            PGY_FIX_ALIGN_ARG_TYPE,
            "C backend: Result/Option builtin '%s' received unsupported argument shape",
            fn != NULL ? fn : "<Result/Option builtin>");
        return NULL;
    }

    return NULL;
}
