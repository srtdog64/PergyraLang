/*
 * Copyright (c) 2025 Pergyra Language Project
 * All rights reserved.
 *
 * Type Checker Option/Result stdlib variant builtin dispatch.
 */

#include <stdlib.h>
#include <string.h>

#include "type_checker_internal.h"
#include "../callable_capability_inference.h"
#include "type_checker_builtins_internal.h"
#include "../array_storage_release_owner.h"
#include "../indexed_string_borrow_owner.h"
#include "../indexed_string_permanent_element.h"
#include "../diag_codes.h"
#include "../function_param_flow/function_param_publication_owner.h"
#include "../../common/match_variant_policy.h"

typedef enum StdlibVariantBuiltinKind {
    STDLIB_VARIANT_UNKNOWN = 0,
    STDLIB_VARIANT_IS_OK,
    STDLIB_VARIANT_IS_ERR,
    STDLIB_VARIANT_SOME,
    STDLIB_VARIANT_NONE,
    STDLIB_VARIANT_IS_SOME,
    STDLIB_VARIANT_IS_NONE,
    STDLIB_VARIANT_UNWRAP_OPTION,
    STDLIB_VARIANT_UNWRAP,
    STDLIB_VARIANT_UNWRAP_ERR,
    STDLIB_VARIANT_UNWRAP_OR
} StdlibVariantBuiltinKind;

typedef struct StdlibVariantBuiltinSpec {
    const char *name;
    StdlibVariantBuiltinKind kind;
} StdlibVariantBuiltinSpec;

static int
stdlib_variant_builtin_compare(const void *key, const void *entry)
{
    const char *name = *(const char * const *)key;
    const StdlibVariantBuiltinSpec *spec =
        (const StdlibVariantBuiltinSpec *)entry;

    return strcmp(name, spec->name);
}

static Type *
stdlib_variant_normalize_type(Type *type)
{
    return type != NULL ? type : TYPE_UNKNOWN;
}

/* Optional dependence requires resolved payload types. A routine's own type
 * parameter is resolved: the relation says only that the result depends on
 * the operand, which holds for every T. Without it a generic routine's
 * summary was unsupported where the same routine for one type was current. */
static bool stdlib_variant_relation_type_ready(const Type *type)
{
    if (type == NULL || type == TYPE_UNKNOWN) return false;
    if (type->kind == TYPE_KIND_CONSTRUCTED)
        for (size_t i = 0; i < type_constructed_arg_count(type); i++)
            if (!stdlib_variant_relation_type_ready(type_constructed_arg(type, i))) return false;
    return true;
}

/* Records the checker's type for the call's value (Some and the unwraps) so
 * backends and MIR read it instead of re-deriving it. */
static void
stdlib_variant_seal_value_type(ASTNode *expr, const Type *type,
                               SemanticContext *ctx)
{
    if (type == NULL || type->name == NULL)
        return;
    if (!ast_call_set_semantic_value_type_name_copy(expr, type->name))
        semantic_error(ctx, expr,
            "Out of memory while recording the call's value type");
}

/* The type an unwrap yields: the operand's payload or its error. MIR types a
 * local from it, and the value stays part of the operand. */
static Type *
stdlib_variant_unwrapped(ASTNode *expr, const Type *operand, Type *side,
                         SemanticContext *ctx)
{
    Type *value = stdlib_variant_normalize_type(side);

    if (value != TYPE_UNKNOWN)
        stdlib_variant_seal_value_type(expr, value, ctx);
    if (!ctx->has_error && stdlib_variant_relation_type_ready(value) &&
        semantic_param_publication_pending(ctx) &&
        !semantic_param_publication_record_checked_result_relation(ctx, expr, operand, value, 0, 0))
        semantic_error(ctx, expr, "Checked unwrap result relation publication failed");
    return value;
}

/* The Result this call reads. An operand of another known type is refused
 * here; without this the program reached the backends, which report the
 * failure without its source line. */
static Type *
stdlib_variant_result_operand(ASTNode *expr, const char *name,
                              const char *option_form, SemanticContext *ctx)
{
    ASTNode *operand = ast_call_argument(expr, 0);
    Type *type = stdlib_variant_normalize_type(
        type_check_expression(operand, ctx));

    if (type == TYPE_UNKNOWN || type_is_constructed_named(type, "Result"))
        return type;
    if (type_is_constructed_named(type, "Option"))
        semantic_error_with_hints(ctx, PGY_CODE_SEM_BUILTIN_ARGS_INVALID,
            PGY_CAUSE_BUILTIN_SIGNATURE_MISMATCH,
            PGY_FIX_MATCH_BUILTIN_SIGNATURE, operand,
            "%s requires a Result, got '%s'; for an Option use %s", name,
            type_name_or_unknown(type), option_form);
    else
        semantic_error_with_hints(ctx, PGY_CODE_SEM_BUILTIN_ARGS_INVALID,
            PGY_CAUSE_BUILTIN_SIGNATURE_MISMATCH,
            PGY_FIX_MATCH_BUILTIN_SIGNATURE, operand,
            "%s requires a Result, got '%s'", name,
            type_name_or_unknown(type));
    return TYPE_UNKNOWN;
}

static StdlibVariantBuiltinKind
stdlib_variant_builtin_kind(const char *name)
{
    static const StdlibVariantBuiltinSpec specs[] = {
        { "IsErr", STDLIB_VARIANT_IS_ERR },
        { "IsNone", STDLIB_VARIANT_IS_NONE },
        { "IsOk", STDLIB_VARIANT_IS_OK },
        { "IsSome", STDLIB_VARIANT_IS_SOME },
        { "Unwrap", STDLIB_VARIANT_UNWRAP },
        { "UnwrapErr", STDLIB_VARIANT_UNWRAP_ERR },
        { "UnwrapOption", STDLIB_VARIANT_UNWRAP_OPTION },
        { "UnwrapOr", STDLIB_VARIANT_UNWRAP_OR }
    };
    const StdlibVariantBuiltinSpec *match;
    PgyMatchVariantKind variant_kind;

    if (name == NULL)
        return STDLIB_VARIANT_UNKNOWN;
    variant_kind = pgy_match_variant_lookup(name);
    if (variant_kind == PGY_MATCH_VARIANT_SOME)
        return STDLIB_VARIANT_SOME;
    if (variant_kind == PGY_MATCH_VARIANT_NONE_CTOR)
        return STDLIB_VARIANT_NONE;
    match = (const StdlibVariantBuiltinSpec *)bsearch(
        &name, specs, sizeof(specs) / sizeof(specs[0]), sizeof(specs[0]),
        stdlib_variant_builtin_compare);
    return match != NULL ? match->kind : STDLIB_VARIANT_UNKNOWN;
}

Type *
type_check_stdlib_variant_builtin_call(ASTNode *expr, const char *name,
                                       SemanticContext *ctx,
                                       bool *handled_out)
{
    StdlibVariantBuiltinKind kind = stdlib_variant_builtin_kind(name);

    if (kind == STDLIB_VARIANT_UNKNOWN) {
        if (handled_out != NULL)
            *handled_out = false;
        return TYPE_UNKNOWN;
    }
    if (handled_out != NULL)
        *handled_out = true;

    switch (kind) {
    case STDLIB_VARIANT_IS_OK:
    case STDLIB_VARIANT_IS_ERR:
        if (!check_call_arity(expr, 1, name, ctx))
            return TYPE_UNKNOWN;
        stdlib_variant_result_operand(expr, name,
            kind == STDLIB_VARIANT_IS_OK ? "IsSome" : "IsNone", ctx);
        return TYPE_BOOL;
    case STDLIB_VARIANT_SOME:
        if (!check_call_arity(expr, 1, name, ctx))
            return TYPE_UNKNOWN;
        {
            ASTNode *value = ast_call_argument(expr, 0);
            Type *payload = stdlib_variant_normalize_type(
                type_check_stored_value_at_typed_site(value,
                    ctx->expected_result_constructor == expr
                        ? type_constructed_arg(ctx->expected_result_type, 0)
                        : NULL, ctx));
            callable_capability_record_retained_value(ctx, expr, value, payload);
            Type *option_type;
            if (semantic_reject_affine_aggregate_storage(
                    value, payload, ctx, "Option Some payload"))
                return TYPE_UNKNOWN;
            if (type_equals(payload, TYPE_STRING) &&
                semantic_indexed_string_permanent_record(ctx, value, expr, 0) == INDEXED_STRING_PERMANENT_NOT_APPLICABLE)
                semantic_indexed_string_borrow_call_argument(value, NULL, NULL, 0, false, ctx);
            semantic_array_storage_escape(value, payload, ctx);
            option_type = wrap_constructed(TYPE_OPTION, payload);
            /* Native LLVM lays out Some(x) from this type when no consumer
             * declares an Option type for it; MIR types a local from it. */
            if (payload != TYPE_UNKNOWN)
                stdlib_variant_seal_value_type(expr, option_type, ctx);
            if (!ctx->has_error && stdlib_variant_relation_type_ready(payload) &&
                semantic_param_publication_pending(ctx) &&
                !semantic_param_publication_record_checked_result_relation(ctx, expr, payload, option_type, 0, 0))
                semantic_error(ctx, expr, "Checked Some result relation publication failed");
            return option_type;
        }
    case STDLIB_VARIANT_NONE:
        if (!check_call_arity(expr, 0, name, ctx))
            return TYPE_UNKNOWN;
        {
            Type *none = type_check_contextual_none_type(expr, ctx);
            if (none == NULL) return wrap_constructed(TYPE_OPTION, TYPE_UNKNOWN);
            stdlib_variant_seal_value_type(expr, none, ctx);
            return none;
        }
    case STDLIB_VARIANT_IS_SOME:
    case STDLIB_VARIANT_IS_NONE: {
        Type *ot;
        if (!check_call_arity(expr, 1, name, ctx))
            return TYPE_UNKNOWN;
        ot = stdlib_variant_normalize_type(
            type_check_expression(ast_call_argument(expr, 0), ctx));
        if (!type_is_constructed_named(ot, "Option")) {
            semantic_error_with_hints(ctx, PGY_CODE_SEM_BUILTIN_ARGS_INVALID,
                PGY_CAUSE_BUILTIN_SIGNATURE_MISMATCH,
                PGY_FIX_MATCH_BUILTIN_SIGNATURE, ast_call_argument(expr, 0),
                "%s requires Option<T>, got '%s'", name,
                type_name_or_unknown(ot));
            return TYPE_UNKNOWN;
        }
        return TYPE_BOOL;
    }
    case STDLIB_VARIANT_UNWRAP_OPTION: {
        Type *ot;
        if (!check_call_arity(expr, 1, name, ctx))
            return TYPE_UNKNOWN;
        ot = stdlib_variant_normalize_type(
            type_check_expression(ast_call_argument(expr, 0), ctx));
        if (type_is_constructed_named(ot, "Option"))
            return stdlib_variant_unwrapped(expr, ot,
                type_get_constructed_arg(ot, 0), ctx);
        semantic_error_with_hints(ctx, PGY_CODE_SEM_BUILTIN_ARGS_INVALID,
            PGY_CAUSE_BUILTIN_SIGNATURE_MISMATCH,
            PGY_FIX_MATCH_BUILTIN_SIGNATURE, ast_call_argument(expr, 0),
            "UnwrapOption requires Option<T>, got '%s'",
            type_name_or_unknown(ot));
        return TYPE_UNKNOWN;
    }
    case STDLIB_VARIANT_UNWRAP: {
        Type *rt;
        if (!check_call_arity(expr, 1, name, ctx))
            return TYPE_UNKNOWN;
        rt = stdlib_variant_result_operand(expr, name, "UnwrapOption", ctx);
        if (type_is_constructed_named(rt, "Result"))
            return stdlib_variant_unwrapped(expr, rt,
                type_get_constructed_arg(rt, 0), ctx);
        return TYPE_UNKNOWN;
    }
    case STDLIB_VARIANT_UNWRAP_ERR: {
        /* Result<T> names no error type: its Err carries a message. */
        Type *rt;
        if (!check_call_arity(expr, 1, name, ctx))
            return TYPE_UNKNOWN;
        rt = stdlib_variant_normalize_type(
            type_check_expression(ast_call_argument(expr, 0), ctx));
        if (type_is_constructed_named(rt, "Result")
            && type_constructed_arg_count(rt) == 2)
            return stdlib_variant_unwrapped(expr, rt,
                type_get_constructed_arg(rt, 1), ctx);
        if (type_is_constructed_named(rt, "Result")
            && type_constructed_arg_count(rt) == 1)
            return stdlib_variant_unwrapped(expr, rt, TYPE_STRING, ctx);
        semantic_error_with_hints(ctx, PGY_CODE_SEM_BUILTIN_ARGS_INVALID,
            PGY_CAUSE_BUILTIN_SIGNATURE_MISMATCH,
            PGY_FIX_MATCH_BUILTIN_SIGNATURE, ast_call_argument(expr, 0),
            "UnwrapErr requires a Result, got '%s'",
            type_name_or_unknown(rt));
        return TYPE_UNKNOWN;
    }
    case STDLIB_VARIANT_UNWRAP_OR: {
        Type *rt;
        if (!check_call_arity(expr, 2, name, ctx))
            return TYPE_UNKNOWN;
        rt = stdlib_variant_result_operand(expr, name, "??", ctx);
        type_check_expression(ast_call_argument(expr, 1), ctx);
        if (type_is_constructed_named(rt, "Result"))
            return stdlib_variant_unwrapped(expr, rt,
                type_get_constructed_arg(rt, 0), ctx);
        return TYPE_UNKNOWN;
    }
    default:
        if (handled_out != NULL)
            *handled_out = false;
        return TYPE_UNKNOWN;
    }
}
