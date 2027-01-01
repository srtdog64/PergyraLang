#ifdef PGY_LLVM_ENABLED

#include "llvm_expr_aggregate.h"

#include <string.h>
#include <limits.h>

#include "llvm_backend_type_map_internal.h"
#include "llvm_expr_emit_support.h"
#include "llvm_expr_call_collections_map_exports.h"
#include "llvm_internal_api.h"
#include "llvm_mir_store_coercion.h"
#include "../codegen_hashmap_key_policy.h"

LLVMValueRef
llvm_emit_tuple_literal_expr(ASTNode *node, LLVMGenCtx *ctx)
{
    size_t n = ast_tuple_literal_count(node);
    if (n < 2)
        return llvm_expression_error(ctx, node,
            "LLVM tuple literal requires at least 2 elements");

    LLVMValueRef *vals = pgy_arena_calloc(&ctx->scratch,
        n * sizeof(LLVMValueRef));
    LLVMTypeRef *tys = pgy_arena_calloc(&ctx->scratch,
        n * sizeof(LLVMTypeRef));
    if (vals == NULL || tys == NULL)
        return llvm_expression_error(ctx, node,
            "LLVM tuple literal allocation failed");

    for (size_t i = 0; i < n; i++) {
        vals[i] = llvm_emit_expression(ast_tuple_literal_element(node, i), ctx);
        if (vals[i] == NULL) {
            if (ctx != NULL && !ctx->has_error) {
                llvm_set_error_at_with_hints(ctx, node,
                    PGY_CODE_LLVM_TYPE_UNSUPPORTED,
                    PGY_CAUSE_LLVM_TYPE_UNSUPPORTED,
                    PGY_FIX_INSPECT_MIR_INVENTORY,
                    "LLVM tuple literal could not lower element %zu",
                    i);
            }
            return NULL;
        }
        tys[i] = LLVMTypeOf(vals[i]);
    }

    LLVMTypeRef tup_ty = LLVMStructTypeInContext(ctx->context, tys,
        (unsigned)n, 0);
    LLVMValueRef agg = LLVMGetUndef(tup_ty);
    for (size_t i = 0; i < n; i++)
        agg = LLVMBuildInsertValue(ctx->builder, agg, vals[i],
            (unsigned)i, llvm_tmp_name(ctx));
    return agg;
}

LLVMValueRef
llvm_emit_stored_element(ASTNode *value, const char *type_name,
                         LLVMTypeRef type, LLVMGenCtx *ctx)
{
    const char *saved_expected_type_name = ctx->expected_type_name;
    LLVMTypeRef saved_ret_type = ctx->current_ret_type;
    LLVMValueRef result;

    if (type != NULL) {
        ctx->expected_type_name = type_name;
        ctx->current_ret_type = type;
    }
    result = llvm_emit_expression(value, ctx);
    ctx->expected_type_name = saved_expected_type_name;
    ctx->current_ret_type = saved_ret_type;
    return result;
}

static const char *
llvm_sequence_expected_type_name(LLVMGenCtx *ctx)
{
    const char *expected_type_name;
    char *alias_target_type_name;

    if (ctx == NULL)
        return NULL;
    expected_type_name = ctx->expected_type_name;
    if (expected_type_name == NULL)
        return NULL;
    alias_target_type_name = llvm_render_alias_target_type_name_from_headers(
        ctx, expected_type_name, &ctx->scratch);
    if (alias_target_type_name != NULL)
        return alias_target_type_name;
    return expected_type_name;
}

/* A `[...]` literal whose binding type is List<T>/Queue<T>. Mirrors the set
 * literal: the raw list/queue runtime (pgy_<kind>_new_raw_export +
 * pgy_<kind>_push[_string]_raw_export), keyed off the contextual element type. */
static LLVMValueRef
llvm_emit_seq_list_queue_literal(ASTNode *node, LLVMGenCtx *ctx,
                                 const char *kind,
                                 const char *expected_type_name)
{
    size_t count = ast_array_literal_count(node);
    bool is_list = strcmp(kind, "list") == 0;
    PgyTypeKind expected_kind = pgy_classify_type(expected_type_name);
    char elem_buf[128];
    char new_name[64];
    char push_name[64];
    char push_str_name[64];
    LLVMTypeRef seq_ty;
    LLVMTypeRef elem_ty;
    LLVMValueRef tmp;
    LLVMFuncEntry *new_fn;
    bool is_string;

    if (expected_type_name == NULL
        || expected_kind != (is_list ? PGY_TK_LIST : PGY_TK_QUEUE)
        || !llvm_constructed_arg_name_copy(expected_type_name, 0, elem_buf,
                sizeof(elem_buf))) {
        llvm_expr_set_missing_type_error(ctx, node, "sequence literal expression");
        return NULL;
    }
    seq_ty = is_list ? llvm_list_struct_type(ctx, elem_buf)
                     : llvm_queue_struct_type(ctx, elem_buf);
    elem_ty = pergyra_type_to_llvm(ctx, elem_buf);
    if (ctx->has_error || seq_ty == NULL || elem_ty == NULL)
        return llvm_expression_error(ctx, node,
            "LLVM sequence literal could not lower List/Queue<T> type");
    tmp = llvm_create_entry_alloca(ctx, seq_ty, llvm_tmp_name(ctx));
    if (tmp == NULL)
        return llvm_expression_error(ctx, node,
            "LLVM sequence literal could not allocate temporary");
    LLVMBuildStore(ctx->builder, LLVMConstNull(seq_ty), tmp);
    snprintf(new_name, sizeof(new_name), "pgy_%s_new_raw_export", kind);
    snprintf(push_name, sizeof(push_name), "pgy_%s_push_raw_export", kind);
    snprintf(push_str_name, sizeof(push_str_name),
        "pgy_%s_push_string_raw_export", kind);
    new_fn = llvm_lookup_function(ctx, new_name);
    if (new_fn == NULL)
        return llvm_expression_error(ctx, node,
            "LLVM sequence literal requires a registered runtime new function");
    {
        LLVMValueRef args[] = {
            LLVMBuildBitCast(ctx->builder, tmp, ctx->type_i8ptr,
                llvm_tmp_name(ctx)),
            llvm_sizeof_type_i64(ctx, elem_ty)
        };
        LLVMBuildCall2(ctx->builder, new_fn->fn_type, new_fn->fn, args, 2, "");
    }
    is_string = strcmp(elem_buf, "String") == 0;
    for (size_t i = 0; i < count; i++) {
        LLVMValueRef value = llvm_emit_stored_element(
            ast_array_literal_element(node, i), elem_buf, elem_ty, ctx);
        if (value == NULL)
            return llvm_expression_error(ctx, node,
                "LLVM sequence literal could not lower an element");
        value = llvm_mir_coerce_value_for_store(ctx, value, elem_ty);
        if (LLVMTypeOf(value) != elem_ty)
            return llvm_expression_error(ctx, node,
                "LLVM sequence literal element does not match List/Queue<T> element type");
        if (is_string) {
            LLVMFuncEntry *add_fn = llvm_lookup_function(ctx, push_str_name);
            LLVMValueRef args[2];
            if (add_fn == NULL)
                return llvm_expression_error(ctx, node,
                    "LLVM sequence literal requires the string push runtime function");
            args[0] = LLVMBuildBitCast(ctx->builder, tmp, ctx->type_i8ptr,
                llvm_tmp_name(ctx));
            args[1] = value;
            LLVMBuildCall2(ctx->builder, add_fn->fn_type, add_fn->fn, args, 2, "");
        } else {
            LLVMValueRef etmp = llvm_create_entry_alloca(ctx, elem_ty,
                llvm_tmp_name(ctx));
            LLVMFuncEntry *add_fn;
            LLVMValueRef args[3];
            if (etmp == NULL)
                return llvm_expression_error(ctx, node,
                    "LLVM sequence literal could not allocate element temporary");
            LLVMBuildStore(ctx->builder, value, etmp);
            add_fn = llvm_lookup_function(ctx, push_name);
            if (add_fn == NULL)
                return llvm_expression_error(ctx, node,
                    "LLVM sequence literal requires the push runtime function");
            args[0] = LLVMBuildBitCast(ctx->builder, tmp, ctx->type_i8ptr,
                llvm_tmp_name(ctx));
            args[1] = LLVMBuildBitCast(ctx->builder, etmp, ctx->type_i8ptr,
                llvm_tmp_name(ctx));
            args[2] = llvm_sizeof_type_i64(ctx, elem_ty);
            LLVMBuildCall2(ctx->builder, add_fn->fn_type, add_fn->fn, args, 3, "");
        }
    }
    return LLVMBuildLoad2(ctx->builder, seq_ty, tmp, llvm_tmp_name(ctx));
}

/* Build an array literal whose element is a struct value passed across the
 * runtime boundary by pointer, via the raw export path. Two callers:
 *   - one-level nested array [[..],[..]] (element = PgyArray_<T>), and
 *   - array of class instances [P(5), P(7)] (element = the class struct).
 * The outer struct (PgyArray_<suffix>) is initialized in place and each element
 * is pushed by pointer so the runtime boundary uses the indirect ABI. For the
 * nested case the inner `data` pointer is shared (shallow copy) - correct under
 * Pergyra's no-free model; for the class case the element struct is copied by
 * value into the array slot, matching the C backend. */
static LLVMValueRef
llvm_emit_nested_array_literal_raw(ASTNode *node, LLVMGenCtx *ctx, size_t count,
                                   const char *elem_name,
                                   LLVMTypeRef elem_type, const char *suffix,
                                   LLVMValueRef first_value)
{
    LLVMTypeRef array_type = llvm_array_struct_type(ctx, suffix);
    LLVMFuncEntry *new_fn;
    LLVMFuncEntry *push_fn;
    LLVMValueRef tmp;
    LLVMValueRef raw_arr;
    LLVMValueRef elem_size;

    if (ctx->has_error || array_type == NULL)
        return llvm_expression_error(ctx, node,
            "LLVM nested array literal could not lower Array<Array<T>> type");
    new_fn = llvm_lookup_function(ctx, "pgy_array_new_raw_export");
    push_fn = llvm_lookup_function(ctx, "pgy_array_push_raw_export");
    if (new_fn == NULL || push_fn == NULL)
        return llvm_expression_error(ctx, node,
            "LLVM nested array literal requires raw array runtime functions");

    tmp = llvm_create_entry_alloca(ctx, array_type, llvm_tmp_name(ctx));
    if (tmp == NULL)
        return llvm_expression_error(ctx, node,
            "LLVM nested array literal could not allocate array temporary");
    raw_arr = LLVMBuildBitCast(ctx->builder, tmp, ctx->type_i8ptr,
        llvm_tmp_name(ctx));
    elem_size = LLVMSizeOf(elem_type);
    if (LLVMTypeOf(elem_size) != ctx->type_i64)
        elem_size = LLVMBuildZExtOrBitCast(ctx->builder, elem_size,
            ctx->type_i64, llvm_tmp_name(ctx));

    {
        LLVMValueRef new_args[] = {
            raw_arr, LLVMConstInt(ctx->type_i64, (unsigned long long)count, 0),
            elem_size
        };
        LLVMBuildCall2(ctx->builder, new_fn->fn_type, new_fn->fn, new_args, 3,
            "");
    }
    for (size_t i = 0; i < count; i++) {
        LLVMValueRef elem = i == 0 ? first_value
            : llvm_emit_stored_element(ast_array_literal_element(node, i),
                  elem_name, elem_type, ctx);
        LLVMValueRef elem_alloca;
        if (elem == NULL) {
            if (ctx != NULL && !ctx->has_error)
                llvm_set_error_at_with_hints(ctx, node,
                    PGY_CODE_LLVM_TYPE_UNSUPPORTED,
                    PGY_CAUSE_LLVM_TYPE_UNSUPPORTED,
                    PGY_FIX_INSPECT_MIR_INVENTORY,
                    "LLVM nested array literal could not lower element %zu", i);
            return NULL;
        }
        elem_alloca = llvm_create_entry_alloca(ctx, elem_type,
            llvm_tmp_name(ctx));
        LLVMBuildStore(ctx->builder, elem, elem_alloca);
        {
            LLVMValueRef push_args[] = {
                raw_arr,
                LLVMBuildBitCast(ctx->builder, elem_alloca, ctx->type_i8ptr,
                    llvm_tmp_name(ctx)),
                elem_size
            };
            LLVMBuildCall2(ctx->builder, push_fn->fn_type, push_fn->fn,
                push_args, 3, "");
        }
    }
    return LLVMBuildLoad2(ctx->builder, array_type, tmp, llvm_tmp_name(ctx));
}

LLVMValueRef
llvm_emit_array_literal_expr(ASTNode *node, LLVMGenCtx *ctx)
{
    size_t count = ast_array_literal_count(node);
    const char *inner_name = NULL;
    /* A `[...]` bound to List<T>/Queue<T> lowers as a list/queue, not array. */
    const char *expected_type_name = llvm_sequence_expected_type_name(ctx);
    if (ctx != NULL && ctx->has_error)
        return NULL;
    if (expected_type_name != NULL) {
        PgyTypeKind expected_kind = pgy_classify_type(expected_type_name);
        if (expected_kind == PGY_TK_LIST)
            return llvm_emit_seq_list_queue_literal(
                node, ctx, "list", expected_type_name);
        if (expected_kind == PGY_TK_QUEUE)
            return llvm_emit_seq_list_queue_literal(
                node, ctx, "queue", expected_type_name);
    }
    char inner_name_buf[256];
    const char *elem_name = NULL;
    LLVMTypeRef elem_type = NULL;
    LLVMValueRef first_value = NULL;

    if (count > 0) {
        if (expected_type_name != NULL
            && pgy_classify_type(expected_type_name) == PGY_TK_ARRAY
            && llvm_constructed_arg_name_copy(expected_type_name, 0,
                   inner_name_buf, sizeof(inner_name_buf))
            && strstr(inner_name_buf, "Unknown") == NULL) {
            elem_name = pgy_arena_strdup(&ctx->scratch, inner_name_buf);
            elem_type = pergyra_type_to_llvm(ctx, elem_name);
            if (ctx->has_error)
                return NULL;
        }
        first_value = llvm_emit_stored_element(
            ast_array_literal_element(node, 0), elem_name, elem_type, ctx);
        if (first_value == NULL)
            return llvm_expression_error(ctx, node,
                "LLVM array literal could not lower element 0");
        elem_type = LLVMTypeOf(first_value);
        /* One-level nested array literal [[..],[..]]: the element is a scalar
         * array struct (PgyArray_Int, ...) which exceeds two eightbytes, so it
         * must cross the runtime boundary by pointer. Build via the ABI-safe
         * raw export path instead of the typed by-value runtime. */
        {
            const char *nested_suffix =
                llvm_scalar_array_elem_suffix(ctx, elem_type);
            if (nested_suffix != NULL)
                return llvm_emit_nested_array_literal_raw(node, ctx, count,
                    elem_name, elem_type, nested_suffix, first_value);
        }
        const char *suffix = llvm_type_to_suffix(ctx, elem_type);
        if (suffix != NULL && strcmp(suffix, "Unknown") != 0) {
            inner_name = suffix;
        } else if (expected_type_name != NULL
                   && pgy_classify_type(expected_type_name) == PGY_TK_ARRAY
                   && llvm_constructed_arg_name_copy(expected_type_name, 0,
                          inner_name_buf, sizeof(inner_name_buf))) {
            /* A class/nominal element (P(5), ...) has no scalar suffix. The
             * element is a struct value that crosses the runtime boundary by
             * pointer, exactly like a nested scalar array, so build the array
             * via the same ABI-safe raw-export path. This mirrors how
             * ArrayPush of a class element already routes through the nominal
             * raw-export runtime. The element class name comes from the
             * binding's declared Array<ClassName> context. */
            return llvm_emit_nested_array_literal_raw(node, ctx, count,
                elem_name, elem_type, inner_name_buf, first_value);
        }
    } else if (expected_type_name != NULL
               && pgy_classify_type(expected_type_name)
                    == PGY_TK_ARRAY) {
        if (llvm_constructed_arg_name_copy(expected_type_name, 0,
                inner_name_buf, sizeof(inner_name_buf))) {
            inner_name = inner_name_buf;
        }
    }

    if (inner_name == NULL || inner_name[0] == '\0'
        || strcmp(inner_name, "Unknown") == 0) {
        llvm_expr_set_missing_type_error(ctx, node,
            "array literal expression");
        return NULL;
    }

    LLVMTypeRef array_type = llvm_array_struct_type(ctx, inner_name);
    if (ctx->has_error || array_type == NULL)
        return llvm_expression_error(ctx, node,
            "LLVM array literal could not lower Array<T> type");

    LLVMValueRef tmp = llvm_create_entry_alloca(ctx, array_type,
        llvm_tmp_name(ctx));
    if (tmp == NULL)
        return llvm_expression_error(ctx, node,
            "LLVM array literal could not allocate array temporary");

    bool constant_int = count > 0 && strcmp(inner_name, "Int") == 0;
    for (size_t i = 0; constant_int && i < count; i++) {
        ASTNode *element = ast_array_literal_element(node, i);
        constant_int = element != NULL && element->type == AST_NUMBER
            && !ast_number_is_float(element) && !ast_number_is_long(element);
    }
    if (constant_int) {
        if (count > UINT_MAX || count > SIZE_MAX / sizeof(LLVMValueRef)
            || count > SIZE_MAX / 4)
            return llvm_expression_error(ctx, node,
                "LLVM constant array exceeds backend size limits");
        LLVMFuncEntry *new_fn = llvm_lookup_function(ctx,
            "pgy_array_new_raw_export");
        LLVMValueRef *values = pgy_arena_calloc(&ctx->scratch,
            count * sizeof(*values));
        if (new_fn == NULL || values == NULL)
            return llvm_expression_error(ctx, node,
                "LLVM constant array requires its allocation runtime and values");
        for (size_t i = 0; i < count; i++) {
            values[i] = i == 0 ? first_value
                : llvm_emit_expression(ast_array_literal_element(node, i), ctx);
            if (values[i] == NULL || !LLVMIsAConstantInt(values[i])
                || LLVMTypeOf(values[i]) != ctx->type_i32)
                return llvm_expression_error(ctx, node,
                    "LLVM Int array constant does not match its admitted type");
        }
        LLVMValueRef initial = LLVMConstArray(ctx->type_i32, values,
            (unsigned)count);
        LLVMValueRef source = LLVMAddGlobal(ctx->module, LLVMTypeOf(initial),
            llvm_tmp_name(ctx));
        LLVMSetInitializer(source, initial);
        LLVMSetGlobalConstant(source, true);
        LLVMSetLinkage(source, LLVMPrivateLinkage);
        LLVMSetUnnamedAddress(source, LLVMGlobalUnnamedAddr);
        LLVMSetAlignment(source, 4);
        LLVMValueRef args[] = {
            LLVMBuildBitCast(ctx->builder, tmp, ctx->type_i8ptr,
                llvm_tmp_name(ctx)),
            LLVMConstInt(ctx->type_i64, count, false),
            LLVMConstInt(ctx->type_i64, 4, false)
        };
        /* The raw constructor uses the same Array storage allocator while
         * avoiding a host C aggregate-return ABI at this call boundary. */
        LLVMBuildCall2(ctx->builder, new_fn->fn_type, new_fn->fn, args, 3, "");
        LLVMValueRef data_slot = LLVMBuildStructGEP2(ctx->builder,
            array_type, tmp, 0, llvm_tmp_name(ctx));
        LLVMValueRef data = LLVMBuildLoad2(ctx->builder, ctx->type_i8ptr,
            data_slot, llvm_tmp_name(ctx));
        LLVMBuildMemCpy(ctx->builder, data, 4, source, 4,
            LLVMConstInt(ctx->type_i64, (uint64_t)count * 4, false));
        LLVMValueRef length_slot = LLVMBuildStructGEP2(ctx->builder,
            array_type, tmp, 1, llvm_tmp_name(ctx));
        LLVMBuildStore(ctx->builder,
            LLVMConstInt(ctx->type_i64, count, false), length_slot);
        return LLVMBuildLoad2(ctx->builder, array_type, tmp, llvm_tmp_name(ctx));
    }

    char push_fn_name[64];
    if (!llvm_expr_runtime_name(ctx, node, push_fn_name,
            sizeof(push_fn_name), "pgy_array_push_", inner_name))
        return NULL;
    LLVMFuncEntry *push_fn = llvm_lookup_function(ctx, push_fn_name);
    if (push_fn == NULL && count > 0) {
        llvm_required_runtime_function(ctx, node,
            "array literal expression", "ArrayPush", push_fn_name);
        return NULL;
    }

    LLVMBuildStore(ctx->builder, LLVMConstNull(array_type), tmp);
    for (size_t i = 0; i < count; i++) {
        LLVMValueRef elem = i == 0 ? first_value
            : llvm_emit_stored_element(ast_array_literal_element(node, i),
                  elem_name, elem_type, ctx);
        if (elem == NULL) {
            if (ctx != NULL && !ctx->has_error) {
                llvm_set_error_at_with_hints(ctx, node,
                    PGY_CODE_LLVM_TYPE_UNSUPPORTED,
                    PGY_CAUSE_LLVM_TYPE_UNSUPPORTED,
                    PGY_FIX_INSPECT_MIR_INVENTORY,
                    "LLVM array literal could not lower element %zu",
                    i);
            }
            return NULL;
        }
        LLVMValueRef args[] = { tmp, elem };
        LLVMBuildCall2(ctx->builder, push_fn->fn_type, push_fn->fn, args, 2, "");
    }
    return LLVMBuildLoad2(ctx->builder, array_type, tmp, llvm_tmp_name(ctx));
}

static bool
llvm_map_literal_emit_entry(LLVMGenCtx *ctx, ASTNode *node, size_t i,
                            LLVMValueRef map_alloca, const char *key_name,
                            const char *value_name, LLVMTypeRef value_ty)
{
    LLVMValueRef key = llvm_emit_expression(ast_map_literal_key(node, i), ctx);
    LLVMValueRef value = llvm_emit_stored_element(
        ast_map_literal_value(node, i), value_name, value_ty, ctx);
    LLVMFuncEntry *fn;
    LLVMValueRef vtmp;

    if (key == NULL || value == NULL) {
        llvm_expression_error(ctx, node,
            "LLVM map literal could not lower an entry key or value");
        return false;
    }
    value = llvm_mir_coerce_value_for_store(ctx, value, value_ty);
    if (LLVMTypeOf(value) != value_ty) {
        llvm_expression_error(ctx, node,
            "LLVM map literal value does not match HashMap<K, V> value type");
        return false;
    }
    if (value_name != NULL && strcmp(value_name, "String") == 0) {
        fn = llvm_required_hashmap_raw_string_value_export(ctx, node,
            "map literal", "set", key_name);
        if (fn == NULL)
            return false;
        LLVMValueRef args[] = {
            LLVMBuildBitCast(ctx->builder, map_alloca, ctx->type_i8ptr,
                llvm_tmp_name(ctx)),
            key, value
        };
        LLVMBuildCall2(ctx->builder, fn->fn_type, fn->fn, args, 3, "");
        return true;
    }
    vtmp = llvm_create_entry_alloca(ctx, value_ty, llvm_tmp_name(ctx));
    if (vtmp == NULL) {
        llvm_expression_error(ctx, node,
            "LLVM map literal could not allocate value temporary");
        return false;
    }
    LLVMBuildStore(ctx->builder, value, vtmp);
    fn = llvm_required_hashmap_raw_export(ctx, node, "map literal", "set",
        key_name);
    if (fn == NULL)
        return false;
    LLVMValueRef args[] = {
        LLVMBuildBitCast(ctx->builder, map_alloca, ctx->type_i8ptr,
            llvm_tmp_name(ctx)),
        key,
        LLVMBuildBitCast(ctx->builder, vtmp, ctx->type_i8ptr,
            llvm_tmp_name(ctx)),
        llvm_sizeof_type_i64(ctx, value_ty)
    };
    LLVMBuildCall2(ctx->builder, fn->fn_type, fn->fn, args, 4, "");
    return true;
}

LLVMValueRef
llvm_emit_map_literal_expr(ASTNode *node, LLVMGenCtx *ctx)
{
    size_t count = ast_map_literal_count(node);
    const char *map_type = ctx->expected_type_name;
    char key_buf[128];
    char value_buf[128];
    LLVMTypeRef map_ty;
    LLVMTypeRef value_ty;
    LLVMValueRef tmp;
    LLVMFuncEntry *new_fn;
    PgyHashMapKeyStorageKind key_storage_kind;

    if (map_type == NULL || pgy_classify_type(map_type) != PGY_TK_HASHMAP
        || !llvm_constructed_arg_name_copy(map_type, 0, key_buf, sizeof(key_buf))
        || !llvm_constructed_arg_name_copy(map_type, 1, value_buf,
                sizeof(value_buf))) {
        llvm_expr_set_missing_type_error(ctx, node, "map literal expression");
        return NULL;
    }
    map_ty = llvm_hashmap_struct_type(ctx, value_buf);
    value_ty = pergyra_type_to_llvm(ctx, value_buf);
    if (ctx->has_error || map_ty == NULL || value_ty == NULL)
        return llvm_expression_error(ctx, node,
            "LLVM map literal could not lower HashMap<K, V> type");
    key_storage_kind = pgy_hashmap_key_storage_kind_from_name(key_buf);
    if (key_storage_kind == PGY_HASHMAP_KEY_STORAGE_INVALID)
        return llvm_expression_error(ctx, node,
            "LLVM map literal has no physical key storage kind");
    tmp = llvm_create_entry_alloca(ctx, map_ty, llvm_tmp_name(ctx));
    if (tmp == NULL)
        return llvm_expression_error(ctx, node,
            "LLVM map literal could not allocate map temporary");
    new_fn = llvm_lookup_function(ctx, "pgy_map_new_raw_export");
    if (new_fn == NULL)
        return llvm_expression_error(ctx, node,
            "LLVM map literal requires registered runtime function 'pgy_map_new_raw_export'");
    {
        LLVMValueRef args[] = {
            LLVMBuildBitCast(ctx->builder, tmp, ctx->type_i8ptr,
                llvm_tmp_name(ctx)),
            llvm_sizeof_type_i64(ctx, value_ty),
            LLVMConstInt(ctx->type_i32, (unsigned)key_storage_kind, 0)
        };
        LLVMBuildCall2(ctx->builder, new_fn->fn_type, new_fn->fn, args, 3, "");
    }
    for (size_t i = 0; i < count; i++) {
        if (!llvm_map_literal_emit_entry(ctx, node, i, tmp, key_buf,
                value_buf, value_ty))
            return NULL;
    }
    return LLVMBuildLoad2(ctx->builder, map_ty, tmp, llvm_tmp_name(ctx));
}

LLVMValueRef
llvm_emit_set_literal_expr(ASTNode *node, LLVMGenCtx *ctx)
{
    size_t count = ast_set_literal_count(node);
    const char *set_type = ctx->expected_type_name;
    char elem_buf[128];
    LLVMTypeRef set_ty;
    LLVMTypeRef elem_ty;
    LLVMValueRef tmp;
    LLVMFuncEntry *new_fn;
    bool is_string;

    if (set_type == NULL || pgy_classify_type(set_type) != PGY_TK_SET
        || !llvm_constructed_arg_name_copy(set_type, 0, elem_buf,
                sizeof(elem_buf))) {
        llvm_expr_set_missing_type_error(ctx, node, "set literal expression");
        return NULL;
    }
    set_ty = llvm_set_struct_type(ctx, elem_buf);
    elem_ty = pergyra_type_to_llvm(ctx, elem_buf);
    if (ctx->has_error || set_ty == NULL || elem_ty == NULL)
        return llvm_expression_error(ctx, node,
            "LLVM set literal could not lower Set<T> type");
    tmp = llvm_create_entry_alloca(ctx, set_ty, llvm_tmp_name(ctx));
    if (tmp == NULL)
        return llvm_expression_error(ctx, node,
            "LLVM set literal could not allocate set temporary");
    LLVMBuildStore(ctx->builder, LLVMConstNull(set_ty), tmp);
    new_fn = llvm_lookup_function(ctx, "pgy_set_new_raw_export");
    if (new_fn == NULL)
        return llvm_expression_error(ctx, node,
            "LLVM set literal requires registered runtime function 'pgy_set_new_raw_export'");
    {
        LLVMValueRef args[] = {
            LLVMBuildBitCast(ctx->builder, tmp, ctx->type_i8ptr,
                llvm_tmp_name(ctx)),
            llvm_sizeof_type_i64(ctx, elem_ty)
        };
        LLVMBuildCall2(ctx->builder, new_fn->fn_type, new_fn->fn, args, 2, "");
    }
    is_string = strcmp(elem_buf, "String") == 0;
    for (size_t i = 0; i < count; i++) {
        LLVMValueRef value = llvm_emit_expression(
            ast_set_literal_element(node, i), ctx);
        if (value == NULL)
            return llvm_expression_error(ctx, node,
                "LLVM set literal could not lower an element");
        value = llvm_mir_coerce_value_for_store(ctx, value, elem_ty);
        if (LLVMTypeOf(value) != elem_ty)
            return llvm_expression_error(ctx, node,
                "LLVM set literal element does not match Set<T> element type");
        if (is_string) {
            LLVMFuncEntry *add_fn = llvm_lookup_function(ctx,
                "pgy_set_add_string_raw_export");
            LLVMValueRef args[2];
            if (add_fn == NULL)
                return llvm_expression_error(ctx, node,
                    "LLVM set literal requires 'pgy_set_add_string_raw_export'");
            args[0] = LLVMBuildBitCast(ctx->builder, tmp, ctx->type_i8ptr,
                llvm_tmp_name(ctx));
            args[1] = value;
            LLVMBuildCall2(ctx->builder, add_fn->fn_type, add_fn->fn, args, 2, "");
        } else {
            LLVMValueRef etmp = llvm_create_entry_alloca(ctx, elem_ty,
                llvm_tmp_name(ctx));
            LLVMFuncEntry *add_fn;
            LLVMValueRef args[3];
            if (etmp == NULL)
                return llvm_expression_error(ctx, node,
                    "LLVM set literal could not allocate element temporary");
            LLVMBuildStore(ctx->builder, value, etmp);
            add_fn = llvm_lookup_function(ctx, "pgy_set_add_raw_export");
            if (add_fn == NULL)
                return llvm_expression_error(ctx, node,
                    "LLVM set literal requires 'pgy_set_add_raw_export'");
            args[0] = LLVMBuildBitCast(ctx->builder, tmp, ctx->type_i8ptr,
                llvm_tmp_name(ctx));
            args[1] = LLVMBuildBitCast(ctx->builder, etmp, ctx->type_i8ptr,
                llvm_tmp_name(ctx));
            args[2] = llvm_sizeof_type_i64(ctx, elem_ty);
            LLVMBuildCall2(ctx->builder, add_fn->fn_type, add_fn->fn, args, 3, "");
        }
    }
    return LLVMBuildLoad2(ctx->builder, set_ty, tmp, llvm_tmp_name(ctx));
}

LLVMValueRef
llvm_emit_cast_expr(ASTNode *node, LLVMGenCtx *ctx)
{
    const char *target = ast_cast_target_type(node);
    LLVMValueRef v = llvm_emit_expression(ast_cast_operand(node), ctx);
    LLVMTypeRef src;

    if (v == NULL)
        return NULL;
    src = LLVMTypeOf(v);
    if (target != NULL && strcmp(target, "Int") == 0) {
        if (src == ctx->type_f32 || src == ctx->type_f64)
            return llvm_build_checked_fptosi(ctx, v, ctx->type_i32,
                llvm_tmp_name(ctx));
        if (src == ctx->type_i64)
            return LLVMBuildTrunc(ctx->builder, v, ctx->type_i32,
                llvm_tmp_name(ctx));
        return v;
    }
    if (target != NULL && strcmp(target, "Long") == 0) {
        if (src == ctx->type_f32 || src == ctx->type_f64)
            return llvm_build_checked_fptosi(ctx, v, ctx->type_i64,
                llvm_tmp_name(ctx));
        if (src == ctx->type_i32)
            return LLVMBuildSExt(ctx->builder, v, ctx->type_i64,
                llvm_tmp_name(ctx));
        return v;
    }
    if (target != NULL && strcmp(target, "Float") == 0) {
        if (src == ctx->type_i32 || src == ctx->type_i64)
            return LLVMBuildSIToFP(ctx->builder, v, ctx->type_f32,
                llvm_tmp_name(ctx));
        if (src == ctx->type_f64)
            return LLVMBuildFPTrunc(ctx->builder, v, ctx->type_f32,
                llvm_tmp_name(ctx));
        return v;
    }
    return llvm_expression_error(ctx, node,
        "LLVM backend: cast target is not lowered (numeric Int/Long/Float only)");
}

/*
 * Scalar name for an LLVM value's type, matching ast_type_name_canonical_scalar
 * so the `expr is Type` predicate folds to the same boolean as the C backend.
 */
static const char *
llvm_value_canonical_scalar(LLVMGenCtx *ctx, LLVMValueRef value)
{
    LLVMTypeRef type = LLVMTypeOf(value);

    if (type == ctx->type_i32)
        return "Int";
    if (type == ctx->type_i64)
        return "Long";
    if (type == ctx->type_f32 || type == ctx->type_f64)
        return "Float";
    if (type == ctx->type_i1)
        return "Bool";
    return NULL;
}

LLVMValueRef
llvm_emit_type_test_expr(ASTNode *node, LLVMGenCtx *ctx)
{
    const char *target = ast_type_test_target_type(node);
    const char *tgt_canon = ast_type_name_canonical_scalar(target);
    LLVMValueRef v;
    const char *src_canon;
    int result;

    if (tgt_canon == NULL)
        return llvm_expression_error(ctx, node,
            "LLVM backend: type-test target is not lowered "
            "(Int/Long/Float/Bool only)");
    /* Evaluate the operand so any side effects run before the folded result. */
    v = llvm_emit_expression(ast_type_test_operand(node), ctx);
    if (v == NULL)
        return NULL;
    src_canon = llvm_value_canonical_scalar(ctx, v);
    result = (src_canon != NULL && strcmp(src_canon, tgt_canon) == 0) ? 1 : 0;
    return LLVMConstInt(ctx->type_i1, (unsigned long long)result, 0);
}

#endif /* PGY_LLVM_ENABLED */
