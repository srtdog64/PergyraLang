/* LLVM release owner: what the release of a value gives back, by type. It
 * walks the parts llvm_expr_clone_value.c copies. */
#ifdef PGY_LLVM_ENABLED

#include "llvm_release_value.h"

#include <stdio.h>
#include <string.h>

#include "llvm_expr_clone_value.h"
#include "llvm_expr_emit_support.h"
#include "llvm_internal_api.h"
#include "llvm_internal_emit_api.h"
#include "llvm_inventory_decl_lookup.h"
#include "../../compiler/mir/mir_decl_headers.h"
#include "../../compiler/mir/mir_storage_type.h"
#include "../../compiler/mir/mir_value_release.h"

static bool
llvm_release_part(LLVMGenCtx *ctx, LLVMBuilderRef builder, const char *type_name, LLVMValueRef place);

/* One internal function for each record type, made at first use. */
static LLVMValueRef
llvm_release_record_fn(LLVMGenCtx *ctx, const char *type_name)
{
    char name[300];
    const MIRDeclHeader *decl = mir_storage_record(ctx->mir, type_name);
    LLVMClassTypeEntry *entry = decl != NULL ? llvm_lookup_class(ctx, type_name) : NULL;
    if (entry == NULL || snprintf(name, sizeof(name), "pgy_drop_value_%s", type_name) >= (int)sizeof(name))
        return NULL;
    LLVMValueRef known = LLVMGetNamedFunction(ctx->module, name);
    if (known != NULL) return known;
    LLVMTypeRef address = LLVMPointerType(entry->struct_type, 0);
    LLVMTypeRef type = LLVMFunctionType(LLVMVoidTypeInContext(ctx->context), &address, 1, 0);
    LLVMValueRef fn = LLVMAddFunction(ctx->module, name, type);
    LLVMSetLinkage(fn, LLVMInternalLinkage);
    LLVMValueRef value = LLVMGetParam(fn, 0);
    LLVMBasicBlockRef top = LLVMAppendBasicBlockInContext(ctx->context, fn, "entry");
    LLVMBasicBlockRef some = LLVMAppendBasicBlockInContext(ctx->context, fn, "release");
    LLVMBasicBlockRef done = LLVMAppendBasicBlockInContext(ctx->context, fn, "done");
    LLVMBuilderRef builder = LLVMCreateBuilderInContext(ctx->context);
    LLVMPositionBuilderAtEnd(builder, top);
    LLVMBuildCondBr(builder, LLVMBuildIsNull(builder, value, "none"), done, some);
    LLVMPositionBuilderAtEnd(builder, some);
    bool valid = true;
    for (int i = 0; valid && i < llvm_class_field_count(entry); i++) {
        const MIRDeclField *field = llvm_find_decl_field_in_context(ctx, type_name, llvm_class_field_name_at(entry, i));
        const char *part = field != NULL ? mir_decl_field_type_name(field) : NULL;
        int index = llvm_class_field_struct_index_at(entry, i);
        MIRStorageKind kind = mir_storage_kind(ctx->mir, part);
        valid = kind != MIR_STORAGE_OPEN && index >= 0;
        if (kind == MIR_STORAGE_OWNED && valid)
            valid = llvm_release_part(ctx, builder, part,
                LLVMBuildStructGEP2(builder, entry->struct_type, value, (unsigned)index, "part"));
    }
    LLVMBuildBr(builder, done);
    LLVMPositionBuilderAtEnd(builder, done);
    LLVMBuildRetVoid(builder);
    LLVMDisposeBuilder(builder);
    return valid ? fn : NULL;
}

static bool
llvm_release_part(LLVMGenCtx *ctx, LLVMBuilderRef builder, const char *type_name, LLVMValueRef place)
{
    const MIRResourceRuntimeRow *row = mir_storage_release_row(type_name);
    if (row == NULL) {
        LLVMValueRef fn = llvm_release_record_fn(ctx, type_name);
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

bool
llvm_emit_planned_value(LLVMGenCtx *ctx, ASTNode *node, LLVMValueRef *value)
{
    const MIRValueTemp *temp = mir_value_temp_take(&ctx->value_copies, node);
    if (temp != NULL) {
        *value = llvm_emit_kept_value(ctx, node, temp);
        return true;
    }
    const char *copied = mir_value_copies_take(&ctx->value_copies, node);
    if (copied == NULL) return false;
    *value = llvm_emit_expression(node, ctx);
    ctx->value_copies.making = NULL;
    if (*value != NULL) *value = llvm_copy_value(node, ctx, copied, *value);
    if (*value == NULL && !ctx->has_error)
        llvm_expression_error(ctx, node, "Missing value for the release plan to copy");
    return true;
}

bool
llvm_release_value_temps(LLVMGenCtx *ctx, const MIRInstruction *inst)
{
    for (size_t i = 0; i < inst->value_temp_count; i++) {
        LLVMValueRef slot = ctx->value_slots != NULL ? ctx->value_slots[inst->value_temps[i].slot] : NULL;
        if (!llvm_release_value(ctx, inst->value_temps[i].type_name, slot)) {
            llvm_set_mir_topology_invalid(ctx, "MIR releases a value without a name whose type has no release");
            return false;
        }
        LLVMBuildStore(ctx->builder, LLVMConstNull(LLVMGetAllocatedType(slot)), slot);
    }
    return true;
}

#endif /* PGY_LLVM_ENABLED */
