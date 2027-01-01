/*
 * Copyright (c) 2025 Pergyra Language Project
 * All rights reserved.
 *
 * Collection literal and indexed-access type checking.
 */

#include "type_checker_internal.h"
#include "type_checker_call_constructor_internal.h"
#include "../callable_capability_inference.h"
#include "../function_param_flow/function_param_publication_owner.h"
#include "type_checker_ownership_consumers_internal.h"
#include "type_checker_ownership_diag_internal.h"
#include "../diag_codes.h"
#include "../../common/match_variant_policy.h"

#include <string.h>

static Type *
expr_collection_normalize_type(Type *type)
{
    return type != NULL ? type : TYPE_UNKNOWN;
}

static bool
expr_collection_type_is_sequence_like(const Type *type)
{
    return type_is_constructed_named(type, "Array")
        || type_is_constructed_named(type, "Slice")
        || type_is_constructed_named(type, "List")
        || type_is_constructed_named(type, "Queue");
}

/* The element types a nested array may hold on both backends: a scalar
 * (PgyArray_Array_<T>) or a declared type. Anything else fails closed. */
static bool
expr_collection_type_is_supported_nested_element(Type *type)
{
    return type->kind == TYPE_KIND_CLASS || type->kind == TYPE_KIND_ENUM
        || type_equals(type, TYPE_INT)
        || type_equals(type, TYPE_LONG)
        || type_equals(type, TYPE_FLOAT)
        || type_equals(type, TYPE_DOUBLE)
        || type_equals(type, TYPE_BOOL)
        || type_equals(type, TYPE_STRING);
}

/* Fail-closed guard for nested sequences. `elem_type` is the element type of a
 * sequence literal/annotation. Returns true (and emits a diagnostic) when the
 * nesting is beyond the supported one level (Array<Array<T>>): either the
 * inner element is itself a sequence (depth >= 3) or the supported one-level
 * case has an unsupported inner element. Unknown element types are allowed so
 * inference failures surface their own diagnostics rather than this one. */
static bool
expr_collection_reject_unsupported_nested_sequence(ASTNode *node, Type *elem_type,
                                            SemanticContext *ctx)
{
    Type *inner;

    if (elem_type == NULL || type_equals(elem_type, TYPE_UNKNOWN))
        return false;
    if (!expr_collection_type_is_sequence_like(elem_type))
        return false;

    inner = expr_collection_normalize_type(type_get_constructed_arg(elem_type, 0));
    if (inner != NULL && type_equals(inner, TYPE_UNKNOWN))
        return false;

    if (inner == NULL || expr_collection_type_is_sequence_like(inner)
        || !expr_collection_type_is_supported_nested_element(inner)) {
        semantic_error_with_hints(ctx, PGY_CODE_SEM_TYPE_MISMATCH,
            PGY_CAUSE_ARRAY_LITERAL_ELEMENT_TYPE_MISMATCH,
            PGY_FIX_ALIGN_ARRAY_ELEMENT_TYPES,
            node,
            "nested array nesting deeper than two levels (or with this element "
            "type '%s') is not yet supported - use a flatter representation",
            type_name_or_unknown(elem_type));
        return true;
    }
    return false;
}

bool
semantic_expr_is_empty_collection_literal(const ASTNode *expr)
{
    if (expr == NULL)
        return false;
    if (expr->type == AST_ARRAY_LITERAL)
        return ast_array_literal_count(expr) == 0;
    if (expr->type == AST_SET_LITERAL)
        return ast_set_literal_count(expr) == 0;
    if (expr->type == AST_MAP_LITERAL)
        return ast_map_literal_count(expr) == 0;
    return false;
}

/* The stdlib constructor of an empty collection names its family and leaves
 * the element types to the place it is stored in. NULL for any other type. */
const char *
semantic_empty_collection_constructor_name(const Type *type)
{
    const Type *family = type_constructed_constructor(type);
    return family == TYPE_HASHMAP ? "MapNew" : family == TYPE_LIST ? "ListNew"
        : family == TYPE_SET ? "SetNew" : family == TYPE_QUEUE ? "QueueNew" : NULL;
}

static const char *
expr_nullary_callee_name(const ASTNode *expr)
{
    const ASTNode *callee = expr != NULL && expr->type == AST_CALL
        && ast_call_arg_count(expr) == 0 ? ast_call_callee(expr) : NULL;
    return callee != NULL && callee->type == AST_IDENTIFIER
        ? ast_identifier_name(callee) : NULL;
}

static bool
expr_is_empty_collection_constructor(const ASTNode *expr, const Type *site_type)
{
    const char *constructor = semantic_empty_collection_constructor_name(site_type);
    const char *name = expr_nullary_callee_name(expr);
    return constructor != NULL && name != NULL && strcmp(name, constructor) == 0;
}

/* A value with no operands whose element types come from its place. */
bool
semantic_expr_is_empty_collection_value(const ASTNode *expr)
{
    const char *name = expr_nullary_callee_name(expr);
    return semantic_expr_is_empty_collection_literal(expr)
        || (name != NULL && (strcmp(name, "MapNew") == 0
            || strcmp(name, "ListNew") == 0 || strcmp(name, "SetNew") == 0
            || strcmp(name, "QueueNew") == 0));
}

/* The type an empty collection constructor takes from its storage site. The
 * call carries it to the backends, whose own hint is the enclosing statement's
 * type. */
Type *
semantic_empty_collection_site_type(ASTNode *expr, SemanticContext *ctx)
{
    if (ctx == NULL || !expr_is_empty_collection_constructor(expr,
            ctx->expected_collection_type))
        return TYPE_UNKNOWN;
    if (!ast_call_set_semantic_value_type_name_copy(expr,
            ctx->expected_collection_type->name)) {
        semantic_error(ctx, expr, "Empty collection type publication failed");
        return TYPE_UNKNOWN;
    }
    return ctx->expected_collection_type;
}

bool
semantic_expr_is_compiler_clone_of_empty_collection(const ASTNode *expr)
{
    const ASTNode *callee;
    const char *name;

    if (expr == NULL || expr->type != AST_CALL
        || !ast_call_compiler_builtin(expr)
        || ast_call_arg_count(expr) != 1
        || !semantic_expr_is_empty_collection_literal(
            ast_call_argument(expr, 0)))
        return false;
    callee = ast_call_callee(expr);
    name = callee != NULL && callee->type == AST_IDENTIFIER
        ? ast_identifier_name(callee) : NULL;
    return name != NULL && strcmp(name, "Clone") == 0;
}

/* An unresolved site type does not fix the literal's type. */
static bool
expr_collection_site_type_is_resolved(const Type *type)
{
    if (type == NULL || type_equals(type, TYPE_UNKNOWN))
        return false;
    if (type->kind != TYPE_KIND_CONSTRUCTED)
        return true;
    for (size_t i = 0; i < type_constructed_arg_count(type); i++) {
        if (!expr_collection_site_type_is_resolved(
                type_constructed_arg(type, i)))
            return false;
    }
    return true;
}

/* Some, Ok and Err hold a value written for the payload their place declares. */
static bool
expr_is_contextual_result_constructor(const ASTNode *expr,
                                      const Type *site_type)
{
    const ASTNode *callee;
    PgyMatchVariantKind variant;

    if (expr == NULL || expr->type != AST_CALL
        || ast_call_arg_count(expr) != 1)
        return false;
    callee = ast_call_callee(expr);
    if (callee == NULL || callee->type != AST_IDENTIFIER)
        return false;
    variant = pgy_match_variant_lookup(ast_identifier_name(callee));
    return type_is_constructed_named(site_type, "Result")
        ? pgy_match_variant_is_result(variant)
        : type_is_constructed_named(site_type, "Option")
            && variant == PGY_MATCH_VARIANT_SOME;
}

/* The elements of a literal are written for the element type of the
 * collection the literal is stored in. */
static bool
expr_is_contextual_literal(const ASTNode *expr, const Type *site_type)
{
    if (expr == NULL)
        return false;
    if (expr->type == AST_ARRAY_LITERAL)
        return type_is_constructed_named(site_type, "Array");
    return expr->type == AST_MAP_LITERAL
        && type_is_constructed_named(site_type, "HashMap");
}

/* Whether a literal holds None, Ok, Err, Some or `[]`, whose type is complete
 * only once the literal's place says what it stores. */
bool
semantic_literal_takes_place_type(const ASTNode *expr)
{
    bool map = expr != NULL && expr->type == AST_MAP_LITERAL;
    size_t count = map ? ast_map_literal_count(expr)
        : expr != NULL && expr->type == AST_ARRAY_LITERAL
            ? ast_array_literal_count(expr) : 0;

    for (size_t i = 0; i < count; i++) {
        const ASTNode *element = map ? ast_map_literal_value(expr, i)
            : ast_array_literal_element(expr, i);
        const ASTNode *name = element != NULL && element->type == AST_CALL
            ? ast_call_callee(element) : element;

        if (semantic_expr_is_empty_collection_value(element)
            || semantic_literal_takes_place_type(element)
            || (name != NULL && name->type == AST_IDENTIFIER
                && ast_identifier_binding_syntax_id(name) == 0
                && pgy_match_variant_lookup(ast_identifier_name(name))
                    != PGY_MATCH_VARIANT_NONE))
            return true;
    }
    return false;
}

/* Option absence gets a concrete payload type only from this exact typed
 * expression site. This changes type elaboration, never backing/ownership. */
static bool expr_contextual_none_site_ready(const Type *site_type)
{
    return site_type != NULL && type_constructed_constructor(site_type) == TYPE_OPTION &&
        type_constructed_arg_count(site_type) == 1 &&
        constructor_payload_type_ready(type_get_constructed_arg(site_type, 0), false);
}

static bool expr_is_contextual_none_constructor(const ASTNode *expr,
                                                const Type *site_type)
{
    if (expr == NULL || !expr_contextual_none_site_ready(site_type))
        return false;
    const ASTNode *target = expr;
    if (expr->type == AST_CALL) {
        if (ast_call_arg_count(expr) != 0) return false;
        target = ast_call_callee(expr);
    }
    return target != NULL && target->type == AST_IDENTIFIER &&
        ast_identifier_binding_syntax_id(target) == 0 &&
        pgy_match_variant_lookup(ast_identifier_name(target)) == PGY_MATCH_VARIANT_NONE_CTOR;
}

Type *type_check_contextual_none_type(const ASTNode *expr, SemanticContext *ctx)
{
    if (ctx == NULL || ctx->expected_result_constructor != expr ||
        !expr_is_contextual_none_constructor(expr, ctx->expected_result_type))
        return NULL;
    return ctx->expected_result_type;
}

bool
semantic_type_mentions_generic_param(const Type *type)
{
    if (type == NULL)
        return false;
    if (type->kind == TYPE_KIND_GENERIC)
        return true;
    if (type->kind != TYPE_KIND_CONSTRUCTED)
        return false;
    for (size_t i = 0; i < type_constructed_arg_count(type); i++) {
        if (semantic_type_mentions_generic_param(
                type_constructed_arg(type, i)))
            return true;
    }
    return false;
}

/* An empty `[]`, `{}` or `MapNew()` whose storage site already fixes its type (a call,
 * method or constructor argument, a return value, an assignment) takes that
 * type through the same contextual rule as an annotated let binding: the
 * site type reaches the literal checkers as expected_collection_type.
 * A non-empty literal keeps its own inferred type and is checked against the
 * site afterwards, which only reaches the elements that have no type of their
 * own; an empty literal with no known site stays unresolved and is refused
 * where it is stored. A call site passes NULL for a parameter
 * that names one of the callee's generic parameters, which the arguments
 * bind rather than fix. */
Type *
type_check_expression_at_typed_site(ASTNode *expr, Type *site_type,
                                    SemanticContext *ctx)
{
    Type *saved_expected_collection;
    ASTNode *saved_expected_result_constructor;
    Type *saved_expected_result_type;
    Type *result;
    bool collection_context;
    bool result_context;

    if (ctx == NULL || !expr_collection_site_type_is_resolved(site_type))
        return type_check_expression(expr, ctx);
    collection_context = semantic_expr_is_empty_collection_literal(expr)
        || semantic_expr_is_compiler_clone_of_empty_collection(expr)
        || expr_is_empty_collection_constructor(expr, site_type)
        || expr_is_contextual_literal(expr, site_type);
    result_context = expr_is_contextual_result_constructor(expr, site_type);
    if (!collection_context && !result_context)
        return type_check_expression(expr, ctx);
    saved_expected_collection = ctx->expected_collection_type;
    saved_expected_result_constructor = ctx->expected_result_constructor;
    saved_expected_result_type = ctx->expected_result_type;
    if (collection_context)
        ctx->expected_collection_type = site_type;
    if (result_context) {
        /* Bind the context to this exact expression. A nested Ok/Err must get
         * its own typed site rather than inheriting an outer Result layout. */
        ctx->expected_result_constructor = expr;
        ctx->expected_result_type = site_type;
    }
    result = type_check_expression(expr, ctx);
    ctx->expected_collection_type = saved_expected_collection;
    ctx->expected_result_constructor = saved_expected_result_constructor;
    ctx->expected_result_type = saved_expected_result_type;
    return result;
}

/* A value written into storage whose element type is settled: a constructor
 * field, a container builtin or an element of an array literal. Only such a
 * site elaborates an absent Option to its concrete payload type. The generic
 * expression-site path remains unchanged, including return None receipts. */
Type *
type_check_stored_value_at_typed_site(ASTNode *expr, Type *site_type,
                                           SemanticContext *ctx)
{
    if (ctx == NULL || !expr_is_contextual_none_constructor(expr, site_type))
        return type_check_expression_at_typed_site(expr, site_type, ctx);
    ASTNode *saved_constructor = ctx->expected_result_constructor;
    Type *saved_type = ctx->expected_result_type;
    ctx->expected_result_constructor = expr;
    ctx->expected_result_type = site_type;
    Type *result = type_check_expression(expr, ctx);
    ctx->expected_result_constructor = saved_constructor;
    ctx->expected_result_type = saved_type;
    return result;
}

/* An element is written for the literal's declared element type, or for the
 * type of the element before it. The sequence the whole literal is written for
 * says nothing about a literal nested in it. */
static Type *
type_check_literal_element(ASTNode *element, Type *site_type,
                                 SemanticContext *ctx)
{
    Type *saved_expected_collection = ctx->expected_collection_type;
    Type *result;

    ctx->expected_collection_type =
        element != NULL && element->type == AST_ARRAY_LITERAL
        && expr_collection_type_is_sequence_like(site_type) ? site_type : NULL;
    result = type_check_stored_value_at_typed_site(element, site_type, ctx);
    ctx->expected_collection_type = saved_expected_collection;
    return result;
}

Type *
type_check_array_literal(ASTNode *expr, SemanticContext *ctx)
{
    /* A `[...]` literal is a sequence: its concrete constructor comes from the
     * binding annotation (Array by default, List/Queue when so declared). */
    Type *seq_ctor = TYPE_ARRAY;
    Type *expected_seq = ctx != NULL ? ctx->expected_collection_type : NULL;
    if (expected_seq != NULL) {
        if (type_is_constructed_named(expected_seq, "List"))
            seq_ctor = TYPE_LIST;
        else if (type_is_constructed_named(expected_seq, "Queue"))
            seq_ctor = TYPE_QUEUE;
    }

    if (ast_array_literal_count(expr) == 0) {
        /* An empty `[]` carries no element type; take the annotation directly
         * when it is a sequence, else a sequence of Unknown. */
        if (expected_seq != NULL
            && (type_is_constructed_named(expected_seq, "Array")
                || type_is_constructed_named(expected_seq, "List")
                || type_is_constructed_named(expected_seq, "Queue"))) {
            Type *expected_elem = expr_collection_normalize_type(
                type_get_constructed_arg(expected_seq, 0));
            if (expr_collection_reject_unsupported_nested_sequence(expr, expected_elem,
                    ctx))
                return TYPE_UNKNOWN;
            if (semantic_param_publication_pending(ctx) &&
                (!semantic_param_publication_begin_value(ctx, expr) ||
                 !semantic_param_publication_record_value(ctx, expr, expected_seq, false)))
                semantic_error(ctx, expr, "Checked collection value publication failed");
            return expected_seq;
        }
        return wrap_constructed(seq_ctor, TYPE_UNKNOWN);
    }

    Type *declared_elem = expr_collection_type_is_sequence_like(expected_seq)
        ? type_get_constructed_arg(expected_seq, 0) : NULL;
    Type *elem_type = type_check_literal_element(
        ast_array_literal_element(expr, 0), declared_elem, ctx);
    callable_capability_record_retained_value(ctx, expr, ast_array_literal_element(expr, 0), elem_type);
    reject_borrowed_array_literal_store(
        ast_array_literal_element(expr, 0), elem_type, ctx);
    if (elem_type == NULL)
        elem_type = TYPE_UNKNOWN;
    if (type_equals(elem_type, TYPE_VOID)) {
        semantic_error_with_hints(ctx, PGY_CODE_SEM_TYPE_MISMATCH,
            PGY_CAUSE_ARRAY_LITERAL_ELEMENT_TYPE_MISMATCH,
            PGY_FIX_ALIGN_ARRAY_ELEMENT_TYPES,
            ast_array_literal_element(expr, 0),
            "Void expression cannot be stored as an array literal element; split the side effect before constructing the array");
        elem_type = TYPE_UNKNOWN;
    }

    for (size_t i = 1; i < ast_array_literal_count(expr); i++) {
        Type *next = type_check_literal_element(
            ast_array_literal_element(expr, i),
            declared_elem != NULL ? declared_elem : elem_type, ctx);
        callable_capability_record_retained_value(ctx, expr, ast_array_literal_element(expr, i), next);
        reject_borrowed_array_literal_store(
            ast_array_literal_element(expr, i), next, ctx);
        if (next == NULL)
            next = TYPE_UNKNOWN;
        if (type_equals(next, TYPE_VOID)) {
            semantic_error_with_hints(ctx, PGY_CODE_SEM_TYPE_MISMATCH,
                PGY_CAUSE_ARRAY_LITERAL_ELEMENT_TYPE_MISMATCH,
                PGY_FIX_ALIGN_ARRAY_ELEMENT_TYPES,
                ast_array_literal_element(expr, i),
                "Void expression cannot be stored as an array literal element; split the side effect before constructing the array");
            next = TYPE_UNKNOWN;
        }
        if (!type_is_assignable(next, elem_type) && !type_is_assignable(elem_type, next)) {
            semantic_error_with_hints(ctx, PGY_CODE_SEM_TYPE_MISMATCH,
                PGY_CAUSE_ARRAY_LITERAL_ELEMENT_TYPE_MISMATCH,
                PGY_FIX_ALIGN_ARRAY_ELEMENT_TYPES,
                ast_array_literal_element(expr, i),
                "Array literal element type mismatch: expected '%s', got '%s'",
                type_name_or_unknown(elem_type),
                type_name_or_unknown(next));
            elem_type = TYPE_UNKNOWN;
        }
    }

    if (expr_collection_reject_unsupported_nested_sequence(expr, elem_type, ctx))
        return TYPE_UNKNOWN;

    return wrap_constructed(seq_ctor, elem_type);
}

Type *
type_check_set_literal(ASTNode *expr, SemanticContext *ctx)
{
    /* An empty `{}` carries no element type; it takes a Set<T> or
     * HashMap<K, V> site type, else reports Unknown for the binding
     * annotation to settle (mirrors the empty-map rule). */
    if (ast_set_literal_count(expr) == 0) {
        Type *expected = ctx != NULL ? ctx->expected_collection_type : NULL;
        if (type_is_constructed_named(expected, "Set")
            || type_is_constructed_named(expected, "HashMap"))
            return expected;
        return TYPE_UNKNOWN;
    }

    Type *elem_type = type_check_expression(ast_set_literal_element(expr, 0), ctx);
    callable_capability_record_retained_value(ctx, expr, ast_set_literal_element(expr, 0), elem_type);
    semantic_reject_affine_aggregate_storage(
        ast_set_literal_element(expr, 0), elem_type, ctx, "set literal");
    if (elem_type == NULL)
        elem_type = TYPE_UNKNOWN;
    if (type_equals(elem_type, TYPE_VOID)) {
        semantic_error_with_hints(ctx, PGY_CODE_SEM_TYPE_MISMATCH,
            PGY_CAUSE_ARRAY_LITERAL_ELEMENT_TYPE_MISMATCH,
            PGY_FIX_ALIGN_ARRAY_ELEMENT_TYPES,
            ast_set_literal_element(expr, 0),
            "Void expression cannot be stored as a set literal element; split the side effect before constructing the set");
        elem_type = TYPE_UNKNOWN;
    }

    for (size_t i = 1; i < ast_set_literal_count(expr); i++) {
        Type *next = type_check_expression(ast_set_literal_element(expr, i), ctx);
        callable_capability_record_retained_value(ctx, expr, ast_set_literal_element(expr, i), next);
        semantic_reject_affine_aggregate_storage(
            ast_set_literal_element(expr, i), next, ctx, "set literal");
        if (next == NULL)
            next = TYPE_UNKNOWN;
        if (!type_is_assignable(next, elem_type) && !type_is_assignable(elem_type, next)) {
            semantic_error_with_hints(ctx, PGY_CODE_SEM_TYPE_MISMATCH,
                PGY_CAUSE_ARRAY_LITERAL_ELEMENT_TYPE_MISMATCH,
                PGY_FIX_ALIGN_ARRAY_ELEMENT_TYPES,
                ast_set_literal_element(expr, i),
                "Set literal element type mismatch: expected '%s', got '%s'",
                type_name_or_unknown(elem_type),
                type_name_or_unknown(next));
            elem_type = TYPE_UNKNOWN;
        }
    }

    return wrap_constructed(TYPE_SET, elem_type);
}

static void
map_literal_unify_entry(SemanticContext *ctx, ASTNode *expr, size_t i,
                        Type **key_type, Type **value_type,
                        Type *k, Type *v)
{
    if (k == NULL)
        k = TYPE_UNKNOWN;
    if (v == NULL)
        v = TYPE_UNKNOWN;
    if (i == 0) {
        *key_type = k;
        *value_type = v;
        return;
    }
    if (!type_is_assignable(k, *key_type) && !type_is_assignable(*key_type, k)) {
        semantic_error_with_hints(ctx, PGY_CODE_SEM_TYPE_MISMATCH,
            PGY_CAUSE_ARRAY_LITERAL_ELEMENT_TYPE_MISMATCH,
            PGY_FIX_ALIGN_ARRAY_ELEMENT_TYPES, ast_map_literal_key(expr, i),
            "Map literal key type mismatch: expected '%s', got '%s'",
            type_name_or_unknown(*key_type), type_name_or_unknown(k));
        *key_type = TYPE_UNKNOWN;
    }
    if (!type_is_assignable(v, *value_type)
        && !type_is_assignable(*value_type, v)) {
        semantic_error_with_hints(ctx, PGY_CODE_SEM_TYPE_MISMATCH,
            PGY_CAUSE_ARRAY_LITERAL_ELEMENT_TYPE_MISMATCH,
            PGY_FIX_ALIGN_ARRAY_ELEMENT_TYPES, ast_map_literal_value(expr, i),
            "Map literal value type mismatch: expected '%s', got '%s'",
            type_name_or_unknown(*value_type), type_name_or_unknown(v));
        *value_type = TYPE_UNKNOWN;
    }
}

Type *
type_check_map_literal(ASTNode *expr, SemanticContext *ctx)
{
    size_t n = ast_map_literal_count(expr);
    Type *key_type = TYPE_UNKNOWN;
    Type *value_type = TYPE_UNKNOWN;
    Type *args[2];

    /* An empty map literal carries no entry types; it takes a HashMap<K, V>
     * site type, else reports Unknown for the binding annotation to settle. */
    if (n == 0) {
        Type *expected = ctx != NULL ? ctx->expected_collection_type : NULL;
        return type_is_constructed_named(expected, "HashMap")
            ? expected : TYPE_UNKNOWN;
    }

    Type *declared_value = ctx != NULL
        && type_is_constructed_named(ctx->expected_collection_type, "HashMap")
        ? type_get_constructed_arg(ctx->expected_collection_type, 1) : NULL;
    for (size_t i = 0; i < n; i++) {
        Type *k = expr_collection_normalize_type(
            type_check_expression(ast_map_literal_key(expr, i), ctx));
        Type *v = expr_collection_normalize_type(
            type_check_literal_element(ast_map_literal_value(expr, i),
                declared_value != NULL ? declared_value : value_type, ctx));
        callable_capability_record_retained_value(ctx, expr, ast_map_literal_key(expr, i), k);
        callable_capability_record_retained_value(ctx, expr, ast_map_literal_value(expr, i), v);
        semantic_reject_affine_aggregate_storage(
            ast_map_literal_key(expr, i), k, ctx, "map key storage");
        semantic_reject_affine_aggregate_storage(
            ast_map_literal_value(expr, i), v, ctx, "map value storage");
        map_literal_unify_entry(ctx, expr, i, &key_type, &value_type, k, v);
    }
    args[0] = key_type;
    args[1] = value_type;
    return type_create_constructed(TYPE_HASHMAP, args, 2);
}

Type *
type_check_array_access(ASTNode *expr, SemanticContext *ctx)
{
    ASTNode *array_node = ast_array_access_array(expr);
    ASTNode *index_node = ast_array_access_index(expr);
    Type *object_type = expr_collection_normalize_type(
        type_check_expression(array_node, ctx));
    Type *index_type  = expr_collection_normalize_type(
        type_check_expression(index_node, ctx));

    if (!type_equals(index_type, TYPE_INT)) {
        semantic_error_with_hints(ctx, PGY_CODE_SEM_TYPE_MISMATCH,
            PGY_CAUSE_ARRAY_ACCESS_INDEX_NON_INT, PGY_FIX_USE_INT_INDEX,
            index_node,
            "Array index must be Int, got '%s'",
            type_name_or_unknown(index_type));
        return TYPE_UNKNOWN;
    }

    if (type_is_constructed_named(object_type, "Array")
        || type_is_constructed_named(object_type, "Slice")) {
        Type *result = expr_collection_normalize_type(type_get_constructed_arg(object_type, 0));
        semantic_param_publication_projection_record_array(ctx, expr, array_node,
            index_node, object_type, index_type, result);
        return result;
    }

    semantic_error_with_hints(ctx, PGY_CODE_SEM_TYPE_MISMATCH,
        PGY_CAUSE_ARRAY_ACCESS_TARGET_NOT_INDEXABLE, PGY_FIX_USE_ARRAY_OR_SLICE,
        array_node,
        "Index access requires Array<T> or Slice<T>, got '%s'",
        type_name_or_unknown(object_type));
    return TYPE_UNKNOWN;
}
