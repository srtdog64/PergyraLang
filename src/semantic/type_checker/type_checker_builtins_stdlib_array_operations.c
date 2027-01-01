#include "type_checker_builtins_stdlib_array_shared.h"

static Type *
type_check_stdlib_array_drop_storage(ASTNode *expr, const char *name, SemanticContext *ctx, ASTNode *arg0)
{
    if (!check_call_arity(expr, 1, name, ctx))
        return TYPE_UNKNOWN;
    Type *arr = stdlib_array_normalize_type(type_check_expression(arg0, ctx));
    if (arr == TYPE_UNKNOWN || reject_array_storage_invalidation_with_live_slice(
            arg0, "ArrayDrop", ctx)
        || !semantic_array_storage_admit_drop(arg0, arr, ctx)
        || !semantic_array_storage_record_defer_release(arg0, false, ctx)
        || !semantic_collection_owned_element_requirement_record_storage_drop(expr, arg0, ctx))
        return TYPE_UNKNOWN;
    return TYPE_VOID;
}

static Type *
type_check_stdlib_array_drop_owned_strings(ASTNode *expr, const char *name, SemanticContext *ctx, ASTNode *arg0)
{
    Type *arr;
    Type *inner;
    if (!check_call_arity(expr, 1, name, ctx))
        return TYPE_UNKNOWN;
    arr = stdlib_array_normalize_type(type_check_expression(arg0, ctx));
    if (reject_invalid_array_mutator_receiver(
            arg0, arr, "ArrayDropOwnedStrings", ctx))
        return TYPE_UNKNOWN;
    if (reject_array_storage_invalidation_with_live_slice(
            arg0, "ArrayDropOwnedStrings", ctx))
        return TYPE_UNKNOWN;
    if (!semantic_indexed_string_borrow_owner_transfer_allowed(arg0, ctx)
        || !semantic_collection_admit_owned_string_drop(arg0, ctx)
        || !semantic_array_storage_record_defer_release(arg0, true, ctx))
        return TYPE_UNKNOWN;
    inner = type_is_constructed_named(arr, "Array")
        ? type_get_constructed_arg(arr, 0) : NULL;
    if (inner == NULL || !type_equals(inner, TYPE_STRING)) {
        semantic_error_with_hints(ctx, PGY_CODE_SEM_BUILTIN_ARGS_INVALID,
            PGY_CAUSE_BUILTIN_SIGNATURE_MISMATCH,
            PGY_FIX_MATCH_BUILTIN_SIGNATURE, arg0,
            "ArrayDropOwnedStrings requires Array<String>, got '%s'",
            type_name_or_unknown(arr));
    } else if (!semantic_collection_record_call_effect(
                   expr, arg0, PGY_COLLECTION_EFFECT_DROP, ctx)) {
        semantic_error(ctx, expr,
            "Could not seal Array<String> ownership transition receipt");
        return TYPE_UNKNOWN;
    } else if (!semantic_collection_owned_element_requirement_record_deep_drop(
                   expr, arg0, arr, ctx)) {
        return TYPE_UNKNOWN;
    } else {
        if (!consume_array_storage_binding(arg0, ctx))
            return TYPE_UNKNOWN;
        semantic_indexed_string_borrow_invalidate_deep_drop(arg0, ctx);
    }
    return TYPE_VOID;
}

static Type *
type_check_stdlib_compiler_retire_array_storage(ASTNode *expr, const char *name, SemanticContext *ctx, ASTNode *arg0)
{
    Type *arr;
    if (!compiler_retire_array_storage_context_ready(ctx)) {
        semantic_error_with_hints(ctx,
            PGY_CODE_SEM_BUILTIN_ARGS_INVALID,
            PGY_CAUSE_BUILTIN_SIGNATURE_MISMATCH,
            PGY_FIX_MATCH_BUILTIN_SIGNATURE, expr,
            "CompilerRetireArrayStorage is restricted to self-host storage lifetime owners");
        return TYPE_UNKNOWN;
    }
    if (!check_call_arity(expr, 1, name, ctx))
        return TYPE_UNKNOWN;
    if (arg0 == NULL || arg0->type != AST_IDENTIFIER) {
        semantic_error_with_hints(ctx,
            PGY_CODE_SEM_BUILTIN_ARGS_INVALID,
            PGY_CAUSE_BUILTIN_SIGNATURE_MISMATCH,
            PGY_FIX_BIND_TO_NAMED_VARIABLE_BEFORE_MOVE, arg0,
            "CompilerRetireArrayStorage requires one named owned Array<T> binding");
        return TYPE_UNKNOWN;
    }
    arr = stdlib_array_normalize_type(type_check_expression(arg0, ctx));
    if (reject_non_inout_param_collection_mutator_receiver(
            arg0, arr, "CompilerRetireArrayStorage", "array", ctx))
        return TYPE_UNKNOWN;
    if (reject_array_storage_invalidation_with_live_slice(
            arg0, "CompilerRetireArrayStorage", ctx))
        return TYPE_UNKNOWN;
    if (!type_is_constructed_named(arr, "Array")) {
        semantic_error_with_hints(ctx,
            PGY_CODE_SEM_BUILTIN_ARGS_INVALID,
            PGY_CAUSE_BUILTIN_SIGNATURE_MISMATCH,
            PGY_FIX_MATCH_BUILTIN_SIGNATURE, arg0,
            "CompilerRetireArrayStorage requires Array<T>, got '%s'",
            type_name_or_unknown(arr));
        return TYPE_UNKNOWN;
    }
    /* This compiler-internal boundary retires the same exact Array
     * storage as ArrayDrop.  Publish that release on the own formal
     * before consuming the local symbol so detached-member handoffs can
     * validate the callee's final responsibility from the existing
     * owned-element requirement owner. */
    if (!semantic_collection_owned_element_requirement_record_storage_drop(
            expr, arg0, ctx)
        || !consume_array_storage_binding(arg0, ctx))
        return TYPE_UNKNOWN;
    return TYPE_VOID;
}

static Type *
type_check_stdlib_array_set(ASTNode *expr, const char *name, StdlibCollectionBuiltinKind kind, SemanticContext *ctx, ASTNode *arg0, ASTNode *arg1, ASTNode *arg2)
{
    Type *arr;
    Type *val;
    bool owned_set = kind ==
        STDLIB_COLLECTION_ARRAY_SET_OWNED_STRING;
    const char *op_name = owned_set
        ? "ArraySetOwnedString" : "ArraySet";
    if (!check_call_arity(expr, 3, name, ctx))
        return TYPE_UNKNOWN;
    if (owned_set && !ast_call_compiler_builtin(expr)) {
        semantic_error_with_hints(ctx,
            PGY_CODE_SEM_BUILTIN_ARGS_INVALID,
            PGY_CAUSE_BUILTIN_SIGNATURE_MISMATCH,
            PGY_FIX_MATCH_BUILTIN_SIGNATURE,
            expr,
            "ArraySetOwnedString is a compiler-owned lowering and cannot be called from source");
        return TYPE_UNKNOWN;
    }
    arr = stdlib_array_normalize_type(
        type_check_expression(arg0, ctx));
    if (reject_invalid_array_mutator_receiver(
            arg0, arr, op_name, ctx))
        return TYPE_UNKNOWN;
    if (!semantic_array_storage_admit_mutation(arg0, ctx))
        return TYPE_UNKNOWN;
    bool inout_set_receiver =
        semantic_formal_string_store_landing_inout_set_receiver_current(
            expr, ctx);
    bool landed_inout_owned_set = inout_set_receiver
        && semantic_formal_string_store_landing_inout_owned_set_current(
            expr, ctx);
    /* Revalidate a prior local owned-set plan even when its receiver
     * premise is temporarily absent. The landing owner can then reselect
     * the exact definition-birth copy on which that plan depends; the
     * fixed-point replay remains fail-closed until the premise returns. */
    bool landed_local_owned_set = !inout_set_receiver
        && semantic_formal_string_store_landing_owned_set(expr, ctx);
    if (!owned_set
        && (landed_inout_owned_set
            || (!inout_set_receiver
                && (landed_local_owned_set
                    || semantic_collection_owned_string_set_required(
                        arg0, ctx))))) {
        if (!landed_inout_owned_set
            && !landed_local_owned_set) {
            if (!semantic_formal_string_store_landing_select_owned_set(
                    ctx, expr))
                semantic_error(ctx, expr,
                    "Owned String replacement landing selection failed");
            (void)type_check_expression(arg1, ctx);
            (void)type_check_expression(arg2, ctx);
            return TYPE_UNKNOWN;
        }
        if (!array_set_become_owned_string(expr)) {
            semantic_error(ctx, expr,
                "Owned String replacement landing could not be recorded");
            return TYPE_UNKNOWN;
        }
        kind = STDLIB_COLLECTION_ARRAY_SET_OWNED_STRING;
        owned_set = true;
        op_name = "ArraySetOwnedString";
    }
    if (!owned_set
        && semantic_collection_reject_unsafe_owned_string_mutation(
            arg0, op_name, ctx)) {
        (void)type_check_expression(arg1, ctx);
        (void)type_check_expression(arg2, ctx);
        return TYPE_UNKNOWN;
    }
    if (owned_set && !landed_inout_owned_set
        && !semantic_collection_admit_owned_string_set(arg0, ctx))
        return TYPE_UNKNOWN;
    require_assignable(
        type_check_expression(arg1, ctx),
        TYPE_INT, arg1, ctx);
    if (!owned_set
        && !semantic_formal_string_store_landing(expr, 0, 2, ctx)) {
        semantic_error(ctx, expr, "Owned String store landing could not be recorded");
        return TYPE_UNKNOWN;
    }
    arg2 = ast_call_argument(expr, 2);
    val = stdlib_array_normalize_type(
        type_check_stored_value_at_typed_site(arg2,
            type_get_constructed_arg(arr, 0), ctx));
    if (!owned_set)
        semantic_member_borrow_carrier_record_store(arg0, expr, arg2, ctx);
    bool copy_wanted = false;
    if (!owned_set && type_equals(val, TYPE_STRING))
        semantic_indexed_string_borrow_set_argument(arg2, expr, ctx, &copy_wanted);
    /* A borrowed-element ArraySet still needs a value landing when its
     * input outlives no owner. The owned operation copies internally. */
    if (copy_wanted &&
        !semantic_formal_string_store_landing_select_checked(ctx, expr, 2)) {
        semantic_error(ctx, expr,
            "Owned String store copy landing could not be recorded");
        return TYPE_UNKNOWN;
    }
    if (!owned_set)
        reject_borrowed_boundary_container_store(
            arg2, val, "array", op_name, ctx);
    if (!type_is_constructed_named(arr, "Array")) {
        semantic_error_with_hints(ctx, PGY_CODE_SEM_BUILTIN_ARGS_INVALID,
            PGY_CAUSE_BUILTIN_SIGNATURE_MISMATCH,
            PGY_FIX_MATCH_BUILTIN_SIGNATURE, arg0,
            "%s requires Array<T>, got '%s'", op_name,
            type_name_or_unknown(arr));
    } else {
        Type *inner = type_get_constructed_arg(arr, 0);
        if (owned_set
            && (inner == NULL || !type_equals(inner, TYPE_STRING))) {
            semantic_error_with_hints(ctx,
                PGY_CODE_SEM_BUILTIN_ARGS_INVALID,
                PGY_CAUSE_BUILTIN_SIGNATURE_MISMATCH,
                PGY_FIX_MATCH_BUILTIN_SIGNATURE,
                arg0,
                "ArraySetOwnedString requires Array<String>, got '%s'",
                type_name_or_unknown(arr));
        }
        if (inner != NULL)
            require_assignable(val, inner, arg2, ctx);
        if (inner != NULL && type_equals(inner, TYPE_STRING)
            && !semantic_collection_record_call_effect(
                expr, arg0, owned_set
                    ? PGY_COLLECTION_EFFECT_OWNED_STRING_SET
                    : PGY_COLLECTION_EFFECT_SHALLOW_MUTATION,
                ctx)) {
            semantic_error(ctx, expr,
                "Could not seal Array<String> ownership transition receipt");
            return TYPE_UNKNOWN;
        }
        if (owned_set && inner != NULL
            && type_equals(inner, TYPE_STRING))
            semantic_indexed_string_borrow_invalidate_owned_element(
                arg0, ctx);
        /* The replaced String is freed: a formal's callers' loans too. */
        if (owned_set && inner != NULL && type_equals(inner, TYPE_STRING)
            && !semantic_formal_release_record_element(arg0, ctx))
            return TYPE_UNKNOWN;
    }
    return TYPE_VOID;
}

static Type *
type_check_stdlib_array_pop(ASTNode *expr, const char *name, SemanticContext *ctx, ASTNode *arg0)
{
    Type *arr;
    bool owned_string_pop = false;
    if (!check_call_arity(expr, 1, name, ctx))
        return TYPE_UNKNOWN;
    arr = stdlib_array_normalize_type(
        type_check_expression(arg0, ctx));
    if (reject_invalid_array_mutator_receiver(
            arg0, arr, "ArrayPop", ctx))
        return TYPE_UNKNOWN;
    if (reject_array_storage_invalidation_with_live_slice(
            arg0, "ArrayPop", ctx))
        return TYPE_UNKNOWN;
    if (!semantic_array_storage_admit_mutation(arg0, ctx))
        return TYPE_UNKNOWN;
    if (!type_is_constructed_named(arr, "Array"))
        semantic_error_with_hints(ctx, PGY_CODE_SEM_BUILTIN_ARGS_INVALID,
            PGY_CAUSE_BUILTIN_SIGNATURE_MISMATCH,
            PGY_FIX_MATCH_BUILTIN_SIGNATURE, arg0,
            "ArrayPop requires Array<T>, got '%s'",
            type_name_or_unknown(arr));
    else {
        Type *inner = type_get_constructed_arg(arr, 0);
        bool string_elements = inner != NULL
            && type_equals(inner, TYPE_STRING);
        bool parameter_receiver = false;
        bool parameter_admitted = string_elements
            && semantic_collection_owned_string_parameter_pop_admit(
                expr, arg0, ctx, &parameter_receiver);
        if (string_elements && parameter_receiver
            && !parameter_admitted) {
            if (!ctx->has_error)
                semantic_error_with_hints(ctx,
                    PGY_CODE_SEM_BORROW_ESCAPE,
                    PGY_CAUSE_BORROW_ESCAPE,
                    PGY_FIX_USE_MOVE_OR_RETAIN_BINDING, arg0,
                    "An owned String pop through an Array<String> parameter has no current caller element-ownership proof");
            return TYPE_UNKNOWN;
        }
        bool local_owned_pop = string_elements
            && semantic_collection_owned_string_pop_required(arg0, ctx);
        owned_string_pop = parameter_admitted || local_owned_pop;
        if (owned_string_pop) {
            if (local_owned_pop
                && !semantic_collection_admit_owned_string_pop(arg0, ctx))
                return TYPE_UNKNOWN;
        } else if (semantic_collection_reject_unsafe_owned_string_mutation(
                arg0, "ArrayPop", ctx)) {
            return TYPE_UNKNOWN;
        }
        if (inner != NULL && type_equals(inner, TYPE_STRING)
            && !semantic_collection_record_call_effect(
                expr, arg0, owned_string_pop
                    ? PGY_COLLECTION_EFFECT_OWNED_STRING_POP
                    : PGY_COLLECTION_EFFECT_SHALLOW_MUTATION,
                ctx)) {
            semantic_error(ctx, expr,
                "Could not seal Array<String> ownership transition receipt");
            return TYPE_UNKNOWN;
        }
        /* The owned pop frees the String it removes. */
        if (owned_string_pop)
            semantic_indexed_string_borrow_invalidate_owned_element(
                arg0, ctx);
        if (owned_string_pop
            && !semantic_formal_release_record_element(arg0, ctx))
            return TYPE_UNKNOWN;
    }
    return TYPE_VOID;
}

static Type *
type_check_stdlib_array_permutation(ASTNode *expr, const char *name, SemanticContext *ctx, ASTNode *arg0)
{
    Type *arr;
    if (!check_call_arity(expr, 1, name, ctx))
        return TYPE_UNKNOWN;
    arr = stdlib_array_normalize_type(
        type_check_expression(arg0, ctx));
    if (reject_invalid_array_mutator_receiver(
            arg0, arr, name, ctx))
        return TYPE_UNKNOWN;
    if (!semantic_array_storage_admit_permutation(arg0, ctx))
        return TYPE_UNKNOWN;
    if (!type_is_constructed_named(arr, "Array"))
        semantic_error_with_hints(ctx, PGY_CODE_SEM_BUILTIN_ARGS_INVALID,
            PGY_CAUSE_BUILTIN_SIGNATURE_MISMATCH,
            PGY_FIX_MATCH_BUILTIN_SIGNATURE, arg0,
            "%s requires Array<T>, got '%s'", name,
            type_name_or_unknown(arr));
    /* The result is the receiver: its relation reads this type name. */
    else if (arr->name != NULL && !ast_call_set_semantic_value_type_name_copy(expr, arr->name))
        semantic_error(ctx, expr, "Array permutation result type snapshot allocation failed");
    return arr;
}

static Type *
type_check_stdlib_array_combinator(ASTNode *expr, const char *name, SemanticContext *ctx, ASTNode *arg0, ASTNode *arg1)
{
    Type *arr;
    if (!check_call_arity(expr, 2, name, ctx))
        return TYPE_UNKNOWN;
    arr = stdlib_array_normalize_type(
        type_check_expression(arg0, ctx));
    if (!type_is_constructed_named(arr, "Array"))
        semantic_error_with_hints(ctx, PGY_CODE_SEM_BUILTIN_ARGS_INVALID,
            PGY_CAUSE_BUILTIN_SIGNATURE_MISMATCH,
            PGY_FIX_MATCH_BUILTIN_SIGNATURE, arg0,
            "%s requires Array<T> as first argument, got '%s'",
            name, type_name_or_unknown(arr));
    semantic_record_effect(ctx, type_function_effects(stdlib_array_normalize_type(type_check_expression(arg1, ctx))));
    return arr;
}

static Type *
type_check_stdlib_slice_copy(ASTNode *expr, const char *name, SemanticContext *ctx, ASTNode *arg0)
{
    Type *slice;
    if (!check_call_arity(expr, 1, name, ctx))
        return TYPE_UNKNOWN;
    slice = stdlib_array_normalize_type(
        type_check_expression(arg0, ctx));
    if (!type_is_constructed_named(slice, "Slice")) {
        semantic_error_with_hints(ctx, PGY_CODE_SEM_BUILTIN_ARGS_INVALID,
            PGY_CAUSE_BUILTIN_SIGNATURE_MISMATCH,
            PGY_FIX_MATCH_BUILTIN_SIGNATURE, arg0,
            "SliceCopy requires Slice<T>, got '%s'",
            type_name_or_unknown(slice));
        return TYPE_UNKNOWN;
    }
    Type *inner = type_get_constructed_arg(slice, 0);
    if (inner == NULL) {
        semantic_error_with_hints(ctx, PGY_CODE_SEM_BUILTIN_ARGS_INVALID,
            PGY_CAUSE_BUILTIN_SIGNATURE_MISMATCH,
            PGY_FIX_ANNOTATE_CONCRETE_TYPE, arg0,
            "SliceCopy requires concrete Slice<T>, got '%s'",
            type_name_or_unknown(slice));
        return TYPE_UNKNOWN;
    }
    Type *args[1] = { inner };
    return type_create_constructed(TYPE_ARRAY, args, 1);
}

Type *
type_check_stdlib_array_call(ASTNode *expr,
                             const char *name,
                             StdlibCollectionBuiltinKind kind,
                             SemanticContext *ctx)
{
    ASTNode *arg0 = ast_call_argument(expr, 0);
    ASTNode *arg1 = ast_call_argument(expr, 1);
    ASTNode *arg2 = ast_call_argument(expr, 2);

    if (kind == STDLIB_COLLECTION_ARRAY_LENGTH) {
        return type_check_stdlib_array_length(expr, name, ctx, arg0);
    }
    if (kind == STDLIB_COLLECTION_ARRAY_PUSH ||
        kind == STDLIB_COLLECTION_ARRAY_PUSH_OWNED_STRING) {
        return type_check_stdlib_array_push(expr, name, kind, ctx, arg0, arg1);
    }
    if (kind == STDLIB_COLLECTION_ARRAY_DROP_STORAGE) {
        return type_check_stdlib_array_drop_storage(expr, name, ctx, arg0);
    }
    if (kind == STDLIB_COLLECTION_ARRAY_DROP_OWNED_STRINGS) {
        return type_check_stdlib_array_drop_owned_strings(expr, name, ctx, arg0);
    }
    if (kind == STDLIB_COLLECTION_COMPILER_RETIRE_ARRAY_STORAGE) {
        return type_check_stdlib_compiler_retire_array_storage(expr, name, ctx, arg0);
    }
    if (kind == STDLIB_COLLECTION_ARRAY_SET
        || kind == STDLIB_COLLECTION_ARRAY_SET_OWNED_STRING) {
        return type_check_stdlib_array_set(expr, name, kind, ctx, arg0, arg1, arg2);
    }
    if (kind == STDLIB_COLLECTION_ARRAY_POP) {
        return type_check_stdlib_array_pop(expr, name, ctx, arg0);
    }
    if (kind == STDLIB_COLLECTION_ARRAY_SORT
        || kind == STDLIB_COLLECTION_ARRAY_REVERSE) {
        return type_check_stdlib_array_permutation(expr, name, ctx, arg0);
    }
    if (kind == STDLIB_COLLECTION_ARRAY_MAP
        || kind == STDLIB_COLLECTION_ARRAY_FILTER) {
        return type_check_stdlib_array_combinator(expr, name, ctx, arg0, arg1);
    }
    if (kind == STDLIB_COLLECTION_SLICE_COPY) {
        return type_check_stdlib_slice_copy(expr, name, ctx, arg0);
    }

    return NULL;
}
