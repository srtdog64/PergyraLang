#ifdef PGY_LLVM_ENABLED
#include "llvm_string_result.h"
#include "../../compiler/mir/mir_string_result.h"
#include "../codegen_match_variant_policy.h"

void llvm_string_result_declare(LLVMGenCtx *ctx, const MIRRoutine *routine,
    LLVMTypeRef ret, LLVMTypeRef *params, unsigned count)
{
    LLVMTypeRef *types = pgy_arena_calloc(&ctx->scratch, (count + 1u) * sizeof(*types));
    if (!types) {
        llvm_set_mir_memory_exhausted(ctx, "Cannot declare String result implementation");
        return;
    }
    for (unsigned i = 0; i < count; i++) types[i] = params[i];
    types[count] = ctx->type_i8ptr;
    char name[64];
    snprintf(name, sizeof(name), PGY_STRING_RECEIPT_IMPL, routine->source_syntax_id);
    LLVMTypeRef type = LLVMFunctionType(ret, types, count + 1u, false);
    LLVMValueRef fn = LLVMAddFunction(ctx->module, name, type);
    LLVMSetLinkage(fn, LLVMInternalLinkage);
}

static LLVMValueRef implementation(LLVMGenCtx *ctx, uint32_t id, unsigned count)
{
    char name[64];
    snprintf(name, sizeof(name), PGY_STRING_RECEIPT_IMPL, id);
    LLVMValueRef fn = LLVMGetNamedFunction(ctx->module, name);
    if (!fn || LLVMCountParams(fn) != count + 1u) {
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
    LLVMValueRef fn = implementation(ctx, routine->source_syntax_id, count);
    if (!fn) return NULL;
    LLVMValueRef *args = pgy_arena_calloc(&ctx->scratch, (count + 1u) * sizeof(*args));
    if (!args) {
        llvm_set_mir_memory_exhausted(ctx, "Cannot forward String result arguments");
        return NULL;
    }
    LLVMBuilderRef builder = LLVMCreateBuilderInContext(ctx->context);
    LLVMPositionBuilderAtEnd(builder, LLVMAppendBasicBlockInContext(ctx->context, public_fn, "entry"));
    LLVMGetParams(public_fn, args);
    args[count] = LLVMBuildArrayAlloca(builder, ctx->type_i8ptr,
        LLVMConstInt(ctx->type_i64, routine->string_receipt_width, false), "unused.receipt");
    LLVMValueRef result = LLVMBuildCall2(builder, LLVMGlobalGetValueType(fn), fn,
        args, count + 1u, "result");
    LLVMBuildRet(builder, result);
    LLVMDisposeBuilder(builder);
    return fn;
}

LLVMValueRef llvm_string_result_call(LLVMGenCtx *ctx, uint32_t id,
    LLVMValueRef *args, unsigned count)
{
    LLVMValueRef fn = implementation(ctx, id, count);
    if (!fn) return NULL;
    const MIRInstruction *inst = ctx->current_mir_instruction;
    LLVMValueRef out = ctx->string_receipt;
    if (inst->string_receipt_forward)
        out = LLVMGetParam(ctx->current_function, LLVMCountParams(ctx->current_function) - 1);
    if (inst->string_receipt_slot)
        out = ctx->local_strings && inst->string_receipt_slot <= ctx->current_mir_routine->local_string_count
            ? ctx->local_strings[inst->string_receipt_slot - 1] : NULL;
    if (!out) {
        llvm_set_mir_inventory_missing(ctx, "Missing String receipt slot");
        return NULL;
    }
    LLVMValueRef *actual = pgy_arena_calloc(&ctx->scratch, (count + 1u) * sizeof(*actual));
    if (!actual) {
        llvm_set_mir_memory_exhausted(ctx, "Cannot emit String result call");
        return NULL;
    }
    for (unsigned i = 0; i < count; i++) actual[i] = args[i];
    actual[count] = out;
    return LLVMBuildCall2(ctx->builder, LLVMGlobalGetValueType(fn), fn,
        actual, count + 1u, llvm_tmp_name(ctx));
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
    if (block->string_release_count) {
        LLVMFuncEntry *release = llvm_lookup_function(ctx, "free");
        if (!release || !ctx->local_strings ||
            block->string_release_count != ctx->current_mir_routine->local_string_count) goto invalid;
        for (size_t i = 0; i < block->string_release_count; ++i) {
            LLVMValueRef text = LLVMBuildLoad2(ctx->builder, ctx->type_i8ptr,
                ctx->local_strings[i], "local.retire");
            LLVMBuildCall2(ctx->builder, release->fn_type, release->fn, &text, 1, "");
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
#endif
