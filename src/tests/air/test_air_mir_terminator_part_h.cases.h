static bool
test_air_collects_mir_terminator_evidence(void)
{
    AIRProgram *air = (AIRProgram *)calloc(1, sizeof(AIRProgram));
    MIRProgram mir;
    MIRRoutine routine;
    MIRBasicBlock blocks[2];
    MIRInstruction insts[2];
    char *error = NULL;
    bool ok;

    if (air == NULL)
        return false;

    memset(insts, 0, sizeof(insts));
    insts[0].kind = MIR_INST_BRANCH;
    insts[0].has_source_terminator_kind = true;
    insts[0].source_terminator_kind = HIR_BLOCK_BRANCH;
    insts[1].kind = MIR_INST_RETURN;
    insts[1].has_source_terminator_kind = true;
    insts[1].source_terminator_kind = HIR_BLOCK_RETURN;

    memset(blocks, 0, sizeof(blocks));
    blocks[0].is_reachable = true;
    blocks[0].instructions = &insts[0];
    blocks[0].instruction_count = 1;
    blocks[0].instruction_capacity = 1;
    blocks[1].id = 1;
    blocks[1].is_reachable = true;
    blocks[1].instructions = &insts[1];
    blocks[1].instruction_count = 1;
    blocks[1].instruction_capacity = 1;

    memset(&routine, 0, sizeof(routine));
    routine.name = "cfg_owner";
    routine.blocks = blocks;
    routine.block_count = 2;
    routine.block_capacity = 2;

    memset(&mir, 0, sizeof(mir));
    mir.routines = &routine;
    mir.routine_count = 1;
    mir.routine_capacity = 1;

    ok = air_collect_mir_evidence(air, &mir, &error)
        && air_validate(air, &error)
        && air->has_mir_input
        && air->mir_terminator_evidence_count == 1
        && air->evidence_count == 1
        && air->evidence_nodes[0].kind == AIR_EVIDENCE_MIR_TERMINATOR
        && air->evidence_nodes[0].boundary_index == SIZE_MAX
        && air->evidence_nodes[0].fact_count == 2
        && air->evidence_nodes[0].fallback_count == 0
        && strcmp(air->evidence_nodes[0].provider_name, "cfg_owner") == 0
        && strcmp(air->evidence_nodes[0].subject_name, "cfg-terminator") == 0;
    free(error);
    air_destroy(air);
    return ok;
}

static bool
test_air_collects_mir_value_capture_lane_evidence(void)
{
    AIRProgram *movable_air = (AIRProgram *)calloc(1, sizeof(AIRProgram));
    AIRProgram *raw_air = (AIRProgram *)calloc(1, sizeof(AIRProgram));
    MIRProgram mir;
    MIRRoutine routine;
    char *error = NULL;
    bool ok;

    if (movable_air == NULL || raw_air == NULL) {
        air_destroy(movable_air);
        air_destroy(raw_air);
        return false;
    }

    movable_air->boundaries =
        (AIRBoundaryNode *)calloc(1, sizeof(AIRBoundaryNode));
    raw_air->boundaries =
        (AIRBoundaryNode *)calloc(1, sizeof(AIRBoundaryNode));
    if (movable_air->boundaries == NULL || raw_air->boundaries == NULL) {
        air_destroy(movable_air);
        air_destroy(raw_air);
        return false;
    }
    movable_air->boundary_count = 1;
    raw_air->boundary_count = 1;

    movable_air->boundaries[0].kind = AIR_BOUNDARY_PARALLEL;
    movable_air->boundaries[0].authority_required = true;
    movable_air->boundaries[0].authority_names =
        (const char **)calloc(1, sizeof(char *));
    if (movable_air->boundaries[0].authority_names == NULL) {
        air_destroy(movable_air);
        air_destroy(raw_air);
        return false;
    }
    movable_air->boundaries[0].authority_names[0] = "driver";
    movable_air->boundaries[0].authority_name_count = 1;
    movable_air->boundaries[0].has_rir_movability_requirement_evidence = true;

    raw_air->boundaries[0].kind = AIR_BOUNDARY_PARALLEL;
    raw_air->boundaries[0].authority_required = true;
    raw_air->boundaries[0].authority_names =
        (const char **)calloc(1, sizeof(char *));
    if (raw_air->boundaries[0].authority_names == NULL) {
        air_destroy(movable_air);
        air_destroy(raw_air);
        return false;
    }
    raw_air->boundaries[0].authority_names[0] = "driver";
    raw_air->boundaries[0].authority_name_count = 1;
    raw_air->boundaries[0].has_rir_movability_requirement_evidence = true;
    raw_air->boundaries[0].has_rir_raw_slot_capture_evidence = true;

    memset(&routine, 0, sizeof(routine));
    routine.name = "spawn_owner";
    memset(&mir, 0, sizeof(mir));
    mir.routines = &routine;
    mir.routine_count = 1;
    mir.routine_capacity = 1;

    ok = air_collect_mir_evidence(movable_air, &mir, &error)
        && movable_air->has_mir_input
        && movable_air->boundaries[0].has_mir_value_capture_evidence
        && movable_air->boundaries[0].boundary_capture.captures_value_only
        && movable_air->boundaries[0].execution_lane
            == PGY_LANE_MOVABLE_SCHEDULER;
    free(error);
    error = NULL;

    ok = ok
        && air_collect_mir_evidence(raw_air, &mir, &error)
        && raw_air->has_mir_input
        && !raw_air->boundaries[0].has_mir_value_capture_evidence
        && !raw_air->boundaries[0].boundary_capture.captures_value_only
        && raw_air->boundaries[0].boundary_capture.captures_raw_slot
        && raw_air->boundaries[0].execution_lane == PGY_LANE_REJECT;
    free(error);
    air_destroy(movable_air);
    air_destroy(raw_air);
    return ok;
}

static bool
test_air_rejects_empty_mir_terminator_evidence(void)
{
    AIREvidenceNode evidence_nodes[] = {
        {
            .kind = AIR_EVIDENCE_MIR_TERMINATOR,
            .provider_kind = AIR_EVIDENCE_PROVIDER_MIR,
            .subject_kind = AIR_EVIDENCE_SUBJECT_TERMINATOR,
            .boundary_index = SIZE_MAX,
            .provider_name = "cfg_owner",
            .subject_name = "cfg-terminator",
            .fact_count = 0,
            .fallback_count = 0,
        },
    };
    AIRProgram air = {
        .evidence_nodes = evidence_nodes,
        .evidence_count = 1,
    };
    char *error = NULL;
    bool ok = !air_validate(&air, &error)
        && error != NULL
        && strstr(error, "PGY_AIR_INVARIANT_INVALID") != NULL
        && strstr(error, "MIR terminator evidence node 0 has no terminator facts") != NULL;
    free(error);
    return ok;
}

static bool
test_air_rejects_mir_evidence_without_routine_provider(void)
{
    AIRProgram *air = (AIRProgram *)calloc(1, sizeof(AIRProgram));
    MIRProgram mir;
    MIRRoutine routine;
    MIRBasicBlock block;
    MIRInstruction inst;
    char *error = NULL;
    bool ok;

    if (air == NULL)
        return false;

    memset(&inst, 0, sizeof(inst));
    inst.kind = MIR_INST_RETURN;
    inst.has_source_terminator_kind = true;
    inst.source_terminator_kind = HIR_BLOCK_RETURN;

    memset(&block, 0, sizeof(block));
    block.is_reachable = true;
    block.instructions = &inst;
    block.instruction_count = 1;
    block.instruction_capacity = 1;

    memset(&routine, 0, sizeof(routine));
    routine.blocks = &block;
    routine.block_count = 1;
    routine.block_capacity = 1;

    memset(&mir, 0, sizeof(mir));
    mir.routines = &routine;
    mir.routine_count = 1;
    mir.routine_capacity = 1;

    ok = !air_collect_mir_evidence(air, &mir, &error)
        && error != NULL
        && strstr(error,
                  "AIR MIR evidence requires routine name or owner provenance") != NULL
        && air->evidence_count == 0;
    free(error);
    air_destroy(air);
    return ok;
}

static bool
test_air_rejects_malformed_mir_routine_inventory(void)
{
    AIRProgram *missing_routines_air =
        (AIRProgram *)calloc(1, sizeof(AIRProgram));
    AIRProgram *missing_blocks_air =
        (AIRProgram *)calloc(1, sizeof(AIRProgram));
    MIRProgram missing_routines_mir;
    MIRProgram missing_blocks_mir;
    MIRRoutine restored_routine;
    MIRRoutine routine;
    MIRBasicBlock restored_block;
    char *error = NULL;
    bool missing_routines_rejected;
    bool missing_routines_restored;
    bool missing_blocks_rejected;
    bool missing_blocks_restored;

    if (missing_routines_air == NULL || missing_blocks_air == NULL) {
        air_destroy(missing_routines_air);
        air_destroy(missing_blocks_air);
        return false;
    }

    memset(&missing_routines_mir, 0, sizeof(missing_routines_mir));
    missing_routines_mir.routine_count = 1;
    missing_routines_mir.routine_capacity = 1;

    missing_routines_rejected =
        !air_collect_mir_evidence(missing_routines_air,
                                  &missing_routines_mir,
                                  &error)
        && error != NULL
        && strstr(error,
                  "AIR MIR evidence binding fingerprint could not be issued") != NULL
        && !missing_routines_air->has_mir_input
        && !missing_routines_air->mir_evidence_collection_started
        && !missing_routines_air->mir_evidence_bound
        && missing_routines_air->mir_evidence_binding_fingerprint == 0
        && missing_routines_air->evidence_count == 0;
    free(error);
    error = NULL;

    memset(&restored_routine, 0, sizeof(restored_routine));
    restored_routine.name = "restored_routines";
    missing_routines_mir.routines = &restored_routine;
    missing_routines_restored =
        air_collect_mir_evidence(missing_routines_air,
                                 &missing_routines_mir,
                                 &error)
        && missing_routines_air->has_mir_input
        && missing_routines_air->mir_evidence_collection_started
        && missing_routines_air->mir_evidence_bound
        && air_mir_evidence_binding_current(missing_routines_air,
                                            &missing_routines_mir);
    free(error);
    error = NULL;

    memset(&routine, 0, sizeof(routine));
    routine.name = "missing_blocks";
    routine.block_count = 1;
    routine.block_capacity = 1;
    memset(&missing_blocks_mir, 0, sizeof(missing_blocks_mir));
    missing_blocks_mir.routines = &routine;
    missing_blocks_mir.routine_count = 1;
    missing_blocks_mir.routine_capacity = 1;

    missing_blocks_rejected =
        !air_collect_mir_evidence(missing_blocks_air,
                                  &missing_blocks_mir,
                                  &error)
        && error != NULL
        && strstr(error,
                  "AIR MIR evidence binding fingerprint could not be issued") != NULL
        && !missing_blocks_air->has_mir_input
        && !missing_blocks_air->mir_evidence_collection_started
        && !missing_blocks_air->mir_evidence_bound
        && missing_blocks_air->mir_evidence_binding_fingerprint == 0
        && missing_blocks_air->evidence_count == 0;
    free(error);
    error = NULL;

    memset(&restored_block, 0, sizeof(restored_block));
    routine.blocks = &restored_block;
    missing_blocks_restored =
        air_collect_mir_evidence(missing_blocks_air,
                                 &missing_blocks_mir,
                                 &error)
        && missing_blocks_air->has_mir_input
        && missing_blocks_air->mir_evidence_collection_started
        && missing_blocks_air->mir_evidence_bound
        && air_mir_evidence_binding_current(missing_blocks_air,
                                            &missing_blocks_mir);
    free(error);
    air_destroy(missing_routines_air);
    air_destroy(missing_blocks_air);
    return missing_routines_rejected && missing_routines_restored
        && missing_blocks_rejected && missing_blocks_restored;
}

static bool
test_air_collects_mir_select_receive_evidence(void)
{
    AIRProgram *air = (AIRProgram *)calloc(1, sizeof(AIRProgram));
    MIRProgram mir;
    MIRRoutine routine;
    MIRBasicBlock block;
    MIRInstruction inst;
    ASTNode source_ast;
    ASTNode recv_ast;
    char *error = NULL;
    bool ok;

    if (air == NULL)
        return false;

    memset(&source_ast, 0, sizeof(source_ast));
    source_ast.type = AST_SELECT_STMT;
    memset(&recv_ast, 0, sizeof(recv_ast));
    recv_ast.type = AST_CHANNEL_RECV;

    memset(&inst, 0, sizeof(inst));
    inst.kind = MIR_INST_DEF;
    inst.ast = &source_ast;
    inst.expr0 = &recv_ast;
    inst.has_source_location = true;
    inst.source_node_type = source_ast.type;
    inst.has_source_statement_index = true;
    inst.source_statement_index = 0;
    inst.requires_source_statement_emit = true;
    inst.requires_channel_receive_statement_emit = true;
    inst.requires_select_receive_statement_emit = true;

    memset(&block, 0, sizeof(block));
    block.is_reachable = true;
    block.is_select_case_body = true;
    block.instructions = &inst;
    block.instruction_count = 1;
    block.instruction_capacity = 1;

    memset(&routine, 0, sizeof(routine));
    routine.name = "select_owner";
    routine.blocks = &block;
    routine.block_count = 1;
    routine.block_capacity = 1;

    memset(&mir, 0, sizeof(mir));
    mir.routines = &routine;
    mir.routine_count = 1;
    mir.routine_capacity = 1;

    ok = air_collect_mir_evidence(air, &mir, &error)
        && air_validate(air, &error)
        && air->has_mir_input
        && air->mir_select_receive_evidence_count == 1
        && air->evidence_count == 1
        && air->evidence_nodes[0].kind == AIR_EVIDENCE_MIR_SELECT_RECEIVE
        && air->evidence_nodes[0].provider_kind == AIR_EVIDENCE_PROVIDER_MIR
        && air->evidence_nodes[0].subject_kind == AIR_EVIDENCE_SUBJECT_SELECT_RECEIVE
        && air->evidence_nodes[0].boundary_index == SIZE_MAX
        && air->evidence_nodes[0].fact_count == 1
        && air->evidence_nodes[0].fallback_count == 0
        && strcmp(air->evidence_nodes[0].provider_name, "select_owner") == 0
        && strcmp(air->evidence_nodes[0].subject_name, "select-receive") == 0;
    free(error);
    air_destroy(air);
    return ok;
}

static bool
test_air_rejects_empty_mir_select_receive_evidence(void)
{
    AIREvidenceNode evidence_nodes[] = {
        {
            .kind = AIR_EVIDENCE_MIR_SELECT_RECEIVE,
            .provider_kind = AIR_EVIDENCE_PROVIDER_MIR,
            .subject_kind = AIR_EVIDENCE_SUBJECT_SELECT_RECEIVE,
            .boundary_index = SIZE_MAX,
            .provider_name = "select_owner",
            .subject_name = "select-receive",
            .fact_count = 0,
            .fallback_count = 0,
        },
    };
    AIRProgram air = {
        .evidence_nodes = evidence_nodes,
        .evidence_count = 1,
    };
    char *error = NULL;
    bool ok = !air_validate(&air, &error)
        && error != NULL
        && strstr(error, "PGY_AIR_INVARIANT_INVALID") != NULL
        && strstr(error, "MIR select receive evidence node 0 has no select receive facts") != NULL;
    free(error);
    return ok;
}

static bool
test_air_rejects_mir_evidence_counter_mismatch(void)
{
    AIREvidenceNode cleanup_nodes[] = {
        {
            .kind = AIR_EVIDENCE_MIR_CLEANUP,
            .provider_kind = AIR_EVIDENCE_PROVIDER_MIR,
            .subject_kind = AIR_EVIDENCE_SUBJECT_CLEANUP,
            .boundary_index = SIZE_MAX,
            .provider_name = "cleanup_owner",
            .subject_name = "cleanup-block",
            .fact_count = 1,
            .fallback_count = 0,
        },
        {
            .kind = AIR_EVIDENCE_MIR_CLEANUP,
            .provider_kind = AIR_EVIDENCE_PROVIDER_MIR,
            .subject_kind = AIR_EVIDENCE_SUBJECT_CLEANUP,
            .boundary_index = SIZE_MAX,
            .provider_name = "cleanup_owner_2",
            .subject_name = "cleanup-block",
            .fact_count = 1,
            .fallback_count = 0,
        },
    };
    AIREvidenceNode terminator_nodes[] = {
        {
            .kind = AIR_EVIDENCE_MIR_TERMINATOR,
            .provider_kind = AIR_EVIDENCE_PROVIDER_MIR,
            .subject_kind = AIR_EVIDENCE_SUBJECT_TERMINATOR,
            .boundary_index = SIZE_MAX,
            .provider_name = "cfg_owner",
            .subject_name = "cfg-terminator",
            .fact_count = 1,
            .fallback_count = 0,
        },
        {
            .kind = AIR_EVIDENCE_MIR_TERMINATOR,
            .provider_kind = AIR_EVIDENCE_PROVIDER_MIR,
            .subject_kind = AIR_EVIDENCE_SUBJECT_TERMINATOR,
            .boundary_index = SIZE_MAX,
            .provider_name = "cfg_owner_2",
            .subject_name = "cfg-terminator",
            .fact_count = 1,
            .fallback_count = 0,
        },
    };
    AIREvidenceNode select_nodes[] = {
        {
            .kind = AIR_EVIDENCE_MIR_SELECT_RECEIVE,
            .provider_kind = AIR_EVIDENCE_PROVIDER_MIR,
            .subject_kind = AIR_EVIDENCE_SUBJECT_SELECT_RECEIVE,
            .boundary_index = SIZE_MAX,
            .provider_name = "select_owner",
            .subject_name = "select-receive",
            .fact_count = 1,
            .fallback_count = 0,
        },
        {
            .kind = AIR_EVIDENCE_MIR_SELECT_RECEIVE,
            .provider_kind = AIR_EVIDENCE_PROVIDER_MIR,
            .subject_kind = AIR_EVIDENCE_SUBJECT_SELECT_RECEIVE,
            .boundary_index = SIZE_MAX,
            .provider_name = "select_owner_2",
            .subject_name = "select-receive",
            .fact_count = 1,
            .fallback_count = 0,
        },
    };
    AIRProgram cleanup_air = {
        .evidence_nodes = cleanup_nodes,
        .evidence_count = 2,
        .has_mir_input = true,
        .mir_cleanup_evidence_count = 1,
    };
    AIRProgram terminator_air = {
        .evidence_nodes = terminator_nodes,
        .evidence_count = 2,
        .has_mir_input = true,
        .mir_terminator_evidence_count = 1,
    };
    AIRProgram select_air = {
        .evidence_nodes = select_nodes,
        .evidence_count = 2,
        .has_mir_input = true,
        .mir_select_receive_evidence_count = 1,
    };
    char *error = NULL;
    bool ok = !air_validate(&cleanup_air, &error)
        && error != NULL
        && strstr(error,
                  "MIR cleanup evidence counter does not match evidence nodes") != NULL;
    free(error);
    error = NULL;
    ok = ok
        && !air_validate(&terminator_air, &error)
        && error != NULL
        && strstr(error,
                  "MIR terminator evidence counter does not match evidence nodes") != NULL;
    free(error);
    error = NULL;
    ok = ok
        && !air_validate(&select_air, &error)
        && error != NULL
        && strstr(error,
                  "MIR select receive evidence counter does not match evidence nodes") != NULL;
    free(error);
    return ok;
}

static bool
test_air_collects_void_fallthrough_terminator_evidence(void)
{
    AIRProgram *air = (AIRProgram *)calloc(1, sizeof(AIRProgram));
    MIRProgram mir;
    MIRRoutine routine;
    HIRRoutine hir_routine;
    MIRBasicBlock block;
    char *error = NULL;
    bool ok;

    if (air == NULL)
        return false;

    memset(&block, 0, sizeof(block));
    block.id = 0;
    block.is_reachable = true;
    block.source_hir_block_id = 3;

    memset(&routine, 0, sizeof(routine));
    routine.name = "void_fallthrough";
    memset(&hir_routine, 0, sizeof(hir_routine));
    routine.hir_routine = &hir_routine;
    routine.blocks = &block;
    routine.block_count = 1;
    routine.block_capacity = 1;

    memset(&mir, 0, sizeof(mir));
    mir.routines = &routine;
    mir.routine_count = 1;
    mir.routine_capacity = 1;

    ok = air_collect_mir_evidence(air, &mir, &error)
        && air_validate(air, &error)
        && air->has_mir_input
        && air->mir_terminator_evidence_count == 1
        && air->evidence_count == 1
        && air->evidence_nodes[0].kind == AIR_EVIDENCE_MIR_TERMINATOR
        && air->evidence_nodes[0].fact_count == 1
        && air->evidence_nodes[0].fallback_count == 0
        && strcmp(air->evidence_nodes[0].provider_name, "void_fallthrough") == 0;
    free(error);
    air_destroy(air);
    return ok;
}

static bool
test_air_strict_evidence_requires_mir_terminator_evidence(void)
{
    AIRIntentNode intents[] = {
        {
            .intent_owner = "Dispatch",
            .step_name = "run",
            .step_index = 0,
            .sync_class = AIR_SYNC_SYNC,
            .failure_class = AIR_FAILURE_RECOVERABLE,
        },
    };
    AIRBoundaryNode boundaries[] = {
        {
            .kind = AIR_BOUNDARY_EXECUTION,
            .owner_name = "Dispatch",
            .source_name = "run",
            .intent_index = 0,
            .step_index = 0,
            .sync_class = AIR_SYNC_SYNC,
        },
    };
    AIRProgram air = {
        .intents = intents,
        .intent_count = 1,
        .boundaries = boundaries,
        .boundary_count = 1,
        .strict_evidence = true,
        .has_mir_input = true,
    };
    char *error = NULL;
    bool found = false;
    bool ok = air_verify(&air, NULL, &error);

    for (size_t i = 0; ok && i < air.drift_count; i++) {
        if (air.drifts[i].kind == AIR_DRIFT_BOUNDARY_EVIDENCE_MISSING
            && air.drifts[i].intent_index == SIZE_MAX
            && air.drifts[i].boundary_index == SIZE_MAX
            && strstr(air.drifts[i].message,
                      "AIR MIR input has no CFG terminator evidence") != NULL
            && strstr(air.drifts[i].message,
                      "AIR_EVIDENCE_MIR_TERMINATOR") != NULL) {
            found = true;
            break;
        }
    }
    ok = ok && found;
    test_air_clear_stack_drifts(&air);
    free(error);
    return ok;
}

static bool
test_air_strict_evidence_rejects_mir_terminator_counter_only(void)
{
    AIRIntentNode intents[] = {
        {
            .intent_owner = "Dispatch",
            .step_name = "run",
            .step_index = 0,
            .sync_class = AIR_SYNC_SYNC,
            .failure_class = AIR_FAILURE_RECOVERABLE,
        },
    };
    AIRBoundaryNode boundaries[] = {
        {
            .kind = AIR_BOUNDARY_EXECUTION,
            .owner_name = "Dispatch",
            .source_name = "run",
            .intent_index = 0,
            .step_index = 0,
            .sync_class = AIR_SYNC_SYNC,
        },
    };
    AIRProgram air = {
        .intents = intents,
        .intent_count = 1,
        .boundaries = boundaries,
        .boundary_count = 1,
        .mir_terminator_evidence_count = 1,
        .strict_evidence = true,
        .has_mir_input = true,
    };
    char *error = NULL;
    bool found = false;
    bool ok = air_verify(&air, NULL, &error);

    for (size_t i = 0; ok && i < air.drift_count; i++) {
        if (air.drifts[i].kind == AIR_DRIFT_BOUNDARY_EVIDENCE_MISSING
            && strstr(air.drifts[i].message,
                      "AIR MIR input has no CFG terminator evidence") != NULL
            && strstr(air.drifts[i].message,
                      "AIR_EVIDENCE_MIR_TERMINATOR") != NULL) {
            found = true;
            break;
        }
    }
    ok = ok && found;
    test_air_clear_stack_drifts(&air);
    free(error);
    return ok;
}

static bool
test_air_strict_evidence_rejects_mir_cleanup_counter_only(void)
{
    AIRProgram air = {
        .mir_cleanup_evidence_count = 1,
        .strict_evidence = true,
        .has_mir_input = true,
    };
    char *error = NULL;
    bool found = false;
    bool ok = air_verify(&air, NULL, &error);

    for (size_t i = 0; ok && i < air.drift_count; i++) {
        if (air.drifts[i].kind == AIR_DRIFT_BOUNDARY_EVIDENCE_MISSING
            && strstr(air.drifts[i].message,
                      "AIR MIR evidence counter has no matching evidence node") != NULL
            && strstr(air.drifts[i].message,
                      "mir_cleanup") != NULL) {
            found = true;
            break;
        }
    }
    ok = ok && found;
    test_air_clear_stack_drifts(&air);
    free(error);
    return ok;
}

static bool
test_air_strict_evidence_rejects_mir_select_receive_counter_only(void)
{
    AIRProgram air = {
        .mir_select_receive_evidence_count = 1,
        .strict_evidence = true,
        .has_mir_input = true,
    };
    char *error = NULL;
    bool found = false;
    bool ok = air_verify(&air, NULL, &error);

    for (size_t i = 0; ok && i < air.drift_count; i++) {
        if (air.drifts[i].kind == AIR_DRIFT_BOUNDARY_EVIDENCE_MISSING
            && strstr(air.drifts[i].message,
                      "AIR MIR evidence counter has no matching evidence node") != NULL
            && strstr(air.drifts[i].message,
                      "mir_select_receive") != NULL) {
            found = true;
            break;
        }
    }
    ok = ok && found;
    test_air_clear_stack_drifts(&air);
    free(error);
    return ok;
}
