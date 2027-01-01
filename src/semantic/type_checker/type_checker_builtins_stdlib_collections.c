#include <stdlib.h>
#include <string.h>

#include "type_checker_internal.h"
#include "type_checker_builtins_internal.h"
#include "type_checker_builtins_stdlib_collections_internal.h"
#include "type_checker_collection_policy.h"
#include "../diag_codes.h"
#include "../collection_ownership_fact.h"
#include "../function_param_flow/function_param_publication_owner.h"
#include "../indexed_string_borrow_owner.h"
#include "../call_argument_move_order_owner.h"


typedef struct StdlibCollectionBuiltinSpec {
    const char *name;
    StdlibCollectionBuiltinKind kind;
} StdlibCollectionBuiltinSpec;

static int
stdlib_collection_builtin_compare(const void *key, const void *entry)
{
    const char *name = *(const char * const *)key;
    const StdlibCollectionBuiltinSpec *spec = (const StdlibCollectionBuiltinSpec *)entry;

    return strcmp(name, spec->name);
}

static Type *
stdlib_collection_normalize_type(Type *type)
{
    return type != NULL ? type : TYPE_UNKNOWN;
}

/* The element a List or Queue read returns. The call records its checked type,
 * which is how a backend knows the receiver of `ListGet(rows, 0).id`. */
static Type *
stdlib_collection_element_result(ASTNode *expr, const char *name,
                                 Type *element, SemanticContext *ctx)
{
    Type *result = stdlib_collection_normalize_type(element);

    if (!ctx->has_error && result != NULL && result != TYPE_UNKNOWN
        && result->name != NULL && result->name[0] != '\0'
        && !ast_call_set_semantic_value_type_name_copy(expr, result->name))
        semantic_error(ctx, expr, "%s result type allocation failed", name);
    return result;
}

static StdlibCollectionBuiltinKind stdlib_collection_builtin_kind(const char *name)
{
    static const StdlibCollectionBuiltinSpec specs[] = {
        { "ArrayDrop", STDLIB_COLLECTION_ARRAY_DROP_STORAGE },
        { "ArrayDropOwnedStrings", STDLIB_COLLECTION_ARRAY_DROP_OWNED_STRINGS },
        { "ArrayFilter", STDLIB_COLLECTION_ARRAY_FILTER },
        { "ArrayLength", STDLIB_COLLECTION_ARRAY_LENGTH },
        { "ArrayMap", STDLIB_COLLECTION_ARRAY_MAP },
        { "ArrayPop", STDLIB_COLLECTION_ARRAY_POP },
        { "ArrayPush", STDLIB_COLLECTION_ARRAY_PUSH },
        { "ArrayPushOwnedString", STDLIB_COLLECTION_ARRAY_PUSH_OWNED_STRING },
        { "ArrayReverse", STDLIB_COLLECTION_ARRAY_REVERSE },
        { "ArraySet", STDLIB_COLLECTION_ARRAY_SET },
        { "ArraySetOwnedString", STDLIB_COLLECTION_ARRAY_SET_OWNED_STRING },
        { "ArraySort", STDLIB_COLLECTION_ARRAY_SORT },
        { "CompilerRetireArrayStorage", STDLIB_COLLECTION_COMPILER_RETIRE_ARRAY_STORAGE },
        { "ListGet", STDLIB_COLLECTION_LIST_GET },
        { "ListNew", STDLIB_COLLECTION_LIST_NEW },
        { "ListPush", STDLIB_COLLECTION_LIST_PUSH },
        { "ListRemove", STDLIB_COLLECTION_LIST_REMOVE },
        { "ListSet", STDLIB_COLLECTION_LIST_SET },
        { "ListSize", STDLIB_COLLECTION_LIST_SIZE },
        { "QueueEmpty", STDLIB_COLLECTION_QUEUE_EMPTY },
        { "QueueNew", STDLIB_COLLECTION_QUEUE_NEW },
        { "QueuePop", STDLIB_COLLECTION_QUEUE_POP },
        { "QueuePush", STDLIB_COLLECTION_QUEUE_PUSH },
        { "QueueSize", STDLIB_COLLECTION_QUEUE_SIZE },
        { "SetAdd", STDLIB_COLLECTION_SET_ADD },
        { "SetHas", STDLIB_COLLECTION_SET_HAS },
        { "SetNew", STDLIB_COLLECTION_SET_NEW },
        { "SetRemove", STDLIB_COLLECTION_SET_REMOVE },
        { "SetSize", STDLIB_COLLECTION_SET_SIZE },
        { "SetValues", STDLIB_COLLECTION_SET_VALUES },
        { "SliceCopy", STDLIB_COLLECTION_SLICE_COPY }
    };
    const StdlibCollectionBuiltinSpec *match;

    if (name == NULL)
        return STDLIB_COLLECTION_UNKNOWN;
    match = (const StdlibCollectionBuiltinSpec *)bsearch(&name, specs,
        sizeof(specs) / sizeof(specs[0]), sizeof(specs[0]),
        stdlib_collection_builtin_compare);
    return match != NULL ? match->kind : STDLIB_COLLECTION_UNKNOWN;
}

static bool stdlib_collection_builtin_mutates_storage(
    StdlibCollectionBuiltinKind kind);

bool
semantic_stdlib_array_argument_preserves_storage(const ASTNode *call, size_t ordinal)
{
    ASTNode *callee = ast_call_callee(call);
    if (ordinal != 0 || !ast_call_semantic_callee_is_stdlib(call)
        || ast_call_semantic_callee_decl_id(call) != 0
        || ast_call_semantic_callee_value_binding_id(call) != 0
        || callee == NULL || callee->type != AST_IDENTIFIER)
        return false;
    switch (stdlib_collection_builtin_kind(ast_identifier_name(callee))) {
    case STDLIB_COLLECTION_ARRAY_LENGTH:
    case STDLIB_COLLECTION_ARRAY_PUSH:
    case STDLIB_COLLECTION_ARRAY_PUSH_OWNED_STRING:
    case STDLIB_COLLECTION_ARRAY_SET:
    case STDLIB_COLLECTION_ARRAY_SET_OWNED_STRING:
    case STDLIB_COLLECTION_ARRAY_POP:
    case STDLIB_COLLECTION_ARRAY_REVERSE:
        return true;
    default:
        return false;
    }
}

/* A stdlib Array call that reads its receiver's length, sets an element in
 * place or shortens it: it never reallocates or frees the receiver's buffer. */
bool
semantic_stdlib_array_argument_keeps_buffer(const ASTNode *call, size_t ordinal)
{
    ASTNode *callee = ast_call_callee(call);
    if (ordinal != 0 || !ast_call_semantic_callee_is_stdlib(call)
        || ast_call_semantic_callee_decl_id(call) != 0
        || ast_call_semantic_callee_value_binding_id(call) != 0
        || callee == NULL || callee->type != AST_IDENTIFIER)
        return false;
    switch (stdlib_collection_builtin_kind(ast_identifier_name(callee))) {
    case STDLIB_COLLECTION_ARRAY_LENGTH:
    case STDLIB_COLLECTION_ARRAY_SET:
    case STDLIB_COLLECTION_ARRAY_POP:
        return true;
    default:
        return false;
    }
}

bool
semantic_stdlib_array_argument_preserves_elements(const ASTNode *call,
    size_t ordinal, SemanticContext *ctx)
{
    if (ordinal != 0 || !semantic_stdlib_array_argument_preserves_storage(call, ordinal)
        || !semantic_param_publication_checked_call(ctx, call)
        || !semantic_param_publication_checked_argument(ctx, call, ordinal)) return false;
    ASTNode *callee = ast_call_callee(call);
    StdlibCollectionBuiltinKind kind = stdlib_collection_builtin_kind(ast_identifier_name(callee));
    bool length = kind == STDLIB_COLLECTION_ARRAY_LENGTH;
    bool owned_push = kind == STDLIB_COLLECTION_ARRAY_PUSH_OWNED_STRING ||
        (kind == STDLIB_COLLECTION_ARRAY_PUSH &&
         semantic_collection_owned_string_push_effect_current(
             call, ast_call_argument(call, 0), ctx));
    bool owned_set = kind == STDLIB_COLLECTION_ARRAY_SET_OWNED_STRING;
    bool owned_pop = kind == STDLIB_COLLECTION_ARRAY_POP &&
        semantic_collection_owned_string_pop_effect_current(
            call, ast_call_argument(call, 0), ctx);
    size_t value_ordinal = owned_set ? 2u : 1u;
    size_t expected_arity = length || owned_pop ? 1u : owned_set ? 3u : 2u;
    if ((!length && !owned_push && !owned_set && !owned_pop)
        || ast_call_arg_count(call) != expected_arity) return false;
    /* Element ownership belongs to the collection-effect owner.  Do not
     * recreate it here from Clone/Concat spelling: the exact receipt also
     * proves its receiver and, for a general ArrayPush, its source call.  An
     * owned pop retires exactly the removed String, so the same receipt proves
     * that every element still in the Array remains owned. */
    if (!length && !owned_pop && !(owned_set
            ? semantic_collection_owned_string_set_effect_current(
                call, ast_call_argument(call, 0), ctx)
            : semantic_collection_owned_string_push_effect_current(
                call, ast_call_argument(call, 0), ctx)))
        return false;
    SemanticPublishedValue array = semantic_param_publication_value(ctx, ast_call_argument(call, 0));
    SemanticPublishedValue result = semantic_param_publication_value(ctx, call);
    if (!array.ok || array.meta || !type_is_constructed_named(array.type, "Array")
        || !result.ok || result.meta || !type_equals(result.type, length ? TYPE_INT : TYPE_VOID)) return false;
    if (length) return true;
    if (owned_pop)
        return type_equals(type_get_constructed_arg(array.type, 0),
            TYPE_STRING);
    SemanticPublishedValue item = semantic_param_publication_value(
        ctx, ast_call_argument(call, value_ordinal));
    return semantic_param_publication_checked_argument(ctx, call, value_ordinal)
        && type_equals(type_get_constructed_arg(array.type, 0), TYPE_STRING)
        && item.ok && !item.meta && type_equals(item.type, TYPE_STRING);
}

static bool stdlib_collection_builtin_mutates_storage(StdlibCollectionBuiltinKind kind)
{
    return kind == STDLIB_COLLECTION_LIST_PUSH
        || kind == STDLIB_COLLECTION_LIST_SET
        || kind == STDLIB_COLLECTION_LIST_REMOVE
        || kind == STDLIB_COLLECTION_SET_ADD
        || kind == STDLIB_COLLECTION_SET_REMOVE
        || kind == STDLIB_COLLECTION_QUEUE_PUSH
        || kind == STDLIB_COLLECTION_QUEUE_POP
        || kind == STDLIB_COLLECTION_ARRAY_PUSH
        || kind == STDLIB_COLLECTION_ARRAY_PUSH_OWNED_STRING
        || kind == STDLIB_COLLECTION_ARRAY_DROP_OWNED_STRINGS
        || kind == STDLIB_COLLECTION_ARRAY_DROP_STORAGE
        || kind == STDLIB_COLLECTION_COMPILER_RETIRE_ARRAY_STORAGE
        || kind == STDLIB_COLLECTION_ARRAY_SET
        || kind == STDLIB_COLLECTION_ARRAY_SET_OWNED_STRING
        || kind == STDLIB_COLLECTION_ARRAY_POP
        || kind == STDLIB_COLLECTION_ARRAY_SORT
        || kind == STDLIB_COLLECTION_ARRAY_REVERSE;
}

bool semantic_stdlib_collection_argument_mutates_storage(
    const ASTNode *call, size_t ordinal)
{
    ASTNode *callee = call != NULL ? ast_call_callee(call) : NULL;
    if (call == NULL || ordinal != 0 || !ast_call_semantic_callee_is_stdlib(call) ||
        ast_call_semantic_callee_decl_id(call) != 0 ||
        ast_call_semantic_callee_value_binding_id(call) != 0 ||
        callee == NULL || callee->type != AST_IDENTIFIER)
        return false;
    return stdlib_collection_builtin_mutates_storage(
        stdlib_collection_builtin_kind(ast_identifier_name(callee)));
}

static bool
stdlib_collection_builtin_is_array_family(StdlibCollectionBuiltinKind kind)
{
    return kind >= STDLIB_COLLECTION_ARRAY_LENGTH
        && kind <= STDLIB_COLLECTION_SLICE_COPY;
}

Type *
type_check_stdlib_collection_call(ASTNode *expr,
                                  const char *name,
                                  SemanticContext *ctx,
                                  bool *handled_out)
{
    StdlibCollectionBuiltinKind kind = stdlib_collection_builtin_kind(name);

    if (kind == STDLIB_COLLECTION_UNKNOWN) {
        if (handled_out != NULL)
            *handled_out = false;
        return NULL;
    }

    if (handled_out != NULL)
        *handled_out = true;

    if (reject_parallel_collection_mutator(
            expr, name, stdlib_collection_builtin_mutates_storage(kind), ctx))
        return TYPE_UNKNOWN;

    if (stdlib_collection_builtin_is_array_family(kind)) {
        /* Callback effects belong to invocation, never a fixed-local row. */
        if (kind != STDLIB_COLLECTION_ARRAY_MAP && kind != STDLIB_COLLECTION_ARRAY_FILTER)
            semantic_record_builtin_effect(ctx, expr, name);
        return type_check_stdlib_array_call(expr, name, kind, ctx);
    }

    semantic_record_builtin_effect(ctx, expr, name);

    ASTNode *arg0 = ast_call_argument(expr, 0);
    ASTNode *arg1 = ast_call_argument(expr, 1);
    ASTNode *arg2 = ast_call_argument(expr, 2);

    if (kind == STDLIB_COLLECTION_LIST_NEW) {
        if (!check_call_arity(expr, 0, name, ctx))
            return TYPE_UNKNOWN;
        return semantic_empty_collection_site_type(expr, ctx);
    }
    if (kind == STDLIB_COLLECTION_LIST_PUSH) {
        Type *list_type;
        Type *value_type;
        if (!check_call_arity(expr, 2, name, ctx))
            return TYPE_UNKNOWN;
        list_type = stdlib_collection_normalize_type(
            type_check_expression(arg0, ctx));
        if (reject_non_inout_param_collection_mutator_receiver(
                arg0, list_type, "ListPush", "list", ctx))
            return TYPE_UNKNOWN;
        value_type = stdlib_collection_normalize_type(
            type_check_stored_value_at_typed_site(arg1,
                type_get_constructed_arg(list_type, 0), ctx));
        reject_borrowed_boundary_container_store(
            arg1, value_type, "list", "ListPush", ctx);
        if (type_is_constructed_named(list_type, "List")
            && type_constructed_arg_count(list_type) == 1) {
            require_assignable(value_type,
                type_constructed_arg(list_type, 0),
                arg1, ctx);
        } else if (list_type != NULL && list_type != TYPE_UNKNOWN) {
            semantic_error_with_hints(ctx, PGY_CODE_SEM_BUILTIN_ARGS_INVALID,
                PGY_CAUSE_BUILTIN_SIGNATURE_MISMATCH,
                PGY_FIX_MATCH_BUILTIN_SIGNATURE, arg0,
                "ListPush expects List<T> as first argument, got '%s'",
                list_type->name != NULL ? list_type->name : "<type>");
        }
        return TYPE_VOID;
    }
    if (kind == STDLIB_COLLECTION_LIST_GET) {
        Type *list_type;
        Type *index_type;
        if (!check_call_arity(expr, 2, name, ctx))
            return TYPE_UNKNOWN;
        list_type = stdlib_collection_normalize_type(
            type_check_expression(arg0, ctx));
        index_type = stdlib_collection_normalize_type(
            type_check_expression(arg1, ctx));
        require_assignable(index_type, TYPE_INT, arg1, ctx);
        if (type_is_constructed_named(list_type, "List")
            && type_constructed_arg_count(list_type) == 1) {
            return stdlib_collection_element_result(expr, name,
                type_constructed_arg(list_type, 0), ctx);
        }
        if (list_type != NULL && list_type != TYPE_UNKNOWN) {
            semantic_error_with_hints(ctx, PGY_CODE_SEM_BUILTIN_ARGS_INVALID,
                PGY_CAUSE_BUILTIN_SIGNATURE_MISMATCH,
                PGY_FIX_MATCH_BUILTIN_SIGNATURE, arg0,
                "ListGet expects List<T> as first argument, got '%s'",
                list_type->name != NULL ? list_type->name : "<type>");
        }
        return TYPE_INT;
    }
    if (kind == STDLIB_COLLECTION_LIST_SET) {
        Type *list_type;
        Type *index_type;
        Type *value_type;
        if (!check_call_arity(expr, 3, name, ctx))
            return TYPE_UNKNOWN;
        list_type = stdlib_collection_normalize_type(
            type_check_expression(arg0, ctx));
        if (reject_non_inout_param_collection_mutator_receiver(
                arg0, list_type, "ListSet", "list", ctx))
            return TYPE_UNKNOWN;
        index_type = stdlib_collection_normalize_type(
            type_check_expression(arg1, ctx));
        value_type = stdlib_collection_normalize_type(
            type_check_stored_value_at_typed_site(arg2,
                type_get_constructed_arg(list_type, 0), ctx));
        reject_borrowed_boundary_container_store(
            arg2, value_type, "list", "ListSet", ctx);
        require_assignable(index_type, TYPE_INT, arg1, ctx);
        if (type_is_constructed_named(list_type, "List")
            && type_constructed_arg_count(list_type) == 1) {
            require_assignable(value_type,
                type_constructed_arg(list_type, 0),
                arg2, ctx);
            /* A List<String> frees the String it replaces (C and LLVM). */
            if (type_equals(type_constructed_arg(list_type, 0), TYPE_STRING))
                semantic_indexed_string_borrow_invalidate_owned_element(arg0, ctx);
            if (type_equals(type_constructed_arg(list_type, 0), TYPE_STRING)
                && !semantic_formal_release_record_element(arg0, ctx))
                return TYPE_UNKNOWN;
        } else if (list_type != NULL && list_type != TYPE_UNKNOWN) {
            semantic_error_with_hints(ctx, PGY_CODE_SEM_BUILTIN_ARGS_INVALID,
                PGY_CAUSE_BUILTIN_SIGNATURE_MISMATCH,
                PGY_FIX_MATCH_BUILTIN_SIGNATURE, arg0,
                "ListSet expects List<T> as first argument, got '%s'",
                list_type->name != NULL ? list_type->name : "<type>");
        }
        return TYPE_VOID;
    }
    if (kind == STDLIB_COLLECTION_LIST_SIZE) {
        Type *list_type;
        if (!check_call_arity(expr, 1, name, ctx))
            return TYPE_UNKNOWN;
        list_type = stdlib_collection_normalize_type(
            type_check_expression(arg0, ctx));
        if (list_type != NULL && list_type != TYPE_UNKNOWN
            && !type_is_constructed_named(list_type, "List")) {
            semantic_error_with_hints(ctx, PGY_CODE_SEM_BUILTIN_ARGS_INVALID,
                PGY_CAUSE_BUILTIN_SIGNATURE_MISMATCH,
                PGY_FIX_MATCH_BUILTIN_SIGNATURE, arg0,
                "ListSize expects List<T> as first argument, got '%s'",
                list_type->name != NULL ? list_type->name : "<type>");
        }
        return TYPE_INT;
    }
    if (kind == STDLIB_COLLECTION_LIST_REMOVE) {
        Type *list_type;
        Type *index_type;
        if (!check_call_arity(expr, 2, name, ctx))
            return TYPE_UNKNOWN;
        list_type = stdlib_collection_normalize_type(
            type_check_expression(arg0, ctx));
        if (reject_non_inout_param_collection_mutator_receiver(
                arg0, list_type, "ListRemove", "list", ctx))
            return TYPE_UNKNOWN;
        index_type = stdlib_collection_normalize_type(
            type_check_expression(arg1, ctx));
        require_assignable(index_type, TYPE_INT, arg1, ctx);
        if (list_type != NULL && list_type != TYPE_UNKNOWN
            && !type_is_constructed_named(list_type, "List")) {
            semantic_error_with_hints(ctx, PGY_CODE_SEM_BUILTIN_ARGS_INVALID,
                PGY_CAUSE_BUILTIN_SIGNATURE_MISMATCH,
                PGY_FIX_MATCH_BUILTIN_SIGNATURE, arg0,
                "ListRemove expects List<T> as first argument, got '%s'",
                list_type->name != NULL ? list_type->name : "<type>");
        }
        /* A List<String> frees the String it removes (C and LLVM). */
        if (type_is_constructed_named(list_type, "List")
            && type_constructed_arg_count(list_type) == 1
            && type_equals(type_constructed_arg(list_type, 0), TYPE_STRING)) {
            semantic_indexed_string_borrow_invalidate_owned_element(arg0, ctx);
            if (!semantic_formal_release_record_element(arg0, ctx))
                return TYPE_UNKNOWN;
        }
        return TYPE_INT;
    }
    if (kind == STDLIB_COLLECTION_SET_NEW) {
        if (!check_call_arity(expr, 0, name, ctx))
            return TYPE_UNKNOWN;
        return semantic_empty_collection_site_type(expr, ctx);
    }
    if (kind == STDLIB_COLLECTION_SET_ADD
        || kind == STDLIB_COLLECTION_SET_REMOVE) {
        Type *set_type;
        Type *value_type;
        if (!check_call_arity(expr, 2, name, ctx))
            return TYPE_UNKNOWN;
        set_type = stdlib_collection_normalize_type(
            type_check_expression(arg0, ctx));
        if (reject_non_inout_param_collection_mutator_receiver(
                arg0, set_type, name, "set", ctx))
            return TYPE_UNKNOWN;
        value_type = stdlib_collection_normalize_type(
            type_check_expression(arg1, ctx));
        if (kind == STDLIB_COLLECTION_SET_ADD) {
            reject_borrowed_boundary_container_store(
                arg1, value_type, "set", "SetAdd", ctx);
        }
        if (type_is_constructed_named(set_type, "Set")
            && type_constructed_arg_count(set_type) == 1) {
            require_assignable(value_type,
                type_constructed_arg(set_type, 0),
                arg1, ctx);
        } else if (set_type != NULL && set_type != TYPE_UNKNOWN) {
            semantic_error_with_hints(ctx, PGY_CODE_SEM_BUILTIN_ARGS_INVALID,
                PGY_CAUSE_BUILTIN_SIGNATURE_MISMATCH,
                PGY_FIX_MATCH_BUILTIN_SIGNATURE, arg0,
                "%s expects Set<T> as first argument, got '%s'",
                name,
                set_type->name != NULL ? set_type->name : "<type>");
        }
        return TYPE_VOID;
    }
    if (kind == STDLIB_COLLECTION_SET_HAS) {
        Type *set_type;
        Type *value_type;
        if (!check_call_arity(expr, 2, name, ctx))
            return TYPE_UNKNOWN;
        set_type = stdlib_collection_normalize_type(
            type_check_expression(arg0, ctx));
        value_type = stdlib_collection_normalize_type(
            type_check_expression(arg1, ctx));
        if (type_is_constructed_named(set_type, "Set")
            && type_constructed_arg_count(set_type) == 1) {
            require_assignable(value_type,
                type_constructed_arg(set_type, 0),
                arg1, ctx);
        } else if (set_type != NULL && set_type != TYPE_UNKNOWN) {
            semantic_error_with_hints(ctx, PGY_CODE_SEM_BUILTIN_ARGS_INVALID,
                PGY_CAUSE_BUILTIN_SIGNATURE_MISMATCH,
                PGY_FIX_MATCH_BUILTIN_SIGNATURE, arg0,
                "SetHas expects Set<T> as first argument, got '%s'",
                set_type->name != NULL ? set_type->name : "<type>");
        }
        return TYPE_BOOL;
    }
    if (kind == STDLIB_COLLECTION_SET_SIZE) {
        Type *set_type;
        if (!check_call_arity(expr, 1, name, ctx))
            return TYPE_UNKNOWN;
        set_type = stdlib_collection_normalize_type(
            type_check_expression(arg0, ctx));
        if (set_type != NULL && set_type != TYPE_UNKNOWN
            && !type_is_constructed_named(set_type, "Set")) {
            semantic_error_with_hints(ctx, PGY_CODE_SEM_BUILTIN_ARGS_INVALID,
                PGY_CAUSE_BUILTIN_SIGNATURE_MISMATCH,
                PGY_FIX_MATCH_BUILTIN_SIGNATURE, arg0,
                "SetSize expects Set<T> as first argument, got '%s'",
                set_type->name != NULL ? set_type->name : "<type>");
        }
        return TYPE_INT;
    }
    if (kind == STDLIB_COLLECTION_SET_VALUES) {
        Type *set_type;
        Type *inner_type;
        Type *args[1];
        if (!check_call_arity(expr, 1, name, ctx))
            return TYPE_UNKNOWN;
        set_type = stdlib_collection_normalize_type(
            type_check_expression(arg0, ctx));
        if (type_is_constructed_named(set_type, "Set")
            && type_constructed_arg_count(set_type) == 1) {
            inner_type = type_constructed_arg(set_type, 0);
            if (!type_checker_ordered_collection_key_supported(inner_type)) {
                semantic_error_with_hints(ctx, PGY_CODE_SEM_BUILTIN_ARGS_INVALID,
                    PGY_CAUSE_BUILTIN_SIGNATURE_MISMATCH,
                    PGY_FIX_MATCH_BUILTIN_SIGNATURE, arg0,
                    "SetValues currently supports only Set<String>, Set<Int>, Set<Long>, or Set<Bool>, got '%s'",
                    set_type->name != NULL ? set_type->name : "<type>");
            }
            args[0] = inner_type != NULL ? inner_type : TYPE_UNKNOWN;
            return type_create_constructed(TYPE_ARRAY, args, 1);
        }
        if (set_type != NULL && set_type != TYPE_UNKNOWN) {
            semantic_error_with_hints(ctx, PGY_CODE_SEM_BUILTIN_ARGS_INVALID,
                PGY_CAUSE_BUILTIN_SIGNATURE_MISMATCH,
                PGY_FIX_MATCH_BUILTIN_SIGNATURE, arg0,
                "SetValues expects Set<T> as first argument, got '%s'",
                set_type->name != NULL ? set_type->name : "<type>");
        }
        return TYPE_UNKNOWN;
    }
    if (kind == STDLIB_COLLECTION_QUEUE_NEW) {
        if (!check_call_arity(expr, 0, name, ctx))
            return TYPE_UNKNOWN;
        return semantic_empty_collection_site_type(expr, ctx);
    }
    if (kind == STDLIB_COLLECTION_QUEUE_PUSH) {
        Type *queue_type;
        Type *value_type;
        if (!check_call_arity(expr, 2, name, ctx))
            return TYPE_UNKNOWN;
        queue_type = stdlib_collection_normalize_type(
            type_check_expression(arg0, ctx));
        if (reject_non_inout_param_collection_mutator_receiver(
                arg0, queue_type, "QueuePush", "queue", ctx))
            return TYPE_UNKNOWN;
        value_type = stdlib_collection_normalize_type(
            type_check_stored_value_at_typed_site(arg1,
                type_get_constructed_arg(queue_type, 0), ctx));
        reject_borrowed_boundary_container_store(
            arg1, value_type, "queue", "QueuePush", ctx);
        if (type_is_constructed_named(queue_type, "Queue")
            && type_constructed_arg_count(queue_type) == 1) {
            require_assignable(value_type,
                type_constructed_arg(queue_type, 0),
                arg1, ctx);
        } else if (queue_type != NULL && queue_type != TYPE_UNKNOWN) {
            semantic_error_with_hints(ctx, PGY_CODE_SEM_BUILTIN_ARGS_INVALID,
                PGY_CAUSE_BUILTIN_SIGNATURE_MISMATCH,
                PGY_FIX_MATCH_BUILTIN_SIGNATURE, arg0,
                "QueuePush expects Queue<T> as first argument, got '%s'",
                queue_type->name != NULL ? queue_type->name : "<type>");
        }
        return TYPE_VOID;
    }
    if (kind == STDLIB_COLLECTION_QUEUE_POP) {
        Type *queue_type;
        if (!check_call_arity(expr, 1, name, ctx))
            return TYPE_UNKNOWN;
        queue_type = stdlib_collection_normalize_type(
            type_check_expression(arg0, ctx));
        if (reject_non_inout_param_collection_mutator_receiver(
                arg0, queue_type, "QueuePop", "queue", ctx))
            return TYPE_UNKNOWN;
        if (type_is_constructed_named(queue_type, "Queue")
            && type_constructed_arg_count(queue_type) == 1) {
            return stdlib_collection_element_result(expr, name,
                type_constructed_arg(queue_type, 0), ctx);
        }
        if (queue_type != NULL && queue_type != TYPE_UNKNOWN) {
            semantic_error_with_hints(ctx, PGY_CODE_SEM_BUILTIN_ARGS_INVALID,
                PGY_CAUSE_BUILTIN_SIGNATURE_MISMATCH,
                PGY_FIX_MATCH_BUILTIN_SIGNATURE, arg0,
                "QueuePop expects Queue<T> as first argument, got '%s'",
                queue_type->name != NULL ? queue_type->name : "<type>");
        }
        return TYPE_INT;
    }
    if (kind == STDLIB_COLLECTION_QUEUE_SIZE
        || kind == STDLIB_COLLECTION_QUEUE_EMPTY) {
        Type *queue_type;
        if (!check_call_arity(expr, 1, name, ctx))
            return TYPE_UNKNOWN;
        queue_type = stdlib_collection_normalize_type(
            type_check_expression(arg0, ctx));
        if (queue_type != NULL && queue_type != TYPE_UNKNOWN
            && !type_is_constructed_named(queue_type, "Queue")) {
            semantic_error_with_hints(ctx, PGY_CODE_SEM_BUILTIN_ARGS_INVALID,
                PGY_CAUSE_BUILTIN_SIGNATURE_MISMATCH,
                PGY_FIX_MATCH_BUILTIN_SIGNATURE, arg0,
                "%s expects Queue<T> as first argument, got '%s'",
                name,
                queue_type->name != NULL ? queue_type->name : "<type>");
        }
        return kind == STDLIB_COLLECTION_QUEUE_EMPTY ? TYPE_BOOL : TYPE_INT;
    }

    return NULL;
}
