/* LLVM MIR local and parameter alloca emission. */
#ifdef PGY_LLVM_ENABLED

#include "llvm_mir_local_emit_shared.h"

/* A name reused after its block closes names two source locals of
 * different types. Such a name selects no fact; the instruction's own
 * binding identity selects the one it defines. */
static const MIRSourceLocalType *
llvm_mir_local_source_fact_by_name(const MIRRoutine *routine, const char *name)
{
    const MIRSourceLocalType *found = NULL;
    for (size_t i = 0; i < routine->source_local_type_count; i++) {
        const MIRSourceLocalType *entry = &routine->source_local_types[i];
        if (entry->name == NULL || entry->type_name == NULL
            || strcmp(entry->name, name) != 0)
            continue;
        if (found != NULL && strcmp(found->type_name, entry->type_name) != 0)
            return NULL;
        if (found == NULL)
            found = entry;
    }
    return found;
}

const MIRSourceLocalType *
llvm_mir_local_source_fact(const MIRRoutine *routine,
                           const MIRInstruction *inst, const char *name)
{
    const MIRSourceLocalType *fact;
    char base_name[128];
    if (routine == NULL || name == NULL)
        return NULL;
    if (inst != NULL && inst->binding_syntax_id != 0) {
        fact = mir_routine_source_local_type_fact_by_binding_syntax_id(
            routine, inst->binding_syntax_id);
        if (fact != NULL)
            return fact;
    }
    fact = llvm_mir_local_source_fact_by_name(routine, name);
    if (fact == NULL
        && llvm_mir_base_name_from_versioned(name, base_name,
            sizeof(base_name))
        && strcmp(base_name, name) != 0) {
        fact = llvm_mir_local_source_fact_by_name(routine, base_name);
    }
    return fact;
}

LLVMTypeRef
llvm_mir_local_type_from_source_fact_entry(LLVMGenCtx *ctx,
                                           const MIRSourceLocalType *fact)
{
    LLVMTypeRef *param_types = NULL;
    LLVMTypeRef ret_type;
    if (ctx == NULL || fact == NULL)
        return NULL;
    /* Closure locals are typed by let-storage; the fact's type_name is a
     * C-side struct name with no LLVM registration (docs/135 Stage A). */
    if (fact->is_closure_local)
        return NULL;
    if (!fact->is_callable)
        return fact->type_name != NULL
            ? pergyra_type_to_llvm(ctx, fact->type_name)
            : NULL;
    ret_type = fact->callable_return_type_name != NULL
        ? pergyra_type_to_llvm(ctx, fact->callable_return_type_name)
        : ctx->type_void;
    if (ctx->has_error || ret_type == NULL)
        return NULL;
    if (fact->callable_param_count > 0) {
        param_types = pgy_arena_calloc(&ctx->scratch,
            fact->callable_param_count * sizeof(LLVMTypeRef));
        if (param_types == NULL) {
            llvm_set_mir_inventory_missing(ctx,
                "LLVM MIR callable source-local type parameter allocation failed");
            return NULL;
        }
        for (size_t i = 0; i < fact->callable_param_count; i++) {
            param_types[i] = pergyra_type_to_llvm(ctx,
                fact->callable_param_type_names[i]);
            if (ctx->has_error || param_types[i] == NULL)
                return NULL;
        }
    }
    return LLVMPointerType(LLVMFunctionType(ret_type, param_types,
        (unsigned)fact->callable_param_count, 0), 0);
}

LLVMTypeRef
llvm_mir_local_type_from_source_fact(const MIRRoutine *routine,
                                     LLVMGenCtx *ctx,
                                     const MIRInstruction *inst,
                                     const char *name)
{
    const MIRSourceLocalType *fact;

    if (routine == NULL || ctx == NULL || name == NULL)
        return NULL;
    fact = llvm_mir_local_source_fact(routine, inst, name);
    return llvm_mir_local_type_from_source_fact_entry(ctx, fact);
}

void
llvm_mir_bind_source_local_base(const MIRRoutine *routine,
                                LLVMGenCtx *ctx,
                                const MIRInstruction *inst,
                                const char *name,
                                LLVMValueRef alloca,
                                LLVMTypeRef type)
{
    const char *type_name;
    char *owned_name;

    if (routine == NULL || ctx == NULL || inst == NULL || name == NULL
        || alloca == NULL || type == NULL)
        return;
    type_name = mir_routine_source_local_type_name(routine, name);
    if (type_name == NULL && !mir_instruction_uses_source_local_decl_emit(inst))
        return;
    owned_name = pgy_arena_strdup(&ctx->persistent, name);
    if (owned_name == NULL) {
        llvm_set_mir_topology_invalid(ctx,
            "LLVM MIR local source fact scope binding out of memory");
        return;
    }
    llvm_scope_declare(ctx, owned_name, alloca, type);
    if (type_name != NULL) {
        llvm_register_typed_var_abi_binding(ctx, owned_name, alloca,
            type_name);
        if (llvm_lookup_class(ctx, type_name) != NULL)
            llvm_register_var_class(ctx, owned_name, type_name);
    } else {
        LLVMClassTypeEntry *class_entry =
            llvm_lookup_class_by_struct_type(ctx, type);
        if (class_entry != NULL && class_entry->class_name != NULL)
            llvm_register_var_class(ctx, owned_name,
                class_entry->class_name);
    }
}

static LLVMTypeRef
llvm_mir_local_type_from_assignment_target(const MIRRoutine *routine,
                                           LLVMGenCtx *ctx,
                                           ASTNode *expr,
                                           LLVMMirVar *vars,
                                           size_t var_count)
{
    ASTNode *target;
    const char *name;
    LLVMClassTypeEntry *host_cls;
    int field_idx;

    if (ctx == NULL || expr == NULL || expr->type != AST_ASSIGNMENT)
        return NULL;
    target = ast_assignment_target(expr);
    if (target == NULL || target->type != AST_IDENTIFIER)
        return NULL;
    name = ast_identifier_name(target);
    if (name == NULL)
        return NULL;

    LLVMTypeRef local_type =
        llvm_mir_local_type_from_vars(vars, var_count, name);
    if (local_type != NULL)
        return local_type;

    local_type = llvm_mir_local_type_from_source_fact(routine, ctx, NULL, name);
    if (ctx->has_error || local_type != NULL)
        return local_type;

    const char *host_name = llvm_current_host_class_name(ctx);
    if (host_name == NULL)
        host_name = mir_routine_owner_name(routine);
    host_cls = host_name != NULL ? llvm_lookup_class(ctx, host_name) : NULL;
    field_idx = host_cls != NULL ? llvm_class_field_index(host_cls, name) : -1;
    if (field_idx < 0)
        return NULL;
    return llvm_class_field_type_at_index(host_cls, field_idx);
}

static const MIRInstruction *
llvm_mir_find_result_instruction(const MIRRoutine *routine,
                                 const char *result_name)
{
    if (routine == NULL || result_name == NULL)
        return NULL;
    for (size_t b = 0; b < routine->block_count; b++) {
        const MIRBasicBlock *block = &routine->blocks[b];
        for (size_t i = 0; i < block->instruction_count; i++) {
            const MIRInstruction *inst = &block->instructions[i];
            if (inst->result_name != NULL
                && strcmp(inst->result_name, result_name) == 0) {
                return inst;
            }
        }
    }
    return NULL;
}

static LLVMTypeRef
llvm_mir_local_type_from_named_result(const MIRRoutine *routine,
                                      LLVMGenCtx *ctx,
                                      const char *result_name,
                                      LLVMMirVar *vars,
                                      size_t var_count,
                                      unsigned depth)
{
    const MIRInstruction *source;
    LLVMTypeRef type;

    if (result_name == NULL || depth > 16)
        return NULL;

    type = llvm_mir_local_type_from_vars(vars, var_count, result_name);
    if (type != NULL)
        return type;

    source = llvm_mir_find_result_instruction(routine, result_name);
    if (source == NULL)
        return NULL;
    return llvm_mir_local_type_from_instruction_fact(routine, ctx, source,
        vars, var_count, depth + 1);
}

static LLVMTypeRef
llvm_mir_local_type_from_slice_copy_fact(const MIRRoutine *routine,
                                         LLVMGenCtx *ctx,
                                         const MIRInstruction *inst,
                                         LLVMMirVar *vars,
                                         size_t var_count,
                                         unsigned depth)
{
    LLVMTypeRef slice_type;
    LLVMTypeRef array_type;

    if (inst == NULL || inst->arg1 == NULL
        || strcmp(inst->arg1, "SliceCopy") != 0
        || inst->use_count == 0 || inst->uses == NULL) {
        return NULL;
    }

    slice_type = llvm_mir_local_type_from_named_result(routine, ctx,
        inst->uses[0], vars, var_count, depth + 1);
    array_type = llvm_mir_slice_fact_array_type_from_slice_type(ctx,
        slice_type);
    if (array_type != NULL || slice_type == NULL || ctx == NULL
        || ctx->has_error) {
        return array_type;
    }

    llvm_set_mir_inventory_missing(ctx,
        "LLVM MIR SliceCopy result '%s' requires Slice<T> operand metadata",
        inst->result_name != NULL ? inst->result_name : "(anonymous-local)");
    return NULL;
}

static LLVMTypeRef
llvm_mir_local_type_from_slot_read_fact(const MIRRoutine *routine,
                                        LLVMGenCtx *ctx,
                                        const MIRInstruction *inst)
{
    char receiver_name[128];
    char inner_name[256];
    const char *receiver_type;

    if (routine == NULL || ctx == NULL || inst == NULL
        || inst->arg1 == NULL || strcmp(inst->arg1, "Read") != 0
        || inst->use_count == 0 || inst->uses == NULL
        || inst->uses[0] == NULL) {
        return NULL;
    }
    if (!llvm_mir_base_name_from_versioned(inst->uses[0],
            receiver_name, sizeof(receiver_name))) {
        size_t receiver_len = strlen(inst->uses[0]);
        if (receiver_len >= sizeof(receiver_name))
            return NULL;
        memcpy(receiver_name, inst->uses[0], receiver_len + 1);
    }
    receiver_type = mir_routine_source_local_type_name(routine,
        receiver_name);
    if (receiver_type == NULL
        || (!pgy_codegen_type_name_is_slot_family(receiver_type)
            && strncmp(receiver_type, "PinnedSlotView<", 15) != 0
            && strncmp(receiver_type, "PinnedSecureSlotView<", 21) != 0)) {
        return NULL;
    }
    if (!llvm_constructed_arg_name_copy(receiver_type, 0,
            inner_name, sizeof(inner_name))
        || inner_name[0] == '\0'
        || strcmp(inner_name, "Unknown") == 0) {
        return NULL;
    }
    return pergyra_type_to_llvm(ctx, inner_name);
}

LLVMTypeRef
llvm_mir_local_type_from_instruction_fact(const MIRRoutine *routine,
                                          LLVMGenCtx *ctx,
                                          const MIRInstruction *inst,
                                          LLVMMirVar *vars,
                                          size_t var_count,
                                          unsigned depth)
{
    LLVMTypeRef type;

    if (inst == NULL || ctx == NULL || depth > 16)
        return NULL;

    if (mir_instruction_uses_source_local_decl_emit(inst)) {
        type = llvm_mir_local_type_from_source_fact(routine, ctx, inst,
            inst->result_name);
        if (ctx->has_error || type != NULL)
            return type;
        llvm_set_mir_inventory_missing(ctx,
            "MIR-only LLVM path missing source-local type metadata for '%s'",
            inst->result_name != NULL
                ? inst->result_name
                : "(anonymous-local)");
        return NULL;
    }

    type = llvm_mir_type_from_abi_layout(ctx, inst->type_layout);
    if (type != NULL)
        return type;

    type = llvm_mir_local_type_from_assignment_target(routine, ctx,
        inst->expr0, vars, var_count);
    if (type != NULL)
        return type;

    type = llvm_mir_local_type_from_slice_copy_fact(routine, ctx, inst,
        vars, var_count, depth);
    if (ctx->has_error || type != NULL)
        return type;

    type = llvm_mir_local_type_from_slot_read_fact(routine, ctx, inst);
    if (ctx->has_error || type != NULL)
        return type;

    type = llvm_mir_async_fact_type_from_channel_recv(routine, ctx, inst);
    if (ctx->has_error || type != NULL)
        return type;

    type = llvm_mir_async_fact_type_from_await(routine, ctx, inst);
    if (ctx->has_error || type != NULL)
        return type;

    type = llvm_mir_slice_fact_type_from_call(ctx, inst->expr0,
        vars, var_count);
    if (ctx->has_error || type != NULL)
        return type;

    type = llvm_mir_local_type_from_value_fact(inst, vars, var_count);
    if (type != NULL)
        return type;

    if (inst->kind == MIR_INST_PHI) {
        for (size_t i = 0; i < inst->phi_incoming_count; i++) {
            type = llvm_mir_local_type_from_named_result(routine, ctx,
                inst->phi_incomings[i].value_name, vars, var_count,
                depth + 1);
            if (ctx->has_error || type != NULL)
                return type;
        }
        for (size_t i = 0; i < inst->use_count; i++) {
            type = llvm_mir_local_type_from_named_result(routine, ctx,
                inst->uses[i], vars, var_count, depth + 1);
            if (ctx->has_error || type != NULL)
                return type;
        }
        return NULL;
    }

    if (inst->expr0 != NULL) {
        ASTNode *value_expr = llvm_mir_local_initializer_expr(inst->expr0);
        type = llvm_mir_local_infer_expr_type(routine, ctx, inst, NULL,
            value_expr);
        if (ctx->has_error || type != NULL)
            return type;
    }

    return NULL;
}

#endif
