/*
 * Copyright (c) 2025 Pergyra Language Project
 * All rights reserved.
 *
 * LLVM backend public API and target-machine pipeline helpers.
 */

#ifdef PGY_LLVM_ENABLED

#include "llvm_api_shared.h"

void
llvm_debug_stage(const char *stage)
{
    if (stage != NULL && llvm_debug_stage_enabled())
        fprintf(stderr, "[llvm stage] %s\n", stage);
}

bool
llvm_machine_layer_projection_is_bound(const LLVMGenCtx *ctx)
{
    return ctx != NULL
        && ctx->projection_plan != NULL
        && ctx->projection_plan->verified
        && ctx->projection_plan->target == PGY_PROJECTION_TARGET_LLVM
        && ctx->projection_plan->machine_layer_manifest_fingerprint != 0
        && ctx->projection_plan->machine_layer_physical_manifest_fingerprint != 0;
}

bool
llvm_apply_intent_observability_projection_plan(LLVMGenCtx *ctx)
{
    PgyVerifiedProjectionPlanRow row;

    if (ctx == NULL || ctx->projection_plan == NULL) {
        llvm_set_mir_inventory_missing(ctx,
            "%s", "LLVM backend: verified projection plan required");
        return false;
    }
    row = *ctx->projection_plan;
    if (!row.verified || row.target != PGY_PROJECTION_TARGET_LLVM) {
        llvm_set_mir_inventory_missing(ctx, "%s",
            "LLVM backend: projection plan is not verified for LLVM");
        return false;
    }
    if (!pgy_verified_projection_plan_identity_ready(&row)) {
        llvm_set_mir_inventory_missing(ctx, "%s",
            "LLVM backend: verified projection plan identity is invalid");
        return false;
    }
    if (row.air_certificate_schema == NULL
        || row.air_certificate_fingerprint == 0) {
        llvm_set_mir_inventory_missing(ctx, "%s",
            "LLVM backend: AIR evidence certificate is missing from projection plan");
        return false;
    }
    if (row.target_capability_fingerprint == 0) {
        llvm_set_mir_inventory_missing(ctx, "%s",
            "LLVM backend: target capability fingerprint is missing");
        return false;
    }
    if (row.machine_layer_manifest_fingerprint == 0) {
        llvm_set_mir_inventory_missing(ctx, "%s",
            "LLVM backend: machine-layer manifest fingerprint is missing");
        return false;
    }
    if (row.machine_layer_physical_manifest_fingerprint == 0) {
        llvm_set_mir_inventory_missing(ctx,
            "%s", "LLVM backend: physical machine declaration fingerprint is missing");
        return false;
    }
    ctx->uses_intent_observability =
        row.disposition == PGY_PROJECTION_MATERIALIZE;
    return true;
}

LLVMGenResult *
llvm_result_from_ctx_error(LLVMGenCtx *ctx)
{
    if (ctx == NULL)
        return llvm_result_error("LLVM context is NULL");

    if (ctx->error_line > 0) {
        return llvm_result_error_fmt_with_hints(
            ctx->error_code,
            ctx->error_cause_ir,
            ctx->error_fix_source,
            "line %u:%u: %s",
            ctx->error_line,
            ctx->error_column,
            ctx->error_msg[0] != '\0' ? ctx->error_msg : "LLVM backend error");
    }

    return llvm_result_error_fmt_with_hints(
        ctx->error_code,
        ctx->error_cause_ir,
        ctx->error_fix_source,
        "%s",
        ctx->error_msg[0] != '\0' ? ctx->error_msg : "LLVM backend error");
}

LLVMGenResult *
llvm_verify_module_result(LLVMGenCtx *ctx)
{
    char *verify_error = NULL;

    if (ctx == NULL)
        return llvm_result_error("LLVM context is NULL");

    if (LLVMVerifyModule(ctx->module, LLVMReturnStatusAction, &verify_error)) {
        LLVMGenResult *res;
        if (llvm_debug_verify_enabled()) {
            char *ir = LLVMPrintModuleToString(ctx->module);
            if (ir != NULL) {
                fprintf(stderr, "[llvm verify dump]\n%s\n", ir);
                LLVMDisposeMessage(ir);
            }
        }
        res = llvm_result_error_fmt("LLVM verify failed: %s",
            verify_error != NULL ? verify_error : "(unknown)");
        if (verify_error != NULL)
            LLVMDisposeMessage(verify_error);
        return res;
    }

    if (verify_error != NULL)
        LLVMDisposeMessage(verify_error);
    return NULL;
}

static void
llvm_add_fn_attr(LLVMGenCtx *ctx, LLVMValueRef fn, unsigned kind)
{
    if (kind != 0)
        LLVMAddAttributeAtIndex(fn, LLVMAttributeFunctionIndex,
            LLVMCreateEnumAttribute(ctx->context, kind, 0));
}

static bool
llvm_function_returns_large_aggregate(LLVMGenCtx *ctx, LLVMValueRef fn)
{
    LLVMTargetDataRef layout;
    LLVMTypeRef fn_type;
    LLVMTypeRef return_type;
    LLVMTypeKind kind;

    if (ctx == NULL || ctx->module == NULL || fn == NULL
        || LLVMIsDeclaration(fn))
        return false;
    layout = LLVMGetModuleDataLayout(ctx->module);
    if (layout == NULL)
        return false;
    fn_type = LLVMGlobalGetValueType(fn);
    if (fn_type == NULL)
        return false;
    return_type = LLVMGetReturnType(fn_type);
    kind = return_type != NULL
        ? LLVMGetTypeKind(return_type) : LLVMVoidTypeKind;
    if (kind != LLVMStructTypeKind && kind != LLVMArrayTypeKind)
        return false;
    if (kind == LLVMStructTypeKind && LLVMIsOpaqueStruct(return_type))
        return false;
    return LLVMABISizeOfType(layout, return_type)
        >= PGY_LLVM_LARGE_AGGREGATE_RETURN_BYTES;
}

static bool
llvm_module_has_runtime_call_use(LLVMGenCtx *ctx, const char *fn_name)
{
    LLVMValueRef fn;
    LLVMUseRef use;

    if (ctx == NULL || ctx->module == NULL || fn_name == NULL)
        return false;
    fn = LLVMGetNamedFunction(ctx->module, fn_name);
    if (fn == NULL)
        return false;
    for (use = LLVMGetFirstUse(fn); use != NULL; use = LLVMGetNextUse(use)) {
        if (LLVMGetUser(use) != NULL)
            return true;
    }
    return false;
}

/*
 * Pull the runtime into the module as LLVM IR before optimization so the
 * inliner can fold runtime primitives (Substring, StringConcat, ...) the way
 * the C backend's static-inline runtime is folded by gcc. The bitcode path is
 * taken from PGY_RUNTIME_BC or, failing that, the build-time PGY_RUNTIME_LIB_BC.
 * Every failure path (no path configured, file absent, parse or link error) is
 * a silent no-op that leaves the runtime as external calls, so a toolchain
 * without the prebuilt bitcode keeps working exactly as before.
 */
/* Turn a function definition into an external declaration by deleting its
 * body. Used to keep correctness-critical runtime out of the inlined bitcode
 * so calls resolve to the separately compiled runtime object instead. */
static void
llvm_strip_function_body(LLVMValueRef fn)
{
    LLVMBasicBlockRef bb;
    while ((bb = LLVMGetFirstBasicBlock(fn)) != NULL)
        LLVMDeleteBasicBlock(bb);
}

/*
 * The runtime bitcode is inlined for speed, but two families MUST NOT be folded
 * into the caller: fail-closed checked arithmetic (whose divide-by-zero and
 * INT_MIN/-1 guards -O3 would constant-fold away on literal operands) and the
 * exported panic entrypoints (whose inlined copies mis-lower stderr/abort and
 * crash with an access violation instead of printing and aborting). Stripping
 * their bodies before linking leaves external declarations, so they resolve to
 * the gcc-built runtime object, identical to the C backend, which never folds
 * its separately compiled runtime. Hot primitives such as Substring and
 * StringConcat are untouched and still inline.
 *
 * Static-inline pgy_runtime_panic_emit is excluded from that strip policy. It
 * is not an external ABI symbol, so its body must stay in bitcode when stale
 * local bitcode still references it.
 */
static void
llvm_exclude_critical_runtime_from_bitcode(LLVMGenCtx *ctx,
                                          LLVMModuleRef runtime_module)
{
    /* Stateful runtime storage has one definition owner: the separately
     * linked runtime object.  Bitcode is an optimization consumer, so keep
     * external globals as declarations while retaining internal constants
     * and function bodies that are safe to inline. */
    for (LLVMValueRef gv = LLVMGetFirstGlobal(runtime_module);
         gv != NULL; gv = LLVMGetNextGlobal(gv)) {
        if (LLVMGetLinkage(gv) == LLVMExternalLinkage
            && LLVMGetInitializer(gv) != NULL)
            LLVMSetInitializer(gv, NULL);
    }
    for (LLVMValueRef fn = LLVMGetFirstFunction(runtime_module);
         fn != NULL; fn = LLVMGetNextFunction(fn)) {
        const char *name = LLVMGetValueName(fn);
        if (!LLVMIsDeclaration(fn))
            llvm_runtime_definition_attrs_apply(
                LLVMGetModuleContext(runtime_module), fn);
        bool strip_noreturn = llvm_fn_never_returns(name);
        if (name != NULL && strcmp(name, "pgy_runtime_panic_emit") == 0)
            strip_noreturn = false;
        /* Only external symbols may be stripped: replacing a static
         * (internal-linkage) body with a declaration cannot be resolved by
         * the linker against the runtime object and broke HashMap on the
         * LLVM backend once (pgy_map_grow_raw_export). Enforce that
         * structurally here instead of relying on predicate discipline
         * alone (docs/189 C5). */
        if (LLVMGetLinkage(fn) != LLVMExternalLinkage)
            continue;
        if (!LLVMIsDeclaration(fn)
            && (!llvm_runtime_bitcode_has_direct_abi(
                    LLVMGetNamedFunction(ctx->module, name), fn)
                || llvm_fn_is_checked_arith(name)
                || llvm_fn_is_lifecycle_runtime(name)
                || llvm_fn_is_capability_runtime(name)
                || llvm_fn_is_budget_runtime(name)
                || llvm_fn_requires_external_bounds_guard(name)
                || llvm_fn_is_stateful_runtime(name)
                || strip_noreturn))
            llvm_strip_function_body(fn);
    }
}

static void
llvm_link_runtime_bitcode(LLVMGenCtx *ctx)
{
    const char *bc_path;
    LLVMMemoryBufferRef buffer = NULL;
    LLVMModuleRef runtime_module = NULL;
    const char *layout;
    char *message = NULL;

    if (ctx == NULL || ctx->module == NULL)
        return;
    if (llvm_module_has_runtime_call_use(ctx, "pgy_exit"))
        return;

    bc_path = getenv("PGY_RUNTIME_BC");
#ifdef PGY_RUNTIME_LIB_BC
    if (bc_path == NULL || bc_path[0] == '\0')
        bc_path = PGY_RUNTIME_LIB_BC;
#endif
    if (bc_path == NULL || bc_path[0] == '\0')
        return;
    if (!llvm_runtime_bitcode_is_fresh(bc_path))
        return;

    if (LLVMCreateMemoryBufferWithContentsOfFile(bc_path, &buffer, &message)) {
        if (message != NULL)
            LLVMDisposeMessage(message);
        return;
    }

    /* Parse takes ownership of the buffer on both success and failure. */
    if (LLVMParseIRInContext(ctx->context, buffer, &runtime_module, &message)) {
        if (message != NULL)
            LLVMDisposeMessage(message);
        return;
    }

    LLVMSetTarget(runtime_module, LLVMGetTarget(ctx->module));
    layout = LLVMGetDataLayoutStr(ctx->module);
    if (layout != NULL)
        LLVMSetDataLayout(runtime_module, layout);

    llvm_exclude_critical_runtime_from_bitcode(ctx, runtime_module);

    /* Link consumes runtime_module. The internalize pass below then gives the
     * merged definitions internal linkage so the inliner can fold and the dead
     * remainder is stripped. */
    LLVMLinkModules2(ctx->module, runtime_module);
}

static bool
llvm_fold_proven_integer_divisors(LLVMGenCtx *ctx)
{
    static const char *const names[] = {
        "pgy_checked_div_i32_export", "pgy_checked_mod_i32_export"
    };
    bool changed = false;
    LLVMBuilderRef builder = LLVMCreateBuilderInContext(ctx->context);
    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
        const LLVMFuncEntry *entry = llvm_lookup_function(ctx, names[i]);
        LLVMValueRef fn = LLVMGetNamedFunction(ctx->module, names[i]);
        if (entry == NULL || !entry->runtime_entrypoint || fn == NULL)
            continue;
        for (LLVMUseRef use = LLVMGetFirstUse(fn); use != NULL;) {
            LLVMUseRef next = LLVMGetNextUse(use);
            LLVMValueRef call = LLVMGetUser(use);
            if (LLVMIsACallInst(call) && LLVMGetCalledValue(call) == fn
                && LLVMGetNumArgOperands(call) == 2) {
                LLVMValueRef rhs = LLVMGetOperand(call, 1);
                if (LLVMTypeOf(rhs) == ctx->type_i32 && LLVMIsAConstantInt(rhs)
                    && pgy_codegen_i32_divisor_is_safe(LLVMConstIntGetSExtValue(rhs))) {
                    LLVMValueRef lhs = LLVMGetOperand(call, 0);
                    LLVMPositionBuilderBefore(builder, call);
                    LLVMValueRef result = i == 0
                        ? LLVMBuildSDiv(builder, lhs, rhs, "proved.div")
                        : LLVMBuildSRem(builder, lhs, rhs, "proved.mod");
                    LLVMReplaceAllUsesWith(call, result);
                    LLVMInstructionEraseFromParent(call);
                    changed = true;
                }
            }
            use = next;
        }
    }
    LLVMDisposeBuilder(builder);
    return changed;
}

LLVMGenResult *
llvm_run_optimization(LLVMGenCtx *ctx, LLVMTargetMachineRef machine,
                      const char *triple, bool release_opt)
{
    llvm_apply_target_machine(ctx, machine, triple);
    llvm_link_runtime_bitcode(ctx);

    unsigned noinline_kind = LLVMGetEnumAttributeKindForName("noinline", 8);
    unsigned optnone_kind = LLVMGetEnumAttributeKindForName("optnone", 7);
    size_t defined_function_count = 0;
    for (LLVMValueRef fn = LLVMGetFirstFunction(ctx->module);
         fn != NULL; fn = LLVMGetNextFunction(fn)) {
        const char *fn_name = LLVMGetValueName(fn);
        /* Runtime attribute facts belong to the runtime entrypoints the
         * registry declared, which are still declarations here: the linker
         * stripped the bodies of the noreturn ones, and the bodies it kept
         * carry their own C attributes. Every other declaration (a user
         * extern "c" function, a libc symbol from the runtime bitcode) gets
         * none, whatever its name. A user function is noreturn only by its
         * declared Never type (llvm_decl.c). */
        if (LLVMIsDeclaration(fn)) {
            const LLVMFuncEntry *entry = llvm_lookup_function(ctx, fn_name);
            if (entry != NULL && entry->runtime_entrypoint)
                llvm_runtime_entrypoint_attrs_apply(ctx->context, fn);
            continue;
        }
        defined_function_count++;
        /* InstCombine's one-iteration fixpoint check is a pass-quality
         * assertion: on a large generated function (SemanticEffectMaskJoin
         * in the self-host sources) it aborts the whole compiler with "did not
         * reach a fixpoint", although the IR it leaves is correct. LLVM names
         * this attribute as the way to keep the check off per function. */
        LLVMAddAttributeAtIndex(fn, LLVMAttributeFunctionIndex,
            LLVMCreateStringAttribute(ctx->context,
                "instcombine-no-verify-fixpoint", 30, "", 0));
        /* Keep fail-closed checked arithmetic out of the inliner/folder so its
         * overflow and divide-by-zero guards survive optimization. optnone
         * implies (and requires) noinline and excludes the body from IPA. */
        if (llvm_fn_is_checked_arith(fn_name)) {
            llvm_add_fn_attr(ctx, fn, noinline_kind);
            llvm_add_fn_attr(ctx, fn, optnone_kind);
        }
        if (llvm_function_returns_large_aggregate(ctx, fn))
            llvm_add_fn_attr(ctx, fn, noinline_kind);
        if (fn_name != NULL && strcmp(fn_name, "main") == 0)
            continue;
        LLVMSetLinkage(fn, LLVMInternalLinkage);
    }

    LLVMPassBuilderOptionsRef options = LLVMCreatePassBuilderOptions();
    if (options == NULL)
        return llvm_result_error("Cannot create LLVM optimization options");
    const char *pipeline = release_opt
        ? "default<O3>,function(loop-unroll<O3;full-unroll-max=8;no-partial;no-runtime;no-peeling;no-upperbound>,instcombine,simplifycfg)" :
        defined_function_count >= PGY_LLVM_LARGE_MODULE_FUNCTIONS ?
            "globaldce,function(mem2reg)" : "default<O2>";
    llvm_debug_stage(pipeline);
    /* Bound partial/runtime code expansion while retaining small full unrolls
     * whose constants can remove work. Vectorization remains enabled. */
    LLVMPassBuilderOptionsSetLoopUnrolling(options, false);
    LLVMErrorRef err = LLVMRunPasses(ctx->module, pipeline, machine, options);
    /* Reuse the existing safe-divisor policy after LLVM exposes constants.
     * Zero, -1 and unknown divisors keep their original checked runtime call. */
    if (err == NULL && release_opt && llvm_fold_proven_integer_divisors(ctx))
        err = LLVMRunPasses(ctx->module,
            "function(instcombine,simplifycfg),globaldce", machine, options);
    LLVMDisposePassBuilderOptions(options);
    if (err != NULL) {
        char *msg = LLVMGetErrorMessage(err);
        LLVMGenResult *result = llvm_result_error_fmt("LLVM optimization failed: %s",
            msg != NULL ? msg : "unknown pass error");
        if (msg != NULL)
            LLVMDisposeErrorMessage(msg);
        return result;
    }
    return NULL;
}

#endif
