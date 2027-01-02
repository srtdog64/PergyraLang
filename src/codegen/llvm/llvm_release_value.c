/* LLVM release owner: what the release of a value gives back, by type. It
 * walks the parts llvm_expr_clone_value.c copies. */
#ifdef PGY_LLVM_ENABLED

#include "llvm_release_value.h"

#include <stdio.h>
#include <string.h>

#include "llvm_expr_clone_value.h"
#include "llvm_expr_emit_support.h"
#include "llvm_expr_member_lvalue.h"
#include "llvm_internal_api.h"
#include "llvm_internal_emit_api.h"
#include "llvm_inventory_decl_lookup.h"
#include "../codegen_type_mapping.h"
#include "../../compiler/mir/mir_decl_headers.h"
#include "../../compiler/mir/mir_object_storage.h"
#include "../../compiler/mir/mir_storage_type.h"
#include "../../compiler/mir/mir_value_release.h"

static bool
llvm_release_part(LLVMGenCtx *ctx, LLVMBuilderRef builder, const char *type_name, LLVMValueRef place);

/* One internal function for each type with parts, made at first use. It does
 * nothing for a null address. */
typedef struct
{
    LLVMValueRef fn, value;
    LLVMBuilderRef builder;
    LLVMBasicBlockRef done;
} LLVMReleaseFn;

static bool
llvm_release_fn_begin(LLVMGenCtx *ctx, LLVMReleaseFn *made, const char *type_name, LLVMTypeRef storage)
{
    char name[300] = "pgy_drop_value_";
    size_t prefix = strlen(name);
    if (storage == NULL || !sanitize_c_suffix(type_name, name + prefix, sizeof(name) - prefix)) return false;
    *made = (LLVMReleaseFn){.fn = LLVMGetNamedFunction(ctx->module, name)};
    if (made->fn != NULL) return true;
    LLVMTypeRef address = LLVMPointerType(storage, 0);
    LLVMTypeRef type = LLVMFunctionType(LLVMVoidTypeInContext(ctx->context), &address, 1, 0);
    made->fn = LLVMAddFunction(ctx->module, name, type);
    LLVMSetLinkage(made->fn, LLVMInternalLinkage);
    made->value = LLVMGetParam(made->fn, 0);
    made->builder = LLVMCreateBuilderInContext(ctx->context);
    LLVMBasicBlockRef top = LLVMAppendBasicBlockInContext(ctx->context, made->fn, "entry");
    LLVMBasicBlockRef some = LLVMAppendBasicBlockInContext(ctx->context, made->fn, "release");
    made->done = LLVMAppendBasicBlockInContext(ctx->context, made->fn, "done");
    LLVMPositionBuilderAtEnd(made->builder, top);
    LLVMBuildCondBr(made->builder, LLVMBuildIsNull(made->builder, made->value, "none"), made->done, some);
    LLVMPositionBuilderAtEnd(made->builder, some);
    return true;
}

static LLVMValueRef
llvm_release_fn_end(LLVMReleaseFn *made, bool valid)
{
    LLVMBuildBr(made->builder, made->done);
    LLVMPositionBuilderAtEnd(made->builder, made->done);
    LLVMBuildRetVoid(made->builder);
    LLVMDisposeBuilder(made->builder);
    return valid ? made->fn : NULL;
}

/* The elements go first, then the storage they lie in. */
static LLVMValueRef
llvm_release_array_fn(LLVMGenCtx *ctx, const char *type_name, const char *element)
{
    LLVMTypeRef array = pergyra_type_to_llvm(ctx, type_name), part = pergyra_type_to_llvm(ctx, element);
    LLVMFuncEntry *drop = llvm_lookup_function(ctx, "pgy_array_drop_storage_raw_export");
    LLVMReleaseFn made;
    if (array == NULL || part == NULL || drop == NULL || LLVMGetTypeKind(array) != LLVMStructTypeKind ||
        LLVMCountStructElementTypes(array) != 4 || !llvm_release_fn_begin(ctx, &made, type_name, array)) return NULL;
    if (made.builder == NULL) return made.fn;
    LLVMBuilderRef builder = made.builder;
    bool valid = true;
    if (mir_storage_kind(ctx->mir, element) == MIR_STORAGE_OWNED) {
        LLVMValueRef data = LLVMBuildLoad2(builder, LLVMPointerType(part, 0),
            LLVMBuildStructGEP2(builder, array, made.value, 0, "data.place"), "data");
        LLVMValueRef length = LLVMBuildLoad2(builder, ctx->type_i64,
            LLVMBuildStructGEP2(builder, array, made.value, 1, "length.place"), "length");
        LLVMBasicBlockRef before = LLVMGetInsertBlock(builder);
        LLVMBasicBlockRef test = LLVMAppendBasicBlockInContext(ctx->context, made.fn, "test");
        LLVMBasicBlockRef each = LLVMAppendBasicBlockInContext(ctx->context, made.fn, "element");
        LLVMBasicBlockRef rest = LLVMAppendBasicBlockInContext(ctx->context, made.fn, "storage");
        LLVMBuildBr(builder, test);
        LLVMPositionBuilderAtEnd(builder, test);
        LLVMValueRef at = LLVMBuildPhi(builder, ctx->type_i64, "at");
        LLVMBuildCondBr(builder, LLVMBuildICmp(builder, LLVMIntULT, at, length, "more"), each, rest);
        LLVMPositionBuilderAtEnd(builder, each);
        valid = llvm_release_part(ctx, builder, element, LLVMBuildGEP2(builder, part, data, &at, 1, "part"));
        LLVMValueRef steps[] = {LLVMConstInt(ctx->type_i64, 0, 0),
            LLVMBuildAdd(builder, at, LLVMConstInt(ctx->type_i64, 1, 0), "next")};
        LLVMBasicBlockRef from[] = {before, LLVMGetInsertBlock(builder)};
        LLVMAddIncoming(at, steps, from, 2);
        LLVMBuildBr(builder, test);
        LLVMPositionBuilderAtEnd(builder, rest);
    }
    LLVMValueRef args[] = {made.value, llvm_sizeof_type_i64(ctx, part)};
    LLVMBuildCall2(builder, drop->fn_type, drop->fn, args, 2, "");
    return llvm_release_fn_end(&made, valid);
}

static LLVMValueRef
llvm_release_record_fn(LLVMGenCtx *ctx, const char *type_name)
{
    const MIRDeclHeader *decl = mir_storage_record(ctx->mir, type_name);
    bool object = decl == NULL && (decl = mir_object_declaration(ctx->mir, type_name)) != NULL;
    LLVMClassTypeEntry *entry = decl != NULL ? llvm_lookup_class(ctx, type_name) : NULL;
    LLVMReleaseFn made;
    if (entry == NULL || !llvm_release_fn_begin(ctx, &made, type_name, entry->struct_type)) return NULL;
    if (made.builder == NULL) return made.fn;
    LLVMBuilderRef builder = made.builder;
    LLVMValueRef value = made.value;
    bool valid = true;
    for (int i = 0; valid && i < llvm_class_field_count(entry); i++) {
        const MIRDeclField *field = llvm_find_decl_field_in_context(ctx, type_name, llvm_class_field_name_at(entry, i));
        const char *part = field != NULL ? mir_decl_field_type_name(field) : NULL;
        int index = llvm_class_field_struct_index_at(entry, i);
        MIRStorageKind kind = mir_storage_kind(ctx->mir, part);
        if (object && (field == NULL || !mir_object_part_releases(ctx->mir, decl, field))) continue;
        valid = (object || kind != MIR_STORAGE_OPEN) && index >= 0;
        if ((object || kind == MIR_STORAGE_OWNED) && valid)
            valid = llvm_release_part(ctx, builder, part,
                LLVMBuildStructGEP2(builder, entry->struct_type, value, (unsigned)index, "part"));
    }
    return llvm_release_fn_end(&made, valid);
}

/* What lies under the tag the value has. */
static LLVMValueRef
llvm_release_cases_fn(LLVMGenCtx *ctx, const char *type_name)
{
    LLVMTypeRef type = pergyra_type_to_llvm(ctx, type_name);
    LLVMReleaseFn made;
    MIRStorageCase of;
    if (type == NULL || LLVMGetTypeKind(type) != LLVMStructTypeKind ||
        !llvm_release_fn_begin(ctx, &made, type_name, type)) return NULL;
    if (made.builder == NULL) return made.fn;
    LLVMValueRef tag = LLVMBuildLoad2(made.builder, ctx->type_i32,
        LLVMBuildStructGEP2(made.builder, type, made.value, 0, "tag.place"), "tag");
    bool valid = true;
    for (size_t c = 0; valid && mir_storage_case(ctx->mir, type_name, c, &of); c++)
        for (size_t i = 0; valid && i < of.count; i++) {
            const char *part = mir_storage_case_part(&of, i);
            if (mir_storage_kind(ctx->mir, part) != MIR_STORAGE_OWNED) continue;
            LLVMBasicBlockRef next = llvm_case_enter(ctx, made.builder, tag, c);
            LLVMValueRef place = llvm_case_place(ctx, made.builder, type_name, made.value, &of, c, i);
            valid = place != NULL && llvm_release_part(ctx, made.builder, part, place);
            LLVMBuildBr(made.builder, next);
            LLVMPositionBuilderAtEnd(made.builder, next);
        }
    return llvm_release_fn_end(&made, valid);
}

static bool
llvm_release_part(LLVMGenCtx *ctx, LLVMBuilderRef builder, const char *type_name, LLVMValueRef place)
{
    const MIRResourceRuntimeRow *row = mir_storage_release_row(type_name);
    if (row == NULL) {
        const char *element = mir_storage_element(ctx->mir, type_name);
        MIRStorageCase of;
        bool tagged = element == NULL && mir_storage_case(ctx->mir, type_name, 0, &of) && of.record == NULL;
        LLVMValueRef fn = element != NULL ? llvm_release_array_fn(ctx, type_name, element)
            : tagged ? llvm_release_cases_fn(ctx, type_name) : llvm_release_record_fn(ctx, type_name);
        if (fn == NULL) return false;
        LLVMBuildCall2(builder, LLVMGlobalGetValueType(fn), fn, &place, 1, "");
        return true;
    }
    bool text = strcmp(row->call_shape, "text_ptr_to_void") == 0;
    LLVMFuncEntry *fn = llvm_lookup_function(ctx, text ? "free" : row->runtime_fn);
    if (fn == NULL || fn->fn == NULL) return false;
    LLVMValueRef argument = text ? LLVMBuildLoad2(builder, ctx->type_i8ptr, place, "text") : place;
    LLVMBuildCall2(builder, fn->fn_type, fn->fn, &argument, 1, "");
    return true;
}

bool
llvm_release_value(LLVMGenCtx *ctx, const char *type_name, LLVMValueRef storage)
{
    return type_name != NULL && storage != NULL &&
        llvm_release_part(ctx, ctx->builder, type_name, storage);
}

bool
llvm_copy_value_elements(LLVMGenCtx *ctx, const MIRRoutine *routine, size_t block)
{
    for (size_t i = 0; i < routine->value_element_count; i++) {
        const MIRValueElement *element = &routine->value_elements[i];
        LLVMVarEntry at;
        if (element->body != block) continue;
        if (ctx->value_elements == NULL || !llvm_scope_lookup_snapshot(ctx, element->name, &at) || at.alloca == NULL) {
            llvm_set_mir_inventory_missing(ctx, "Missing element for the release plan to copy");
            return false;
        }
        LLVMValueRef copy = llvm_copy_value(routine->ast, ctx, element->type_name,
            LLVMBuildLoad2(ctx->builder, at.type, at.alloca, "element"));
        if (copy == NULL) return false;
        LLVMBuildStore(ctx->builder, copy, at.alloca);
        ctx->value_elements[i] = at.alloca;
    }
    return true;
}

bool
llvm_copy_entry_values(LLVMGenCtx *ctx, const MIRRoutine *routine)
{
    for (size_t q = 0; q < routine->param_count && q < 64; q++) {
        LLVMVarEntry at;
        if (!((routine->params_copied >> q) & 1)) continue;
        if (!llvm_scope_lookup_snapshot(ctx, routine->params[q]->name, &at)) {
            llvm_set_mir_inventory_missing(ctx, "Missing parameter for the release plan to copy");
            return false;
        }
        LLVMValueRef copy = llvm_copy_value(routine->ast, ctx, routine->param_type_names[q],
            LLVMBuildLoad2(ctx->builder, at.type, at.alloca, "passed"));
        if (copy == NULL) return false;
        LLVMBuildStore(ctx->builder, copy, at.alloca);
    }
    return true;
}

static LLVMValueRef
llvm_emit_kept_value(LLVMGenCtx *ctx, ASTNode *node, const MIRValueTemp *temp)
{
    LLVMValueRef made = llvm_emit_expression(node, ctx);
    ctx->value_copies.catching = NULL;
    if (made != NULL && temp->copied) made = llvm_copy_value(node, ctx, temp->type_name, made);
    LLVMValueRef place = ctx->value_slots != NULL ? ctx->value_slots[temp->slot] : NULL;
    if (ctx->has_error) return NULL;
    LLVMValueRef kept = made != NULL && place != NULL
        ? llvm_operand_value_for_storage(ctx, node, made, LLVMGetAllocatedType(place)) : NULL;
    if (kept == NULL || LLVMTypeOf(kept) != LLVMGetAllocatedType(place))
        return llvm_expression_error(ctx, node, "A value without a name does not fit its slot");
    LLVMBuildStore(ctx->builder, kept, place);
    return made;
}

/* The place is a name, or a field of a record a name holds. */
static bool
llvm_empty_place(LLVMGenCtx *ctx, ASTNode *place)
{
    LLVMVarEntry var = {0};
    LLVMTypeRef type = NULL;
    LLVMValueRef at = NULL;
    if (place->type == AST_MEMBER_ACCESS) {
        at = llvm_emit_member_lvalue_ptr(place, ctx, &type);
    } else if (llvm_scope_lookup_snapshot(ctx, ast_identifier_name(place), &var)) {
        at = var.alloca;
        type = var.type;
    }
    if (at == NULL || type == NULL) return false;
    LLVMBuildStore(ctx->builder, LLVMConstNull(type), at);
    return true;
}

/* The places the value gives away hold nothing afterwards. */
static bool
llvm_emit_giving(LLVMGenCtx *ctx, ASTNode *node, LLVMValueRef *value)
{
    size_t at = 0;
    if (ctx->value_copies.giving == node) return false;
    const MIRValueGive *give = mir_value_give_take(&ctx->value_copies, node, &at);
    if (give == NULL) return false;
    ctx->value_copies.giving = node;
    *value = llvm_emit_expression(node, ctx);
    ctx->value_copies.giving = NULL;
    for (; give != NULL && !ctx->has_error; give = mir_value_give_take(&ctx->value_copies, node, &at))
        if (!llvm_empty_place(ctx, (ASTNode *)give->place))
            *value = llvm_expression_error(ctx, node, "A value given away has no place to leave empty");
    return true;
}

bool
llvm_emit_planned_value(LLVMGenCtx *ctx, ASTNode *node, LLVMValueRef *value)
{
    const MIRValueTemp *temp = mir_value_temp_take(&ctx->value_copies, node);
    if (temp != NULL) {
        *value = llvm_emit_kept_value(ctx, node, temp);
        return true;
    }
    const char *copied = mir_value_copies_take(&ctx->value_copies, node);
    if (copied == NULL) return llvm_emit_giving(ctx, node, value);
    *value = llvm_emit_expression(node, ctx);
    ctx->value_copies.making = NULL;
    if (*value != NULL) *value = llvm_copy_value(node, ctx, copied, *value);
    if (*value == NULL && !ctx->has_error)
        llvm_expression_error(ctx, node, "Missing value for the release plan to copy");
    return true;
}

LLVMValueRef
llvm_kept_place(LLVMGenCtx *ctx, const ASTNode *node)
{
    const MIRValueTemp *temp = mir_value_temp_of(&ctx->value_copies, node);
    return temp != NULL && ctx->value_slots != NULL ? ctx->value_slots[temp->slot] : NULL;
}

void
llvm_hold_array_part(LLVMGenCtx *ctx, ASTNode *call, LLVMValueRef array, LLVMTypeRef part, LLVMValueRef at)
{
    const char *type = mir_value_change_released(ctx->current_mir_instruction, call);
    LLVMTypeRef raw = type != NULL ? llvm_array_struct_type(ctx, type) : NULL;
    if (type == NULL) return;
    if (raw == NULL || LLVMCountStructElementTypes(raw) != 4) {
        llvm_set_mir_topology_invalid(ctx, "MIR releases a part of an Array whose layout is not known");
        return;
    }
    LLVMBuilderRef builder = ctx->builder;
    LLVMValueRef data = LLVMBuildLoad2(builder, LLVMPointerType(part, 0),
        LLVMBuildStructGEP2(builder, raw, array, 0, "data.place"), "data");
    LLVMValueRef length = LLVMBuildLoad2(builder, ctx->type_i64,
        LLVMBuildStructGEP2(builder, raw, array, 1, "length.place"), "length");
    LLVMValueRef none = llvm_create_entry_alloca(ctx, part, "part.none");
    LLVMValueRef held = llvm_create_entry_alloca(ctx, part, "part.replaced");
    if (at == NULL) at = LLVMBuildSub(builder, length, LLVMConstInt(ctx->type_i64, 1, 0), "last");
    /* Out of bounds there is nothing to release, and the change stops. */
    LLVMBuildStore(builder, LLVMConstNull(part), none);
    LLVMValueRef place = LLVMBuildSelect(builder, LLVMBuildICmp(builder, LLVMIntULT, at, length, "inside"),
        LLVMBuildGEP2(builder, part, data, &at, 1, "part"), none, "part.place");
    LLVMBuildStore(builder, LLVMBuildLoad2(builder, part, place, "part"), held);
    ctx->replaced_part = held;
    ctx->replaced_place = NULL;
}

static bool
llvm_release_backing(LLVMGenCtx *ctx, const char *type_name, LLVMValueRef storage)
{
    const char *element = mir_storage_element(ctx->mir, type_name);
    LLVMTypeRef part = element != NULL ? pergyra_type_to_llvm(ctx, element) : NULL;
    LLVMFuncEntry *drop = llvm_lookup_function(ctx, "pgy_array_drop_storage_raw_export");
    if (part == NULL || drop == NULL || storage == NULL) return false;
    LLVMValueRef args[] = {storage, llvm_sizeof_type_i64(ctx, part)};
    LLVMBuildCall2(ctx->builder, drop->fn_type, drop->fn, args, 2, "");
    return true;
}

bool
llvm_release_value_temps(LLVMGenCtx *ctx, const MIRInstruction *inst)
{
    if (ctx->replaced_part != NULL) {
        LLVMValueRef part = ctx->replaced_part;
        ctx->replaced_part = NULL;
        if (!llvm_release_value(ctx, inst->replaced_value_type, part)) {
            llvm_set_mir_topology_invalid(ctx, "MIR releases a part of an Array whose type has no release");
            return false;
        }
    }
    for (size_t i = 0; i < inst->value_temp_count; i++) {
        LLVMValueRef slot = ctx->value_slots != NULL ? ctx->value_slots[inst->value_temps[i].slot] : NULL;
        if (!(inst->value_temps[i].backing ? llvm_release_backing : llvm_release_value)(ctx,
                inst->value_temps[i].type_name, slot)) {
            llvm_set_mir_topology_invalid(ctx, "MIR releases a value without a name whose type has no release");
            return false;
        }
        LLVMBuildStore(ctx->builder, LLVMConstNull(LLVMGetAllocatedType(slot)), slot);
    }
    return true;
}

#endif /* PGY_LLVM_ENABLED */
