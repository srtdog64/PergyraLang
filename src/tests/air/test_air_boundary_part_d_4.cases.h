static bool
test_air_late_evidence_keeps_original_program_identity(void)
{
    const char *sources[2] = {
        "func Main()->Void{Log(ReadFile(\"original-a.txt\"));}",
        "func Main()->Void{Log(ReadFile(\"original-b.txt\"));}"
    };
    const char *fault_names[] = {
        "foreign semantic", "semantic root relabeled", "missing semantic",
        "foreign MIR", "MIR source relabeled", "missing MIR snapshot", "missing MIR source"
    };
    Lexer *lexers[2] = {NULL, NULL};
    Parser *parsers[2] = {NULL, NULL};
    ASTNode *programs[2] = {NULL, NULL};
    SemanticResult *sems[2] = {NULL, NULL};
    HIRProgram *hirs[2] = {NULL, NULL};
    DIRProgram *dirs[2] = {NULL, NULL};
    RIRProgram *rirs[2] = {NULL, NULL};
    MIRProgram *mirs[2] = {NULL, NULL};
    AIRProgram *air = NULL;
    char *error = NULL;
    bool setup = true, baselines = true, faults = true, query_faults = true;
    for (size_t i = 0; i < 2; i++) {
        lexers[i] = lexer_create(sources[i]);
        parsers[i] = parser_create(lexers[i]);
        programs[i] = parser_parse_program(parsers[i]);
        if (programs[i] == NULL || parser_has_error(parsers[i])) { setup = false; break; }
        sems[i] = semantic_analyze(programs[i]);
        if (sems[i] == NULL || !sems[i]->success) { setup = false; break; }
        HIRSemanticProjectionFailure failure = HIR_SEMANTIC_PROJECTION_NONE;
        hirs[i] = hir_lower_with_semantic_facts(sems[i], &failure, &error);
        if (hirs[i] == NULL) { setup = false; break; }
        dirs[i] = dir_lower_with_hir_facts(sems[i]->annotated_ast, hirs[i], &error);
        rirs[i] = rir_lower(sems[i]->annotated_ast, &error);
        if (dirs[i] == NULL || rirs[i] == NULL ||
            !rir_enrich_with_hir_flow(rirs[i], hirs[i], &error)) { setup = false; break; }
        MIRLowerRequest request;
        mir_lower_request_init(&request, hirs[i], rirs[i], sems[i]);
        mir_lower_request_bind_dir(&request, dirs[i]);
        mirs[i] = mir_lower(&request, &error);
        if (mirs[i] == NULL) { setup = false; break; }
        air = air_synthesize(hirs[i], dirs[i], rirs[i], NULL, &error);
        bool own = air != NULL && air_source_program_current(air, programs[i]) &&
            air_mir_source_current(air, mirs[i]) &&
            air_collect_dag_evidence(air, sems[i], &error) &&
            air_collect_mir_evidence(air, mirs[i], &error) &&
            air_verify(air, NULL, &error) && air_drift_count(air) == 0;
        baselines = baselines && own;
        printf("late AIR original pair %zu: MIR=%d own=%d\n", i, mirs[i] != NULL, own);
        air_destroy(air); air = NULL;
        free(error); error = NULL;
    }
    if (!setup || !baselines) goto late_cleanup;
    setup = programs[0] != programs[1] &&
        ast_node_stable_id(programs[0]) != 0 &&
        ast_node_stable_id(programs[0]) == ast_node_stable_id(programs[1]);
    if (!setup) goto late_cleanup;
    for (size_t f = 0; f < sizeof(fault_names) / sizeof(fault_names[0]); f++) {
        air = air_synthesize(hirs[0], dirs[0], rirs[0], NULL, &error);
        if (air == NULL) { faults = false; break; }
        size_t evidence = air->evidence_count;
        AIREvidenceNode *nodes = air->evidence_nodes;
        size_t metadata = air->dag_metadata_evidence_count;
        uint32_t capabilities = air->program_capabilities;
        bool started = air->mir_evidence_collection_started;
        bool bound = air->mir_evidence_bound;
        bool certificate = air->verification_certificate_valid;
        uint64_t certificate_id = air->verification_certificate_fingerprint;
        ASTNode *semantic_root = sems[1]->annotated_ast;
        const ASTNode *mir_source = mirs[f == 4 ? 1 : 0]->collection_effect_source_program;
        struct PgyCollectionEffectSnapshot *mir_snapshot = mirs[0]->collection_effect_snapshot;
        if (f == 1) sems[1]->annotated_ast = programs[0];
        if (f == 4) mirs[1]->collection_effect_source_program = programs[0];
        if (f == 5) mirs[0]->collection_effect_snapshot = NULL;
        if (f == 6) mirs[0]->collection_effect_source_program = NULL;
        bool mir_query = f < 3 ? false : air_mir_source_current(air, f < 5 ? mirs[1] : mirs[0]);
        bool collected = f < 3 ? air_collect_dag_evidence(air, f == 2 ? NULL : sems[1], &error) :
            air_collect_mir_evidence(air, f < 5 ? mirs[1] : mirs[0], &error);
        bool unchanged = air->evidence_count == evidence && air->evidence_nodes == nodes &&
            air->dag_metadata_evidence_count == metadata && air->program_capabilities == capabilities &&
            air->mir_evidence_collection_started == started && air->mir_evidence_bound == bound &&
            air->verification_certificate_valid == certificate &&
            air->verification_certificate_fingerprint == certificate_id;
        bool no_regeneration = (f != 1 || sems[1]->annotated_ast == programs[0]) &&
            (f != 4 || mirs[1]->collection_effect_source_program == programs[0]) &&
            (f != 5 || mirs[0]->collection_effect_snapshot == NULL) &&
            (f != 6 || mirs[0]->collection_effect_source_program == NULL);
        sems[1]->annotated_ast = semantic_root;
        if (f == 4) mirs[1]->collection_effect_source_program = mir_source;
        if (f == 5) mirs[0]->collection_effect_snapshot = mir_snapshot;
        if (f == 6) mirs[0]->collection_effect_source_program = mir_source;
        free(error); error = NULL;
        /* Restore on this same AIR object: a failed import must not consume
           its one-shot slot or append any facts before the origin guard. */
        bool restored = air_collect_dag_evidence(air, sems[0], &error) &&
            air_collect_mir_evidence(air, mirs[0], &error) &&
            air_verify(air, NULL, &error) && air_drift_count(air) == 0;
        printf("late AIR %s: MIR-query=%d collected=%d unchanged=%d no-regeneration=%d same-object-restore=%d\n",
               fault_names[f], mir_query, collected, unchanged, no_regeneration, restored);
        faults = faults && !mir_query && !collected && unchanged && no_regeneration && restored;
        air_destroy(air); air = NULL;
        free(error); error = NULL;
    }
    air = air_synthesize(hirs[0], dirs[0], rirs[0], NULL, &error);
    AIRProgram *foreign = air_synthesize(hirs[1], dirs[1], rirs[1], NULL, &error);
    if (air == NULL || foreign == NULL) query_faults = false;
    if (air != NULL && foreign != NULL) {
        AIRSourceOriginWitness *origin = air->source_origin;
        uint32_t source_id = air->source_program_syntax_id;
        for (size_t f = 0; f < 3; f++) {
            if (f == 0) air->source_origin = NULL;
            if (f == 1) air->source_origin = foreign->source_origin;
            if (f == 2) air->source_program_syntax_id = source_id + 1;
            bool denied = !air_source_program_current(air, programs[0]);
            bool untouched = air->source_origin == (f == 0 ? NULL : f == 1 ? foreign->source_origin : origin) &&
                air->source_program_syntax_id == (f == 2 ? source_id + 1 : source_id);
            air->source_origin = origin;
            air->source_program_syntax_id = source_id;
            bool restored = air_source_program_current(air, programs[0]);
            printf("late AIR origin fault %zu: denied=%d unchanged=%d restore=%d\n",
                   f, denied, untouched, restored);
            query_faults = query_faults && denied && untouched && restored;
        }
        AIRProgram detached = *air;
        query_faults = query_faults && !air_source_program_current(&detached, programs[0]) &&
            air_source_program_current(air, programs[0]) &&
            !air_source_program_current(air, programs[1]);

        bool certified = air_collect_dag_evidence(air, sems[0], &error) &&
            air_collect_mir_evidence(air, mirs[0], &error) && air_verify(air, NULL, &error) &&
            pgy_air_evidence_certificate_ready(air, NULL);
        const char *plan_error = NULL;
        PgyVerifiedProjectionPlanRow projection = {0};
        PgyVerifiedParallelCapturePlan parallel = {0};
        bool own_plans = certified &&
            pgy_verified_projection_plan_intent_observability_with_air(
                air, mirs[0], PGY_PROJECTION_TARGET_C, &projection, &plan_error) &&
            pgy_verified_parallel_capture_plan_from_air(air, mirs[0], &parallel, &plan_error);
        pgy_verified_parallel_capture_plan_dispose(&parallel);
        bool foreign_projection = pgy_verified_projection_plan_intent_observability_with_air(
            air, mirs[1], PGY_PROJECTION_TARGET_C, &projection, &plan_error);
        bool foreign_parallel = pgy_verified_parallel_capture_plan_from_air(
            air, mirs[1], &parallel, &plan_error);
        pgy_verified_parallel_capture_plan_dispose(&parallel);
        bool plan_restore = pgy_air_evidence_certificate_ready(air, NULL) &&
            pgy_verified_projection_plan_intent_observability_with_air(
                air, mirs[0], PGY_PROJECTION_TARGET_C, &projection, &plan_error) &&
            pgy_verified_parallel_capture_plan_from_air(air, mirs[0], &parallel, &plan_error);
        pgy_verified_parallel_capture_plan_dispose(&parallel);
        printf("late AIR planners: certified=%d own=%d foreign-C=%d foreign-parallel=%d restore=%d\n",
               certified, own_plans, foreign_projection, foreign_parallel, plan_restore);
        query_faults = query_faults && certified && own_plans &&
            !foreign_projection && !foreign_parallel && plan_restore;
        uint64_t original_certificate = air->verification_certificate_fingerprint;
        bool original_certificate_valid = air->verification_certificate_valid;
        const char *certificate_faults[] = {
            "missing certificate", "missing origin", "foreign origin", "changed source ID"
        };
        for (size_t f = 0; certified && f < 4; f++) {
            if (f == 0) air->verification_certificate_valid = false;
            if (f == 1) air->source_origin = NULL;
            if (f == 2) air->source_origin = foreign->source_origin;
            if (f == 3) air->source_program_syntax_id = source_id + 1;
            bool ready = pgy_air_evidence_certificate_ready(air, NULL);
            bool projected = pgy_verified_projection_plan_intent_observability_with_air(
                air, mirs[0], PGY_PROJECTION_TARGET_C, &projection, &plan_error);
            bool parallel_ready = pgy_verified_parallel_capture_plan_from_air(
                air, mirs[0], &parallel, &plan_error);
            pgy_verified_parallel_capture_plan_dispose(&parallel);
            bool unchanged = air->source_origin ==
                    (f == 1 ? NULL : f == 2 ? foreign->source_origin : origin) &&
                air->source_program_syntax_id == (f == 3 ? source_id + 1 : source_id) &&
                air->verification_certificate_valid == (f == 0 ? false : original_certificate_valid) &&
                air->verification_certificate_fingerprint == original_certificate;
            air->source_origin = origin;
            air->source_program_syntax_id = source_id;
            air->verification_certificate_valid = original_certificate_valid;
            bool restored = pgy_air_evidence_certificate_ready(air, NULL) &&
                pgy_verified_projection_plan_intent_observability_with_air(
                    air, mirs[0], PGY_PROJECTION_TARGET_C, &projection, &plan_error) &&
                pgy_verified_parallel_capture_plan_from_air(air, mirs[0], &parallel, &plan_error);
            pgy_verified_parallel_capture_plan_dispose(&parallel);
            printf("late AIR certificate %s: ready=%d C=%d parallel=%d unchanged=%d restore=%d\n",
                   certificate_faults[f], ready, projected, parallel_ready, unchanged, restored);
            query_faults = query_faults && !ready && !projected && !parallel_ready && unchanged && restored;
        }
    }
    air_destroy(foreign);
late_cleanup:
    printf("late AIR original program: setup=%d baselines=%d collectors=%d queries=%d\n",
           setup, baselines, faults, query_faults);
    air_destroy(air);
    free(error);
    for (size_t i = 0; i < 2; i++) {
        mir_destroy(mirs[i]);
        rir_destroy(rirs[i]);
        dir_destroy(dirs[i]);
        hir_destroy(hirs[i]);
        semantic_result_destroy(sems[i]);
        ast_destroy(programs[i]);
        parser_destroy(parsers[i]);
        lexer_destroy(lexers[i]);
    }
    return setup && baselines && faults && query_faults;
}

static bool
test_air_post_certificate_mir_inventory_remains_current(void)
{
    const char *source =
        "func Main() -> Void {\n"
        "    let ch: Channel<Int> = Channel(1);\n"
        "    var x: Int = 1;\n"
        "    var seen: Int = -1;\n"
        "    parallel {\n"
        "        { x = x + 41; ch <- 1; }\n"
        "        { let go: Int = <- ch; seen = x + go - go; }\n"
        "    }\n"
        "}\n";
    const char *fault_names[] = {
        "instruction kind", "instruction source ID", "observability flag",
        "capture count", "capture row name", "capture row kind",
        "capture row writer task", "missing binding token",
        "collection not started", "collection not bound",
        "routine count exceeds storage", "instruction count exceeds storage",
        "missing capture boundary storage", "missing capture row storage",
        "capture boundary count exceeds storage",
        "capture row count exceeds storage"
    };
    Lexer *lexer = lexer_create(source);
    Parser *parser = lexer != NULL ? parser_create(lexer) : NULL;
    ASTNode *program = parser != NULL ? parser_parse_program(parser) : NULL;
    SemanticResult *sem = NULL;
    HIRProgram *hir = NULL;
    DIRProgram *dir = NULL;
    RIRProgram *rir = NULL;
    MIRProgram *mir = NULL;
    AIRProgram *air = NULL;
    MIRInstruction *instruction = NULL;
    MIRBasicBlock *instruction_block = NULL;
    MIRParallelCaptureBoundaryFact *boundary = NULL;
    MIRParallelCaptureDispositionRow *row = NULL;
    char *error = NULL;
    bool setup = program != NULL && !parser_has_error(parser);
    bool original = false;
    bool faults = true;

    if (setup) {
        sem = semantic_analyze(program);
        setup = sem != NULL && sem->success;
    }
    if (setup) {
        HIRSemanticProjectionFailure failure = HIR_SEMANTIC_PROJECTION_NONE;
        hir = hir_lower_with_semantic_facts(sem, &failure, &error);
        setup = hir != NULL;
    }
    if (setup) {
        dir = dir_lower_with_hir_facts(sem->annotated_ast, hir, &error);
        rir = rir_lower(sem->annotated_ast, &error);
        setup = dir != NULL && rir != NULL
            && rir_enrich_with_hir_flow(rir, hir, &error);
    }
    if (setup) {
        MIRLowerRequest request;
        mir_lower_request_init(&request, hir, rir, sem);
        mir_lower_request_bind_dir(&request, dir);
        mir = mir_lower(&request, &error);
        setup = mir != NULL;
    }
    if (setup) {
        air = air_synthesize(hir, dir, rir, NULL, &error);
        setup = air != NULL
            && air_collect_dag_evidence(air, sem, &error)
            && air_collect_mir_evidence(air, mir, &error)
            && air_verify(air, NULL, &error)
            && pgy_air_evidence_certificate_ready(air, NULL)
            && air_mir_source_current(air, mir)
            && air_mir_evidence_binding_current(air, mir);
    }
    if (setup && mir->parallel_capture_boundary_count == 1
        && mir->parallel_capture_boundaries != NULL) {
        boundary = &mir->parallel_capture_boundaries[0];
        if (boundary->sealed && boundary->task_count == 2
            && boundary->row_count == 1 && boundary->rows != NULL) {
            row = &boundary->rows[0];
            setup = row->name != NULL
                && row->kind == MIR_PARALLEL_CAPTURE_SNAPSHOT_COPY
                && row->writer_task == 0
                && mir_validate_parallel_capture_facts(mir, NULL);
        } else {
            setup = false;
        }
    } else {
        setup = false;
    }
    if (setup) {
        for (size_t r = 0; r < mir->routine_count && instruction == NULL; r++) {
            MIRRoutine *routine = &mir->routines[r];
            for (size_t b = 0; b < routine->block_count && instruction == NULL; b++) {
                MIRBasicBlock *block = &routine->blocks[b];
                for (size_t i = 0; i < block->instruction_count; i++) {
                    if (block->instructions[i].kind == MIR_INST_DEF
                        && block->instructions[i].source_stable_id != 0) {
                        instruction = &block->instructions[i];
                        instruction_block = block;
                        break;
                    }
                }
            }
        }
        setup = instruction != NULL && instruction_block != NULL
            && mir->routine_count > 0
            && mir->has_inventory_surface_usage_facts;
    }
    if (setup) {
        PgyVerifiedProjectionPlanRow projection = {0};
        PgyVerifiedParallelCapturePlan parallel = {0};
        const char *plan_error = NULL;
        original = pgy_verified_projection_plan_intent_observability_with_air(
                air, mir, PGY_PROJECTION_TARGET_C, &projection, &plan_error)
            && pgy_verified_projection_plan_intent_observability_with_air(
                air, mir, PGY_PROJECTION_TARGET_LLVM, &projection, &plan_error)
            && pgy_verified_parallel_capture_plan_from_air(
                air, mir, &parallel, &plan_error)
            && parallel.row_count == 1;
        pgy_verified_parallel_capture_plan_dispose(&parallel);
    }
    printf("post-certificate original: setup=%d C-LLVM-parallel=%d capture-row=%d\n",
           setup, original, row != NULL);
    if (setup && original) {
        MIRInstKind saved_kind = instruction->kind;
        uint32_t saved_instruction_id = instruction->source_stable_id;
        bool saved_observability = mir->inventory_uses_intent_observability_surface;
        size_t saved_capture_count = mir->parallel_capture_boundary_count;
        size_t saved_row_count = boundary->row_count;
        char *saved_name = row->name;
        MIRParallelCaptureDispositionKind saved_row_kind = row->kind;
        size_t saved_writer_task = row->writer_task;
        const ASTNode *saved_source = mir->collection_effect_source_program;
        struct PgyCollectionEffectSnapshot *saved_snapshot =
            mir->collection_effect_snapshot;
        uint64_t saved_certificate = air->verification_certificate_fingerprint;
        bool saved_certificate_valid = air->verification_certificate_valid;
        uint64_t saved_binding = air->mir_evidence_binding_fingerprint;
        bool saved_started = air->mir_evidence_collection_started;
        bool saved_bound = air->mir_evidence_bound;
        size_t saved_routine_capacity = mir->routine_capacity;
        size_t saved_instruction_capacity = instruction_block->instruction_capacity;
        MIRParallelCaptureBoundaryFact *saved_boundaries =
            mir->parallel_capture_boundaries;
        MIRParallelCaptureDispositionRow *saved_rows = boundary->rows;

        for (size_t f = 0; f < sizeof(fault_names) / sizeof(fault_names[0]); f++) {
            if (f == 0) instruction->kind = MIR_INST_STMT;
            if (f == 1) instruction->source_stable_id =
                saved_instruction_id == UINT32_MAX ? 1 : saved_instruction_id + 1;
            if (f == 2) mir->inventory_uses_intent_observability_surface =
                !saved_observability;
            if (f == 3) mir->parallel_capture_boundary_count = 0;
            if (f == 4) row->name = "renamed_capture";
            if (f == 5) row->kind = MIR_PARALLEL_CAPTURE_JOIN_READONLY;
            if (f == 6) row->writer_task = 1;
            if (f == 7) air->mir_evidence_binding_fingerprint = 0;
            if (f == 8) air->mir_evidence_collection_started = false;
            if (f == 9) air->mir_evidence_bound = false;
            if (f == 10) mir->routine_capacity = mir->routine_count - 1;
            if (f == 11) instruction_block->instruction_capacity =
                instruction_block->instruction_count - 1;
            if (f == 12) mir->parallel_capture_boundaries = NULL;
            if (f == 13) boundary->rows = NULL;
            if (f == 14) mir->parallel_capture_boundary_count =
                mir->parallel_capture_boundary_capacity + 1;
            if (f == 15) boundary->row_count = boundary->row_capacity + 1;

            bool valid_capture_shape = mir_validate_parallel_capture_facts(mir, NULL);
            bool binding_current = air_mir_evidence_binding_current(air, mir);
            bool certificate_ready = pgy_air_evidence_certificate_ready(air, NULL);
            PgyVerifiedProjectionPlanRow projection_c = {0};
            PgyVerifiedProjectionPlanRow projection_llvm = {0};
            PgyVerifiedParallelCapturePlan parallel = {0};
            projection_c.projection_plan_id = 71;
            projection_llvm.projection_plan_id = 73;
            parallel.revision = 79;
            parallel.row_count = 83;
            unsigned char original_projection_c[sizeof(projection_c)];
            unsigned char original_projection_llvm[sizeof(projection_llvm)];
            unsigned char original_parallel[sizeof(parallel)];
            memcpy(original_projection_c, &projection_c, sizeof(projection_c));
            memcpy(original_projection_llvm, &projection_llvm, sizeof(projection_llvm));
            memcpy(original_parallel, &parallel, sizeof(parallel));
            const char *plan_error = NULL;
            bool projected_c =
                pgy_verified_projection_plan_intent_observability_with_air(
                    air, mir, PGY_PROJECTION_TARGET_C, &projection_c, &plan_error);
            bool projected_llvm =
                pgy_verified_projection_plan_intent_observability_with_air(
                    air, mir, PGY_PROJECTION_TARGET_LLVM, &projection_llvm, &plan_error);
            bool captured = pgy_verified_parallel_capture_plan_from_air(
                air, mir, &parallel, &plan_error);
            bool outputs_unchanged =
                memcmp(&projection_c, original_projection_c, sizeof(projection_c)) == 0
                && memcmp(&projection_llvm, original_projection_llvm,
                          sizeof(projection_llvm)) == 0
                && memcmp(&parallel, original_parallel, sizeof(parallel)) == 0;
            if (captured)
                pgy_verified_parallel_capture_plan_dispose(&parallel);
            bool unchanged = mir->collection_effect_source_program == saved_source
                && mir->collection_effect_snapshot == saved_snapshot
                && air->verification_certificate_valid == saved_certificate_valid
                && air->verification_certificate_fingerprint == saved_certificate
                && (f >= 7 && f <= 9 ? !certificate_ready : certificate_ready)
                && ((f != 0 || instruction->kind == MIR_INST_STMT)
                    && (f != 1 || instruction->source_stable_id != saved_instruction_id)
                    && (f != 2 || mir->inventory_uses_intent_observability_surface
                        != saved_observability)
                    && (f != 3 || mir->parallel_capture_boundary_count == 0)
                    && (f != 4 || row->name != saved_name)
                    && (f != 5 || row->kind == MIR_PARALLEL_CAPTURE_JOIN_READONLY)
                    && (f != 6 || row->writer_task == 1)
                    && (f != 7 || air->mir_evidence_binding_fingerprint == 0)
                    && (f != 8 || !air->mir_evidence_collection_started)
                    && (f != 9 || !air->mir_evidence_bound)
                    && (f != 10 || mir->routine_capacity < mir->routine_count)
                    && (f != 11 || instruction_block->instruction_capacity
                        < instruction_block->instruction_count)
                    && (f != 12 || mir->parallel_capture_boundaries == NULL)
                    && (f != 13 || boundary->rows == NULL)
                    && (f != 14 || mir->parallel_capture_boundary_count
                        > mir->parallel_capture_boundary_capacity)
                    && (f != 15 || boundary->row_count
                        > boundary->row_capacity));

            instruction->kind = saved_kind;
            instruction->source_stable_id = saved_instruction_id;
            mir->inventory_uses_intent_observability_surface = saved_observability;
            mir->parallel_capture_boundary_count = saved_capture_count;
            boundary->row_count = saved_row_count;
            row->name = saved_name;
            row->kind = saved_row_kind;
            row->writer_task = saved_writer_task;
            air->mir_evidence_binding_fingerprint = saved_binding;
            air->mir_evidence_collection_started = saved_started;
            air->mir_evidence_bound = saved_bound;
            mir->routine_capacity = saved_routine_capacity;
            instruction_block->instruction_capacity = saved_instruction_capacity;
            mir->parallel_capture_boundaries = saved_boundaries;
            boundary->rows = saved_rows;

            PgyVerifiedProjectionPlanRow projection = {0};
            PgyVerifiedParallelCapturePlan restored_parallel = {0};
            bool restored = mir_validate_parallel_capture_facts(mir, NULL)
                && pgy_air_evidence_certificate_ready(air, NULL)
                && air_mir_evidence_binding_current(air, mir)
                && pgy_verified_projection_plan_intent_observability_with_air(
                    air, mir, PGY_PROJECTION_TARGET_C, &projection, &plan_error)
                && pgy_verified_projection_plan_intent_observability_with_air(
                    air, mir, PGY_PROJECTION_TARGET_LLVM, &projection, &plan_error)
                && pgy_verified_parallel_capture_plan_from_air(
                    air, mir, &restored_parallel, &plan_error)
                && restored_parallel.row_count == 1;
            pgy_verified_parallel_capture_plan_dispose(&restored_parallel);
            printf("post-certificate %s: valid-capture=%d binding=%d ready=%d C=%d LLVM=%d parallel=%d outputs=%d unchanged=%d restore=%d\n",
                   fault_names[f], valid_capture_shape, binding_current,
                   certificate_ready, projected_c, projected_llvm, captured,
                   outputs_unchanged, unchanged, restored);
            faults = faults && (f < 12 ? valid_capture_shape : !valid_capture_shape)
                && !binding_current && !projected_c && !projected_llvm
                && !captured && outputs_unchanged && unchanged && restored;
        }
    } else {
        faults = false;
    }
    air_destroy(air);
    free(error);
    mir_destroy(mir);
    rir_destroy(rir);
    dir_destroy(dir);
    hir_destroy(hir);
    semantic_result_destroy(sem);
    ast_destroy(program);
    parser_destroy(parser);
    lexer_destroy(lexer);
    return setup && original && faults;
}

static bool
test_air_synthesizes_stable_io_boundary_builtin_set(void)
{
    const char *io_names[] = {
        "FileClose",
        "FileExists",
        "FileOpen",
        "FileRead",
        "FileWrite",
        "ReadFile",
        "WriteFile",
        "Input",
        "ReadLine",
        "Now",
        "Sleep",
    };
    ASTNode intent_ast = { .line = 40, .column = 1 };
    ASTNode *step_ast = ast_create_intent_step("touch");
    DIRNode nodes[] = {
        { .id = 1, .kind = DIR_NODE_INTENT, .name = "ExternalEffect", .ast = &intent_ast },
    };
    DIRIntentStep steps[] = {
        { .index = 0, .name = "touch", .ast = step_ast },
    };
    DIRIntentInfo intents[] = {
        { .node_id = 1, .steps = steps, .step_count = 1 },
    };
    DIRProgram dir = {
        .nodes = nodes,
        .node_count = 1,
        .intents = intents,
        .intent_count = 1,
    };
    char *error = NULL;
    AIRProgram *air;
    bool ok = true;

    if (step_ast == NULL)
        return false;
    step_ast->line = 41;
    step_ast->column = 5;
    step_ast->data.intent_step.on_exprs =
        (ASTNode **)calloc(sizeof(io_names) / sizeof(io_names[0]), sizeof(ASTNode *));
    if (step_ast->data.intent_step.on_exprs == NULL) {
        ast_destroy(step_ast);
        return false;
    }
    step_ast->data.intent_step.on_expr_count = sizeof(io_names) / sizeof(io_names[0]);
    for (size_t i = 0; i < sizeof(io_names) / sizeof(io_names[0]); i++) {
        ASTNode *call = ast_create_call(ast_create_identifier(io_names[i]));
        if (call == NULL) {
            ast_destroy(step_ast);
            return false;
        }
        call->line = 42 + (int)i;
        call->column = 9;
        step_ast->data.intent_step.on_exprs[i] = call;
    }

    air = air_synthesize(NULL, &dir, NULL, NULL, &error);
    ok = air != NULL
        && air->intent_count == 1
        && air->boundary_count == sizeof(io_names) / sizeof(io_names[0]);
    if (ok) {
        for (size_t i = 0; i < air->boundary_count; i++) {
            ok = air->boundaries[i].kind == AIR_BOUNDARY_IO
                && air->boundaries[i].source_name != NULL
                && strcmp(air->boundaries[i].source_name, io_names[i]) == 0
                && air->boundaries[i].sync_class == AIR_SYNC_EITHER
                && air->boundaries[i].ast == step_ast->data.intent_step.on_exprs[i];
            if (!ok)
                break;
        }
    }
    air_destroy(air);
    free(error);
    ast_destroy(step_ast);
    return ok;
}
