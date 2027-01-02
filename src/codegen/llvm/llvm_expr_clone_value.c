/* LLVM Clone owner: what a Clone copies into new storage, by type. */
#ifdef PGY_LLVM_ENABLED

#include "llvm_expr_clone_value.h"

#include <string.h>

#include "../codegen_hashmap_key_policy.h"
#include "../codegen_type_mapping.h"
#include "llvm_expr_array_calls.h"
#include "llvm_internal_api.h"
#include "llvm_internal_emit_api.h"
#include "llvm_inventory_decl_lookup.h"
#include "llvm_type_projection_internal.h"
#include "../../compiler/mir/mir_decl_headers.h"
#include "../../parser/ast_api.h"
#include "../../semantic/diag_codes.h"

/* No program struct nests deeper; a deeper chain is refused, not cut. */
#define LLVM_CLONE_MAX_DEPTH 16

static LLVMValueRef llvm_clone_value_at(ASTNode *node, LLVMGenCtx *ctx,
    const char *type_name, LLVMValueRef value, int depth, size_t *next);

static LLVMValueRef
llvm_clone_unsupported(ASTNode *node, LLVMGenCtx *ctx, const char *what, const char *type_name)
{
    llvm_set_error_at_with_hints(ctx, node, PGY_CODE_LLVM_TYPE_UNSUPPORTED,
        PGY_CAUSE_LLVM_TYPE_UNSUPPORTED, PGY_FIX_INSPECT_MIR_INVENTORY,
        "LLVM Clone of '%s' %s", type_name != NULL ? type_name : "?", what);
    return NULL;
}

static LLVMValueRef
llvm_clone_string(ASTNode *node, LLVMGenCtx *ctx, LLVMValueRef value, int depth, size_t *next)
{
    /* An aggregate's receipt must not be inherited by one of its fields. */
    LLVMRegionAllocation allocation = depth == 0
        ? llvm_mir_region_allocation_scope(ctx, node, "String Clone")
        : LLVM_REGION_ALLOCATION_HEAP;
    if (allocation == LLVM_REGION_ALLOCATION_INVALID) return NULL;
    if (allocation == LLVM_REGION_ALLOCATION_ACTIVE) {
        LLVMFuncEntry *region = llvm_lookup_function(ctx, "pgy_region_string_concat_export");
        if (region == NULL || LLVMTypeOf(value) != ctx->type_i8ptr)
            return llvm_clone_unsupported(node, ctx,
                "requires its admitted region runtime and String value", "String");
        LLVMValueRef args[] = { ctx->region_alloca, value,
            LLVMBuildGlobalStringPtr(ctx->builder, "", llvm_tmp_name(ctx)) };
        return LLVMBuildCall2(ctx->builder, region->fn_type, region->fn,
            args, 3, llvm_tmp_name(ctx));
    }
    LLVMFuncEntry *concat = llvm_lookup_function(ctx, "StringConcat");
    if (concat == NULL || LLVMTypeOf(value) != ctx->type_i8ptr)
        return llvm_clone_unsupported(node, ctx, "requires runtime function 'StringConcat'", "String");
    LLVMValueRef args[] = { value,
        LLVMBuildGlobalStringPtr(ctx->builder, "", llvm_tmp_name(ctx)) };
    LLVMValueRef copy = LLVMBuildCall2(ctx->builder, concat->fn_type, concat->fn, args, 2, llvm_tmp_name(ctx));
    if (next) {
        if (!ctx->local_strings || *next >= ctx->current_mir_routine->local_string_count)
            return llvm_clone_unsupported(node, ctx, "exceeds MIR String retirement plan", "String");
        LLVMBuildStore(ctx->builder, copy, ctx->local_strings[(*next)++]);
    }
    return copy;
}

/* An Option {i32 tag, T value} is copied with its payload when its tag is
 * Some (0); None stays None. */
static LLVMValueRef
llvm_clone_option(ASTNode *node, LLVMGenCtx *ctx, const char *type_name,
                  LLVMValueRef value, int depth, size_t *next)
{
    char inner[256];
    LLVMTypeRef option_type = LLVMTypeOf(value);
    if (!slot_inner_type_name_copy(type_name, inner, sizeof(inner)) || inner[0] == '\0' ||
        LLVMGetTypeKind(option_type) != LLVMStructTypeKind ||
        LLVMCountStructElementTypes(option_type) != 2)
        return llvm_clone_unsupported(node, ctx, "requires a concrete {tag, value} Option layout", type_name);
    LLVMBasicBlockRef entry = LLVMGetInsertBlock(ctx->builder);
    LLVMValueRef function = LLVMGetBasicBlockParent(entry);
    LLVMValueRef tag = LLVMBuildExtractValue(ctx->builder, value, 0, llvm_tmp_name(ctx));
    LLVMValueRef some = LLVMBuildICmp(ctx->builder, LLVMIntEQ, tag,
        LLVMConstInt(LLVMTypeOf(tag), 0, 0), llvm_tmp_name(ctx));
    LLVMBasicBlockRef copy_block = LLVMAppendBasicBlockInContext(ctx->context, function, "clone.some");
    LLVMBasicBlockRef done_block = LLVMAppendBasicBlockInContext(ctx->context, function, "clone.done");
    LLVMBuildCondBr(ctx->builder, some, copy_block, done_block);
    LLVMPositionBuilderAtEnd(ctx->builder, copy_block);
    LLVMValueRef payload = LLVMBuildExtractValue(ctx->builder, value, 1, llvm_tmp_name(ctx));
    LLVMValueRef copy = llvm_clone_value_at(node, ctx, inner, payload, depth + 1, next);
    if (copy == NULL)
        return NULL;
    LLVMValueRef copied = LLVMBuildInsertValue(ctx->builder, value, copy, 1, llvm_tmp_name(ctx));
    LLVMBasicBlockRef copy_end = LLVMGetInsertBlock(ctx->builder);
    LLVMBuildBr(ctx->builder, done_block);
    LLVMPositionBuilderAtEnd(ctx->builder, done_block);
    LLVMValueRef result = LLVMBuildPhi(ctx->builder, option_type, llvm_tmp_name(ctx));
    LLVMValueRef incoming[] = { value, copied };
    LLVMBasicBlockRef blocks[] = { entry, copy_end };
    LLVMAddIncoming(result, incoming, blocks, 2);
    return result;
}

/* An Array with no runtime clone kernel is copied element by element: the
 * number of Strings in it is not known here, so no slot tracks them. */
static LLVMValueRef
llvm_clone_element_array(ASTNode *node, LLVMGenCtx *ctx, const char *type_name,
                         LLVMValueRef value, int depth)
{
    char element[256];
    LLVMTypeRef array_type = LLVMTypeOf(value);
    LLVMFuncEntry *create = llvm_lookup_function(ctx, "pgy_array_new_raw_export");
    LLVMFuncEntry *push = llvm_lookup_function(ctx, "pgy_array_push_raw_export");
    LLVMTypeRef element_type = slot_inner_type_name_copy(type_name, element, sizeof(element))
        && element[0] != '\0' ? pergyra_type_to_llvm(ctx, element) : NULL;
    if (element_type == NULL || create == NULL || push == NULL ||
        LLVMGetTypeKind(array_type) != LLVMStructTypeKind || LLVMCountStructElementTypes(array_type) != 4)
        return llvm_clone_unsupported(node, ctx, "requires its element type and the raw Array runtime", type_name);
    LLVMValueRef target = llvm_create_entry_alloca(ctx, array_type, "array.copy.addr");
    LLVMValueRef slot = llvm_create_entry_alloca(ctx, element_type, "array.copy.element");
    LLVMValueRef size = llvm_sizeof_type_i64(ctx, element_type);
    LLVMValueRef data = LLVMBuildBitCast(ctx->builder,
        LLVMBuildExtractValue(ctx->builder, value, 0, llvm_tmp_name(ctx)),
        LLVMPointerType(element_type, 0), llvm_tmp_name(ctx));
    LLVMValueRef length = LLVMBuildExtractValue(ctx->builder, value, 1, llvm_tmp_name(ctx));
    LLVMValueRef raw = LLVMBuildBitCast(ctx->builder, target, ctx->type_i8ptr, llvm_tmp_name(ctx));
    LLVMValueRef create_args[] = { raw, length, size };
    LLVMBuildCall2(ctx->builder, create->fn_type, create->fn, create_args, 3, "");
    LLVMBasicBlockRef entry = LLVMGetInsertBlock(ctx->builder);
    LLVMValueRef function = LLVMGetBasicBlockParent(entry);
    LLVMBasicBlockRef test_block = LLVMAppendBasicBlockInContext(ctx->context, function, "clone.test");
    LLVMBasicBlockRef copy_block = LLVMAppendBasicBlockInContext(ctx->context, function, "clone.element");
    LLVMBasicBlockRef done_block = LLVMAppendBasicBlockInContext(ctx->context, function, "clone.copied");
    LLVMBuildBr(ctx->builder, test_block);
    LLVMPositionBuilderAtEnd(ctx->builder, test_block);
    LLVMValueRef index = LLVMBuildPhi(ctx->builder, LLVMTypeOf(length), llvm_tmp_name(ctx));
    LLVMBuildCondBr(ctx->builder, LLVMBuildICmp(ctx->builder, LLVMIntULT, index, length, llvm_tmp_name(ctx)),
        copy_block, done_block);
    LLVMPositionBuilderAtEnd(ctx->builder, copy_block);
    LLVMValueRef place = LLVMBuildGEP2(ctx->builder, element_type, data, &index, 1, llvm_tmp_name(ctx));
    LLVMValueRef copy = llvm_clone_value_at(node, ctx, element,
        LLVMBuildLoad2(ctx->builder, element_type, place, llvm_tmp_name(ctx)), depth + 1, NULL);
    if (copy == NULL)
        return NULL;
    LLVMBuildStore(ctx->builder, copy, slot);
    LLVMValueRef push_args[] = { raw,
        LLVMBuildBitCast(ctx->builder, slot, ctx->type_i8ptr, llvm_tmp_name(ctx)), size };
    LLVMBuildCall2(ctx->builder, push->fn_type, push->fn, push_args, 3, "");
    LLVMValueRef next = LLVMBuildAdd(ctx->builder, index, LLVMConstInt(LLVMTypeOf(length), 1, 0), llvm_tmp_name(ctx));
    LLVMValueRef incoming[] = { LLVMConstInt(LLVMTypeOf(length), 0, 0), next };
    LLVMBasicBlockRef blocks[] = { entry, LLVMGetInsertBlock(ctx->builder) };
    LLVMAddIncoming(index, incoming, blocks, 2);
    LLVMBuildBr(ctx->builder, test_block);
    LLVMPositionBuilderAtEnd(ctx->builder, done_block);
    return LLVMBuildLoad2(ctx->builder, array_type, target, llvm_tmp_name(ctx));
}

/* A HashMap with a String, Int, Long or Bool key and a String or scalar
 * value is copied slot by slot into new storage (pgy_map_clone_raw_export);
 * any other map is copied by value, and the checker keeps that Clone
 * dependent on its argument. */
static LLVMValueRef
llvm_clone_map(ASTNode *node, LLVMGenCtx *ctx, const char *type_name, LLVMValueRef value)
{
    char key[128], element[128];
    copy_constructed_arg_name_at(type_name, 0, key, sizeof(key));
    copy_constructed_arg_name_at(type_name, 1, element, sizeof(element));
    bool string_values = strcmp(element, "String") == 0;
    if (pgy_hashmap_key_kind_from_name(key) == PGY_HASHMAP_KEY_UNKNOWN ||
        !(string_values || pgy_hashmap_value_copies_by_bytes(element)))
        return value;
    LLVMTypeRef element_type = pergyra_type_to_llvm(ctx, element);
    LLVMFuncEntry *clone = llvm_lookup_function(ctx, "pgy_map_clone_raw_export");
    if (element_type == NULL || clone == NULL)
        return llvm_clone_unsupported(node, ctx, "requires runtime function 'pgy_map_clone_raw_export'", type_name);
    LLVMTypeRef map_type = LLVMTypeOf(value);
    LLVMValueRef source = llvm_create_entry_alloca(ctx, map_type, llvm_tmp_name(ctx));
    LLVMValueRef target = llvm_create_entry_alloca(ctx, map_type, llvm_tmp_name(ctx));
    if (source == NULL || target == NULL)
        return llvm_clone_unsupported(node, ctx, "could not allocate its map temporaries", type_name);
    LLVMBuildStore(ctx->builder, value, source);
    LLVMValueRef args[] = {
        LLVMBuildBitCast(ctx->builder, target, ctx->type_i8ptr, llvm_tmp_name(ctx)),
        LLVMBuildBitCast(ctx->builder, source, ctx->type_i8ptr, llvm_tmp_name(ctx)),
        llvm_sizeof_type_i64(ctx, element_type),
        LLVMConstInt(ctx->type_i32, string_values ? 1 : 0, 0)
    };
    LLVMBuildCall2(ctx->builder, clone->fn_type, clone->fn, args, 4, "");
    return LLVMBuildLoad2(ctx->builder, map_type, target, llvm_tmp_name(ctx));
}

/* A struct or class declared under this name is copied field by field (a
 * generic instance is not, and is copied by value). A subject slot
 * keeps its identity and is copied by value. */
static LLVMValueRef
llvm_clone_struct(ASTNode *node, LLVMGenCtx *ctx, const char *type_name,
                  LLVMClassTypeEntry *entry, LLVMValueRef value, int depth, size_t *next)
{
    if (LLVMTypeOf(value) != entry->struct_type)
        return llvm_clone_unsupported(node, ctx, "is not its registered struct value", type_name);
    for (int ordinal = 0; ordinal < llvm_class_field_count(entry); ordinal++) {
        const char *field = llvm_class_field_name_at(entry, ordinal);
        int index = llvm_class_field_struct_index_at(entry, ordinal);
        const MIRDeclField *row = field != NULL ? llvm_find_decl_field_in_context(ctx, type_name, field) : NULL;
        const char *field_type = row != NULL ? llvm_mir_decl_field_type_name(row) : NULL;
        if (field_type == NULL || index < 0)
            return llvm_clone_unsupported(node, ctx, "has a field with no declaration type name", type_name);
        LLVMValueRef part = LLVMBuildExtractValue(ctx->builder, value, (unsigned)index, llvm_tmp_name(ctx));
        LLVMValueRef copy = llvm_clone_value_at(node, ctx, field_type, part, depth + 1, next);
        if (copy == NULL)
            return NULL;
        if (copy != part)
            value = LLVMBuildInsertValue(ctx->builder, value, copy, (unsigned)index, llvm_tmp_name(ctx));
    }
    return value;
}

LLVMValueRef
llvm_case_place(LLVMGenCtx *ctx, LLVMBuilderRef builder, const char *type_name, LLVMValueRef value,
                const MIRStorageCase *of, size_t tag, size_t i)
{
    LLVMTypeRef type = pergyra_type_to_llvm(ctx, type_name);
    LLVMClassTypeEntry *entry = of->variant != NULL ? llvm_lookup_class(ctx, type_name) : NULL;
    int field = of->variant == NULL ? 1 + (int)tag : entry != NULL ? llvm_class_field_index(entry, of->name) : 0;
    if (type == NULL || LLVMGetTypeKind(type) != LLVMStructTypeKind || field <= 0 ||
        (unsigned)field >= LLVMCountStructElementTypes(type)) return NULL;
    LLVMValueRef place = LLVMBuildStructGEP2(builder, type, value, (unsigned)field, "case.place");
    LLVMTypeRef payload = LLVMStructGetTypeAtIndex(type, (unsigned)field);
    if (of->variant == NULL) return place;
    return LLVMGetTypeKind(payload) == LLVMStructTypeKind && i < LLVMCountStructElementTypes(payload)
        ? LLVMBuildStructGEP2(builder, payload, place, (unsigned)i, "part.place") : NULL;
}

LLVMBasicBlockRef
llvm_case_enter(LLVMGenCtx *ctx, LLVMBuilderRef builder, LLVMValueRef tag, size_t index)
{
    LLVMValueRef function = LLVMGetBasicBlockParent(LLVMGetInsertBlock(builder));
    LLVMBasicBlockRef held = LLVMAppendBasicBlockInContext(ctx->context, function, "case.held");
    LLVMBasicBlockRef next = LLVMAppendBasicBlockInContext(ctx->context, function, "case.next");
    LLVMBuildCondBr(builder, LLVMBuildICmp(builder, LLVMIntEQ, tag,
        LLVMConstInt(LLVMTypeOf(tag), index, 0), "case.test"), held, next);
    LLVMPositionBuilderAtEnd(builder, held);
    return next;
}

/* A Result or an enum is copied with what it holds under its tag. */
static LLVMValueRef
llvm_clone_cases(ASTNode *node, LLVMGenCtx *ctx, const char *type_name, LLVMValueRef value, int depth)
{
    LLVMBuilderRef builder = ctx->builder;
    LLVMTypeRef type = LLVMTypeOf(value);
    MIRStorageCase of;
    size_t parts = 0;
    for (size_t c = 0; mir_storage_case(ctx->mir, type_name, c, &of); c++) parts += of.count;
    if (parts == 0) return value;
    if (type != pergyra_type_to_llvm(ctx, type_name) || LLVMGetTypeKind(type) != LLVMStructTypeKind)
        return llvm_clone_unsupported(node, ctx, "is not a tagged value of its type", type_name);
    LLVMValueRef copied = llvm_create_entry_alloca(ctx, type, "case.copy");
    LLVMBuildStore(builder, value, copied);
    LLVMValueRef tag = LLVMBuildExtractValue(builder, value, 0, llvm_tmp_name(ctx));
    for (size_t c = 0; mir_storage_case(ctx->mir, type_name, c, &of); c++) {
        bool any = false;
        for (size_t i = 0; i < of.count; i++)
            any |= mir_storage_kind(ctx->mir, mir_storage_case_part(&of, i)) != MIR_STORAGE_NONE;
        if (!any) continue;
        LLVMBasicBlockRef next = llvm_case_enter(ctx, builder, tag, c);
        for (size_t i = 0; i < of.count; i++) {
            const char *part = mir_storage_case_part(&of, i);
            if (mir_storage_kind(ctx->mir, part) == MIR_STORAGE_NONE) continue;
            LLVMValueRef place = llvm_case_place(ctx, builder, type_name, copied, &of, c, i);
            if (place == NULL) return llvm_clone_unsupported(node, ctx, "has no place for a part", type_name);
            LLVMValueRef copy = llvm_clone_value_at(node, ctx, part,
                LLVMBuildLoad2(builder, pergyra_type_to_llvm(ctx, part), place, llvm_tmp_name(ctx)), depth + 1, NULL);
            if (copy == NULL) return NULL;
            LLVMBuildStore(builder, copy, place);
        }
        LLVMBuildBr(builder, next);
        LLVMPositionBuilderAtEnd(builder, next);
    }
    return LLVMBuildLoad2(builder, type, copied, llvm_tmp_name(ctx));
}

static LLVMValueRef
llvm_clone_value_at(ASTNode *node, LLVMGenCtx *ctx, const char *type_name,
                    LLVMValueRef value, int depth, size_t *next)
{
    LLVMValueRef clone = NULL;
    if (value == NULL)
        return NULL;
    if (depth > LLVM_CLONE_MAX_DEPTH)
        return llvm_clone_unsupported(node, ctx, "nests too deeply", type_name);
    bool array = type_name != NULL && strncmp(type_name, "Array<", 6) == 0;
    if (array && llvm_array_value_suffix(ctx, value) == NULL)
        return llvm_clone_element_array(node, ctx, type_name, value, depth);
    if (array && llvm_emit_array_clone_value(node, ctx, value, &clone))
        return clone;
    if (type_name == NULL)
        return value;
    if (strcmp(type_name, "String") == 0)
        return llvm_clone_string(node, ctx, value, depth, next);
    if (strncmp(type_name, "Option<", 7) == 0)
        return llvm_clone_option(node, ctx, type_name, value, depth, next);
    if (strncmp(type_name, "HashMap<", 8) == 0)
        return llvm_clone_map(node, ctx, type_name, value);
    ASTNode *decl = llvm_find_decl_in_active_inventory(ctx, AST_CLASS_DECL, type_name);
    LLVMClassTypeEntry *entry = decl != NULL ? llvm_lookup_class(ctx, type_name) : NULL;
    /* A subject is copied field by field only as the Clone argument itself. */
    if (entry != NULL &&
        (ast_class_nominal_kind(decl) == NOMINAL_DECL_STRUCT || ast_class_nominal_kind(decl) == NOMINAL_DECL_CLASS ||
         ast_class_nominal_kind(decl) == NOMINAL_DECL_VESSEL ||
         (ast_class_nominal_kind(decl) == NOMINAL_DECL_SUBJECT && depth == 0)))
        return llvm_clone_struct(node, ctx, type_name, entry, value, depth, next);
    MIRStorageCase of;
    if (ctx->mir != NULL && mir_storage_case(ctx->mir, type_name, 0, &of) && of.record == NULL)
        return llvm_clone_cases(node, ctx, type_name, value, depth);
    return value;
}

LLVMValueRef
llvm_copy_value(ASTNode *node, LLVMGenCtx *ctx, const char *type_name, LLVMValueRef value)
{
    /* A record carried by address is copied from where it lies. */
    LLVMClassTypeEntry *entry = type_name != NULL ? llvm_lookup_class(ctx, type_name) : NULL;
    if (entry != NULL)
        value = llvm_operand_value_for_storage(ctx, node, value, entry->struct_type);
    /* No region receipt describes this copy: it outlives its expression. */
    return llvm_clone_value_at(NULL, ctx, type_name, value, 0, NULL);
}

LLVMValueRef
llvm_emit_clone_value(ASTNode *node, LLVMGenCtx *ctx, const char *type_name, LLVMValueRef value)
{
    /* A parameter carried by address is cloned from the value it points to. */
    LLVMClassTypeEntry *entry = type_name != NULL ? llvm_lookup_class(ctx, type_name) : NULL;
    if (entry != NULL && node != NULL && ast_call_arg_count(node) == 1)
        value = llvm_operand_value_for_storage(ctx, ast_call_argument(node, 0), value, entry->struct_type);
    const MIRInstruction *inst = ctx->current_mir_instruction;
    bool track = inst && inst->expr0 == node && inst->string_clone_count;
    size_t next = track ? inst->string_clone_first : 0;
    LLVMValueRef copy = llvm_clone_value_at(node, ctx, type_name, value, 0, track ? &next : NULL);
    if (copy && track && next - inst->string_clone_first != inst->string_clone_count)
        return llvm_clone_unsupported(node, ctx, "differs from MIR String retirement plan", type_name);
    return copy;
}

#endif /* PGY_LLVM_ENABLED */
