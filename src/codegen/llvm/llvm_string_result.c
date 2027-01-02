#ifdef PGY_LLVM_ENABLED
#include "llvm_string_result.h"
#include "llvm_backend_type_map_internal.h"
#include "../../compiler/mir/mir_string_result.h"
#include "../codegen_match_variant_policy.h"

bool llvm_init_local_release_storage(LLVMGenCtx *ctx, const MIRRoutine *routine, LLVMValueRef fn)
{
    ctx->carried_strings = NULL;
    if (routine->forwards_carried_strings) {
        ctx->carried_strings = LLVMGetParam(fn, LLVMCountParams(fn) - 2);
    } else if (routine->retains_loop_strings) {
        LLVMTypeRef type = pergyra_type_to_llvm(ctx, "Array<String>");
        if (!type || LLVMGetTypeKind(type) != LLVMStructTypeKind) {
            llvm_set_mir_inventory_missing(ctx, "Missing loop String storage type");
            return false;
        }
        ctx->carried_strings = LLVMBuildAlloca(ctx->builder, type, "carried.strings");
        LLVMBuildStore(ctx->builder, LLVMConstNull(type), ctx->carried_strings);
    }
    ctx->stored_arrays = NULL;
    if (routine->stored_array_count) {
        ctx->stored_arrays = pgy_arena_calloc(&ctx->scratch,
            routine->stored_array_count * sizeof(*ctx->stored_arrays));
        if (!ctx->stored_arrays) {
            llvm_set_mir_memory_exhausted(ctx, "Cannot allocate stored array receipts");
            return false;
        }
        for (size_t i = 0; i < routine->stored_array_count; ++i) {
            LLVMTypeRef type = pergyra_type_to_llvm(ctx, routine->stored_array_rows[i].abi_type_name);
            if (!type || LLVMGetTypeKind(type) != LLVMStructTypeKind) {
                llvm_set_mir_inventory_missing(ctx, "Missing stored array type");
                return false;
            }
            ctx->stored_arrays[i] = LLVMBuildAlloca(ctx->builder, type, "stored.array");
            LLVMBuildStore(ctx->builder, LLVMConstNull(type), ctx->stored_arrays[i]);
        }
    }
    ctx->value_elements = routine->value_element_count == 0 ? NULL : pgy_arena_calloc(&ctx->scratch,
        routine->value_element_count * sizeof(*ctx->value_elements));
    ctx->value_slots = routine->value_slot_count == 0 ? NULL : pgy_arena_calloc(&ctx->scratch,
        routine->value_slot_count * sizeof(*ctx->value_slots));
    if ((routine->value_slot_count != 0 && !ctx->value_slots) ||
        (routine->value_element_count != 0 && !ctx->value_elements)) {
        llvm_set_mir_memory_exhausted(ctx, "Cannot allocate slots for values without a name");
        return false;
    }
    for (size_t i = 0; i < routine->value_slot_count; ++i) {
        LLVMClassTypeEntry *record = llvm_lookup_class(ctx, routine->value_slot_types[i]);
        LLVMTypeRef type = record != NULL ? record->struct_type
            : pergyra_type_to_llvm(ctx, routine->value_slot_types[i]);
        if (!type) {
            llvm_set_mir_inventory_missing(ctx, "Missing type of a value without a name");
            return false;
        }
        ctx->value_slots[i] = LLVMBuildAlloca(ctx->builder, type, "value.slot");
        LLVMBuildStore(ctx->builder, LLVMConstNull(type), ctx->value_slots[i]);
    }
    ctx->local_strings = NULL;
    if (routine->local_string_count) {
        ctx->local_strings = pgy_arena_calloc(&ctx->scratch,
            routine->local_string_count * sizeof(*ctx->local_strings));
        if (!ctx->local_strings) {
            llvm_set_mir_memory_exhausted(ctx, "Cannot allocate local String receipts");
            return false;
        }
        LLVMValueRef slots = LLVMBuildArrayAlloca(ctx->builder, ctx->type_i8ptr,
            LLVMConstInt(ctx->type_i64, routine->local_string_count, false), "local.strings");
        for (size_t i = 0; i < routine->local_string_count; ++i) {
            LLVMValueRef index = LLVMConstInt(ctx->type_i64, i, false);
            ctx->local_strings[i] = LLVMBuildGEP2(ctx->builder, ctx->type_i8ptr,
                slots, &index, 1, "local.string");
            LLVMBuildStore(ctx->builder, LLVMConstNull(ctx->type_i8ptr), ctx->local_strings[i]);
        }
    }
    ctx->string_receipt = routine->uses_string_receipt
        ? LLVMBuildAlloca(ctx->builder, ctx->type_i8ptr, "string.receipt") : NULL;
    for (size_t i = 0; i < routine->string_receipt_width; ++i) {
        LLVMValueRef index = LLVMConstInt(ctx->type_i64, i, false);
        LLVMValueRef dest = LLVMBuildGEP2(ctx->builder, ctx->type_i8ptr,
            LLVMGetParam(fn, LLVMCountParams(fn) - 1), &index, 1, "receipt.slot");
        LLVMBuildStore(ctx->builder, LLVMConstNull(ctx->type_i8ptr), dest);
    }
    return true;
}

void llvm_string_result_declare(LLVMGenCtx *ctx, const MIRRoutine *routine,
    LLVMTypeRef ret, LLVMTypeRef *params, unsigned count)
{
    unsigned arity = count + 1u + routine->forwards_carried_strings;
    LLVMTypeRef *types = pgy_arena_calloc(&ctx->scratch, arity * sizeof(*types));
    if (!types) {
        llvm_set_mir_memory_exhausted(ctx, "Cannot declare String result implementation");
        return;
    }
    for (unsigned i = 0; i < count; i++) types[i] = params[i];
    for (unsigned i = count; i < arity; i++) types[i] = ctx->type_i8ptr;
    char name[64];
    snprintf(name, sizeof(name), PGY_STRING_RECEIPT_IMPL, routine->source_syntax_id);
    LLVMTypeRef type = LLVMFunctionType(ret, types, arity, false);
    LLVMValueRef fn = LLVMAddFunction(ctx->module, name, type);
    LLVMSetLinkage(fn, LLVMInternalLinkage);
}

static LLVMValueRef implementation(LLVMGenCtx *ctx, uint32_t id, unsigned count)
{
    char name[64];
    snprintf(name, sizeof(name), PGY_STRING_RECEIPT_IMPL, id);
    LLVMValueRef fn = LLVMGetNamedFunction(ctx->module, name);
    if (!fn || LLVMCountParams(fn) != count) {
        llvm_set_mir_inventory_missing(ctx, "Missing String result implementation for %u", id);
        return NULL;
    }
    return fn;
}

/* All ordinary callers, including callers via a function value, still get the
 * exact same result and keep responsibility for anything they forward. */
LLVMValueRef llvm_string_result_body(LLVMGenCtx *ctx, const MIRRoutine *routine,
    LLVMValueRef public_fn)
{
    unsigned count = LLVMCountParams(public_fn);
    unsigned arity = count + 1u + routine->forwards_carried_strings;
    LLVMValueRef fn = implementation(ctx, routine->source_syntax_id, arity);
    if (!fn) return NULL;
    LLVMValueRef *args = pgy_arena_calloc(&ctx->scratch, arity * sizeof(*args));
    if (!args) {
        llvm_set_mir_memory_exhausted(ctx, "Cannot forward String result arguments");
        return NULL;
    }
    LLVMBuilderRef builder = LLVMCreateBuilderInContext(ctx->context);
    LLVMPositionBuilderAtEnd(builder, LLVMAppendBasicBlockInContext(ctx->context, public_fn, "entry"));
    LLVMGetParams(public_fn, args);
    LLVMFuncEntry *discard = NULL;
    if (routine->forwards_carried_strings) {
        LLVMTypeRef type = pergyra_type_to_llvm(ctx, "Array<String>");
        discard = llvm_lookup_function(ctx, "pgy_array_drop_String");
        if (!discard || !type || LLVMGetTypeKind(type) != LLVMStructTypeKind) {
            LLVMDisposeBuilder(builder);
            llvm_set_mir_inventory_missing(ctx, "Missing String receipt list storage");
            return NULL;
        }
        args[count] = LLVMBuildAlloca(builder, type, "unused.list");
        LLVMBuildStore(builder, LLVMConstNull(type), args[count]);
    }
    args[arity - 1] = LLVMBuildArrayAlloca(builder, ctx->type_i8ptr,
        LLVMConstInt(ctx->type_i64, routine->string_receipt_width, false), "unused.receipt");
    LLVMValueRef result = LLVMBuildCall2(builder, LLVMGlobalGetValueType(fn), fn,
        args, arity, "result");
    if (discard) LLVMBuildCall2(builder, discard->fn_type, discard->fn, &args[count], 1, "");
    LLVMBuildRet(builder, result);
    LLVMDisposeBuilder(builder);
    return fn;
}

LLVMValueRef llvm_string_result_call(LLVMGenCtx *ctx, const MIRStringCall *call,
    LLVMValueRef *args, unsigned count)
{
    unsigned arity = count + 1u + call->carries_strings;
    LLVMValueRef fn = implementation(ctx, call->callee, arity);
    if (!fn) return NULL;
    LLVMValueRef out = NULL;
    const MIRRoutine *r = ctx->current_mir_routine;
    if (call->destination == MIR_STRING_MATCH && call->width == 1)
        out = ctx->string_receipt;
    if ((call->destination == MIR_STRING_RETURN || call->destination == MIR_STRING_PROJECT) &&
        r && call->first < r->string_receipt_width &&
        call->width <= r->string_receipt_width - call->first) {
        LLVMValueRef index = LLVMConstInt(ctx->type_i64, call->first, false);
        out = LLVMBuildGEP2(ctx->builder, ctx->type_i8ptr,
            LLVMGetParam(ctx->current_function, LLVMCountParams(ctx->current_function) - 1),
            &index, 1, "result.receipt");
    }
    if (call->destination == MIR_STRING_LOCAL && r && ctx->local_strings &&
        call->first < r->local_string_count && call->width <= r->local_string_count - call->first)
        out = ctx->local_strings[call->first];
    if (!out || (call->carries_strings && !ctx->carried_strings)) {
        llvm_set_mir_inventory_missing(ctx, "Missing String receipt slot");
        return NULL;
    }
    LLVMValueRef *actual = pgy_arena_calloc(&ctx->scratch, arity * sizeof(*actual));
    if (!actual) {
        llvm_set_mir_memory_exhausted(ctx, "Cannot emit String result call");
        return NULL;
    }
    for (unsigned i = 0; i < count; i++) actual[i] = args[i];
    if (call->carries_strings) actual[count] = ctx->carried_strings;
    actual[arity - 1] = out;
    return LLVMBuildCall2(ctx->builder, LLVMGlobalGetValueType(fn), fn,
        actual, arity, llvm_tmp_name(ctx));
}

bool llvm_string_result_exit(LLVMGenCtx *ctx, const MIRBasicBlock *block,
    LLVMValueRef result)
{
    if (block->string_receipt_field) {
        unsigned slot = pgy_codegen_match_variant_result_payload_index(PGY_MATCH_VARIANT_OK);
        if (!result || LLVMGetTypeKind(LLVMTypeOf(result)) != LLVMStructTypeKind ||
            LLVMCountStructElementTypes(LLVMTypeOf(result)) <= slot) goto invalid;
        LLVMValueRef ok = LLVMBuildExtractValue(ctx->builder, result, slot, "receipt.ok");
        LLVMClassTypeEntry *cls = llvm_lookup_class_by_struct_type(ctx, LLVMTypeOf(ok));
        int index = cls ? llvm_class_field_index(cls, block->string_receipt_field) : -1;
        if (index < 0 || llvm_class_field_type_at_index(cls, index) != ctx->type_i8ptr)
            goto invalid;
        LLVMValueRef text = LLVMBuildExtractValue(ctx->builder, ok, (unsigned)index, "receipt.value");
        LLVMValueRef fn = ctx->current_function;
        LLVMBuildStore(ctx->builder, text, LLVMGetParam(fn, LLVMCountParams(fn) - 1));
    }
    if (block->retires_stored_arrays) {
        const MIRRoutine *r = ctx->current_mir_routine;
        for (size_t i = 0; i < r->stored_array_count; ++i) {
            LLVMFuncEntry *release = llvm_lookup_function(ctx, r->stored_array_rows[i].runtime_fn);
            if (!release || !ctx->stored_arrays) goto invalid;
            LLVMBuildCall2(ctx->builder, release->fn_type, release->fn, &ctx->stored_arrays[i], 1, "");
        }
    }
    if (block->string_release_count && ctx->current_mir_routine->retains_loop_strings &&
        !ctx->current_mir_routine->forwards_carried_strings) {
        LLVMFuncEntry *drop = llvm_lookup_function(ctx, "pgy_array_drop_owned_String");
        if (!drop || !ctx->carried_strings) goto invalid;
        LLVMBuildCall2(ctx->builder, drop->fn_type, drop->fn, &ctx->carried_strings, 1, "");
    }
    if (block->string_release_count) {
        bool transfer = ctx->current_mir_routine->returned_map_binding != 0;
        LLVMFuncEntry *release = llvm_lookup_function(ctx, transfer ? "pgy_array_push_String" : "free");
        if (!release || !ctx->local_strings || (transfer && !ctx->carried_strings) ||
            block->string_release_count != ctx->current_mir_routine->local_string_count) goto invalid;
        for (size_t i = 0; i < block->string_release_count; ++i) {
            LLVMValueRef text = LLVMBuildLoad2(ctx->builder, ctx->type_i8ptr,
                ctx->local_strings[i], "local.retire");
            LLVMValueRef args[] = {ctx->carried_strings, text};
            LLVMBuildCall2(ctx->builder, release->fn_type, release->fn,
                transfer ? args : &text, transfer ? 2 : 1, "");
        }
    }
    if (block->consumes_string_receipt) {
        LLVMFuncEntry *release = llvm_lookup_function(ctx, "free");
        if (!release || !ctx->string_receipt) goto invalid;
        LLVMValueRef text = LLVMBuildLoad2(ctx->builder, ctx->type_i8ptr,
            ctx->string_receipt, "receipt.read");
        LLVMBuildCall2(ctx->builder, release->fn_type, release->fn, &text, 1, "");
    }
    return true;
invalid:
    llvm_set_mir_inventory_missing(ctx, "Invalid String result release at block %zu", block->id);
    return false;
}
bool
llvm_release_reused_strings(LLVMGenCtx *ctx, const MIRRoutine *routine, const MIRInstruction *inst)
{
    LLVMFuncEntry *release = llvm_lookup_function(ctx,
        routine->retains_loop_strings ? "pgy_array_push_String" : "free");
    if (!release || !ctx->local_strings || (routine->retains_loop_strings && !ctx->carried_strings) ||
        inst->string_reuse_first >= routine->local_string_count ||
        inst->string_reuse_count > routine->local_string_count - inst->string_reuse_first) {
        llvm_set_mir_inventory_missing(ctx, "Invalid repeated String lifetime");
        return false;
    }
    for (size_t j = 0; j < inst->string_reuse_count; ++j) {
        LLVMValueRef slot = ctx->local_strings[inst->string_reuse_first + j];
        LLVMValueRef ptr = LLVMBuildLoad2(ctx->builder, ctx->type_i8ptr, slot, "previous.string");
        LLVMValueRef args[] = {routine->retains_loop_strings ? ctx->carried_strings : ptr, ptr};
        LLVMBuildCall2(ctx->builder, release->fn_type, release->fn, args,
            routine->retains_loop_strings ? 2 : 1, "");
        LLVMBuildStore(ctx->builder, LLVMConstNull(ctx->type_i8ptr), slot);
    }
    return true;
}

#endif
