#ifdef PGY_LLVM_ENABLED

#include "llvm_api_shared.h"

static LLVMGenResult *
llvm_codegen_mir_only(const MIRProgram *mir,
                      const PgyVerifiedProjectionPlanRow *projection_plan,
                      const PgyVerifiedParallelCapturePlan *parallel_capture_plan,
                      const PgySpawnLanePlan *spawn_lane_plan,
                      const PgyRegionPlan *region_plan,
                      const MIRCollectionEffectEvidenceReceipt *collection_effect_receipt,
                      const char *module_name)
{
    llvm_debug_stage("codegen_with_mir:ctx_create");
    LLVMGenCtx *ctx = llvm_ctx_create(module_name);
    LLVMGenResult *verify_result;

    if (ctx == NULL)
        return llvm_result_error("Out of memory");

    ctx->mir = mir;
    ctx->projection_plan = projection_plan;
    ctx->parallel_capture_plan = parallel_capture_plan;
    ctx->spawn_lane_plan = spawn_lane_plan;
    ctx->region_plan = region_plan;
    if (collection_effect_receipt != NULL) {
        if (!mir_collection_effect_evidence_receipt_current(
                collection_effect_receipt, mir)) {
            llvm_ctx_destroy(ctx);
            return llvm_result_error(
                "LLVM backend: current collection-effect evidence receipt required");
        }
        ctx->collection_effect_receipt = *collection_effect_receipt;
    }
    if (spawn_lane_plan == NULL || !spawn_lane_plan->verified
        || spawn_lane_plan->revision != PGY_SPAWN_LANE_PLAN_REVISION) {
        llvm_ctx_destroy(ctx);
        return llvm_result_error(
            "LLVM backend: verified spawn-lane plan required");
    }
    if (parallel_capture_plan == NULL
        || !pgy_verified_parallel_capture_plan_identity_ready(
               parallel_capture_plan)) {
        llvm_ctx_destroy(ctx);
        return llvm_result_error(
            "LLVM backend: verified parallel-capture plan required");
    }

    llvm_debug_stage("codegen_with_mir:validate_mir");
    verify_result = llvm_validate_mir_for_codegen(
        mir, &ctx->collection_effect_receipt);
    if (verify_result != NULL) {
        llvm_ctx_destroy(ctx);
        return verify_result;
    }
    if (!llvm_apply_intent_observability_projection_plan(ctx)) {
        LLVMGenResult *res = llvm_result_from_ctx_error(ctx);
        llvm_ctx_destroy(ctx);
        return res;
    }
    llvm_debug_stage("codegen_with_mir:emit_program_from_mir");
    if (!llvm_emit_program_from_mir(mir, ctx)) {
        LLVMGenResult *res = llvm_result_from_ctx_error(ctx);
        llvm_ctx_destroy(ctx);
        return res;
    }

    if (ctx->has_error) {
        LLVMGenResult *res = llvm_result_from_ctx_error(ctx);
        llvm_ctx_destroy(ctx);
        return res;
    }

    llvm_debug_stage("codegen_with_mir:verify");
    verify_result = llvm_verify_module_result(ctx);
    if (verify_result != NULL) {
        llvm_ctx_destroy(ctx);
        return verify_result;
    }

    {
        llvm_debug_stage("codegen_with_mir:print_module");
        char *ir = LLVMPrintModuleToString(ctx->module);
        char *ir_copy = pergyra_strdup(ir);
        LLVMGenResult *res;
        LLVMDisposeMessage(ir);

        res = llvm_result_success(ir_copy);
        if (res != NULL)
            res->uses_intent_observability = ctx->uses_intent_observability;
        llvm_debug_stage("codegen_with_mir:ctx_destroy");
        llvm_ctx_destroy(ctx);
        llvm_debug_stage("codegen_with_mir:return");
        return res;
    }
}

LLVMGenResult *
llvm_codegen_from_mir(const MIRProgram *mir, const char *module_name)
{
    return llvm_codegen_mir_only(
        mir, NULL, NULL, NULL, NULL, NULL, module_name);
}

LLVMGenResult *
llvm_codegen_from_mir_with_projection_plan(
    const MIRProgram *mir,
    const PgyVerifiedProjectionPlanRow *projection_plan,
    const PgySpawnLanePlan *spawn_lane_plan,
    const char *module_name)
{
    return llvm_codegen_mir_only(mir, projection_plan, NULL,
                                 spawn_lane_plan, NULL, NULL, module_name);
}

LLVMGenResult *
llvm_codegen_from_mir_with_projection_plans(
    const MIRProgram *mir,
    const PgyVerifiedProjectionPlanRow *projection_plan,
    const PgyVerifiedParallelCapturePlan *parallel_capture_plan,
    const PgySpawnLanePlan *spawn_lane_plan,
    const PgyRegionPlan *region_plan,
    const MIRCollectionEffectEvidenceReceipt *collection_effect_receipt,
    const char *module_name)
{
    return llvm_codegen_mir_only(mir, projection_plan, parallel_capture_plan,
                                 spawn_lane_plan, region_plan,
                                 collection_effect_receipt, module_name);
}

/* Debug view of the object path: write the module to the file the named
 * environment variable gives. PGY_LLVM_DUMP_OBJ_IR is the module before
 * optimization; PGY_LLVM_DUMP_OPT_IR is the one the object is emitted from. */
static void
llvm_debug_dump_module_ir(LLVMGenCtx *ctx, const char *env_name)
{
    const char *dump_path = getenv(env_name);
    char *ir;
    FILE *fp;

    if (dump_path == NULL)
        return;
    fp = fopen(dump_path, "w");
    if (fp == NULL) {
        fprintf(stderr, "pgy: %s could not open '%s'\n", env_name, dump_path);
        return;
    }
    ir = LLVMPrintModuleToString(ctx->module);
    fputs(ir, fp);
    fclose(fp);
    LLVMDisposeMessage(ir);
}

static LLVMGenResult *
llvm_codegen_to_object_core(const MIRProgram *mir,
                            const PgyVerifiedProjectionPlanRow *projection_plan,
                            const PgyVerifiedParallelCapturePlan *parallel_capture_plan,
                            const PgySpawnLanePlan *spawn_lane_plan,
                            const PgyRegionPlan *region_plan,
                            const MIRCollectionEffectEvidenceReceipt *collection_effect_receipt,
                            const char *module_name,
                            const char *output_path,
                            bool release_opt)
{
    llvm_debug_stage("codegen_to_object:ctx_create");
    LLVMGenCtx *ctx = llvm_ctx_create(module_name);
    LLVMGenResult *verify_result;
    char *triple = NULL;
    char *cpu = NULL;
    char *features = NULL;
    LLVMTargetMachineRef machine;

    if (ctx == NULL)
        return llvm_result_error("Out of memory");

    ctx->mir = mir;
    ctx->projection_plan = projection_plan;
    ctx->parallel_capture_plan = parallel_capture_plan;
    ctx->spawn_lane_plan = spawn_lane_plan;
    ctx->region_plan = region_plan;
    if (collection_effect_receipt != NULL) {
        if (!mir_collection_effect_evidence_receipt_current(
                collection_effect_receipt, mir)) {
            llvm_ctx_destroy(ctx);
            return llvm_result_error(
                "LLVM backend: current collection-effect evidence receipt required");
        }
        ctx->collection_effect_receipt = *collection_effect_receipt;
    }
    if (spawn_lane_plan == NULL || !spawn_lane_plan->verified
        || spawn_lane_plan->revision != PGY_SPAWN_LANE_PLAN_REVISION) {
        llvm_ctx_destroy(ctx);
        return llvm_result_error(
            "LLVM backend: verified spawn-lane plan required");
    }
    if (parallel_capture_plan == NULL
        || !pgy_verified_parallel_capture_plan_identity_ready(
               parallel_capture_plan)) {
        llvm_ctx_destroy(ctx);
        return llvm_result_error(
            "LLVM backend: verified parallel-capture plan required");
    }

    llvm_debug_stage("codegen_to_object:validate_mir");
    verify_result = llvm_validate_mir_for_codegen(
        mir, &ctx->collection_effect_receipt);
    if (verify_result != NULL) {
        llvm_ctx_destroy(ctx);
        return verify_result;
    }
    if (!llvm_apply_intent_observability_projection_plan(ctx)) {
        LLVMGenResult *res = llvm_result_from_ctx_error(ctx);
        llvm_ctx_destroy(ctx);
        return res;
    }
    llvm_debug_stage("codegen_to_object:emit_program_from_mir");
    if (!llvm_emit_program_from_mir(mir, ctx)) {
        LLVMGenResult *res = llvm_result_from_ctx_error(ctx);
        llvm_ctx_destroy(ctx);
        return res;
    }

    if (ctx->has_error) {
        LLVMGenResult *res = llvm_result_from_ctx_error(ctx);
        llvm_ctx_destroy(ctx);
        return res;
    }

    llvm_debug_stage("codegen_to_object:verify");
    verify_result = llvm_verify_module_result(ctx);
    if (verify_result != NULL) {
        llvm_ctx_destroy(ctx);
        return verify_result;
    }

    llvm_debug_dump_module_ir(ctx, "PGY_LLVM_DUMP_OBJ_IR");

    llvm_debug_stage("codegen_to_object:create_machine");
    machine = llvm_create_host_machine(release_opt, &triple, &cpu, &features);
    if (machine == NULL) {
        LLVMGenResult *res = llvm_result_error("Cannot create LLVM target machine");
        llvm_ctx_destroy(ctx);
        return res;
    }

    llvm_debug_stage("codegen_to_object:optimize");
    verify_result = llvm_run_optimization(ctx, machine, triple, release_opt);
    if (verify_result != NULL) {
        LLVMDisposeTargetMachine(machine);
        if (triple != NULL) LLVMDisposeMessage(triple);
        if (cpu != NULL) LLVMDisposeMessage(cpu);
        if (features != NULL) LLVMDisposeMessage(features);
        llvm_ctx_destroy(ctx);
        return verify_result;
    }
    llvm_apply_target_machine(ctx, machine, triple);
    /* The module the object is emitted from, runtime attributes included. */
    llvm_debug_dump_module_ir(ctx, "PGY_LLVM_DUMP_OPT_IR");

    {
        char *emit_error = NULL;
        llvm_debug_stage("codegen_to_object:emit_file");
        if (LLVMTargetMachineEmitToFile(machine, ctx->module,
                                        (char *)output_path,
                                        LLVMObjectFile, &emit_error)) {
            LLVMGenResult *res;
            res = llvm_result_error_fmt("Object emit failed: %s",
                emit_error != NULL ? emit_error : "(unknown)");
            LLVMDisposeMessage(emit_error);
            LLVMDisposeTargetMachine(machine);
            if (triple != NULL)
                LLVMDisposeMessage(triple);
            if (cpu != NULL)
                LLVMDisposeMessage(cpu);
            if (features != NULL)
                LLVMDisposeMessage(features);
            llvm_ctx_destroy(ctx);
            return res;
        }
    }

    llvm_debug_stage("codegen_to_object:dispose_machine");
    LLVMDisposeTargetMachine(machine);
    if (triple != NULL)
        LLVMDisposeMessage(triple);
    if (cpu != NULL)
        LLVMDisposeMessage(cpu);
    if (features != NULL)
        LLVMDisposeMessage(features);

    {
        LLVMGenResult *res = llvm_result_success(NULL);
        if (res != NULL)
            res->uses_intent_observability = ctx->uses_intent_observability;
        llvm_debug_stage("codegen_to_object:ctx_destroy");
        llvm_ctx_destroy(ctx);
        llvm_debug_stage("codegen_to_object:return");
        return res;
    }
}

LLVMGenResult *
llvm_codegen_to_object_from_mir(const MIRProgram *mir,
                                const char *module_name,
                                const char *output_path,
                                bool release_opt)
{
    return llvm_codegen_to_object_core(mir, NULL, NULL, NULL, NULL, NULL, module_name,
                                       output_path, release_opt);
}

LLVMGenResult *
llvm_codegen_to_object_from_mir_with_projection_plan(
                                         const MIRProgram *mir,
                                         const PgyVerifiedProjectionPlanRow *projection_plan,
                                         const PgySpawnLanePlan *spawn_lane_plan,
                                         const char *module_name,
                                         const char *output_path,
                                         bool release_opt)
{
    return llvm_codegen_to_object_core(mir, projection_plan, NULL,
                                       spawn_lane_plan, NULL, NULL, module_name,
                                       output_path, release_opt);
}

LLVMGenResult *
llvm_codegen_to_object_from_mir_with_projection_plans(
                                         const MIRProgram *mir,
                                         const PgyVerifiedProjectionPlanRow *projection_plan,
    const PgyVerifiedParallelCapturePlan *parallel_capture_plan,
    const PgySpawnLanePlan *spawn_lane_plan,
    const PgyRegionPlan *region_plan,
    const MIRCollectionEffectEvidenceReceipt *collection_effect_receipt,
    const char *module_name,
                                         const char *output_path,
                                         bool release_opt)
{
    return llvm_codegen_to_object_core(mir, projection_plan,
                                       parallel_capture_plan,
                                       spawn_lane_plan, region_plan,
                                       collection_effect_receipt, module_name,
                                       output_path, release_opt);
}

void
llvm_gen_result_destroy(LLVMGenResult *res)
{
    if (res == NULL)
        return;

    pgy_arena_destroy(&res->owned_arena);
    free(res);
}


#endif
