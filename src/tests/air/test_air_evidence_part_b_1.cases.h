static bool
test_air_append_rejects_unknown_evidence_kind(void)
{
    AIRProgram air = { 0 };
    char *error = NULL;
    bool ok = !air_append_evidence_node(&air,
                                        AIR_EVIDENCE_KIND_COUNT,
                                        SIZE_MAX,
                                        "unknown-provider",
                                        "unknown-subject",
                                        &error)
        && error != NULL
        && strstr(error, "known evidence kind") != NULL
        && air.evidence_count == 0;
    free(error);
    return ok;
}

static bool
test_air_append_rejects_empty_evidence_provenance(void)
{
    AIRProgram air = { 0 };
    char *error = NULL;
    bool ok = !air_append_evidence_node(&air,
                                        AIR_EVIDENCE_HIR_ROUTINE,
                                        0,
                                        "",
                                        "with",
                                        &error)
        && error != NULL
        && strstr(error, "non-empty provider and subject provenance") != NULL
        && air.evidence_count == 0;
    free(error);
    error = NULL;
    ok = ok
        && !air_append_evidence_node(&air,
                                     AIR_EVIDENCE_HIR_ROUTINE,
                                     0,
                                     "run",
                                     NULL,
                                     &error)
        && error != NULL
        && strstr(error, "non-empty provider and subject provenance") != NULL
        && air.evidence_count == 0;
    free(error);
    return ok;
}

static bool
test_air_append_rejects_empty_evidence_counts(void)
{
    AIRProgram air = { 0 };
    char *error = NULL;
    bool ok = !air_append_evidence_node_ex(&air,
                                           AIR_EVIDENCE_DAG_METADATA,
                                           SIZE_MAX,
                                           "type-resolution-dag",
                                           "metadata-inventory",
                                           0,
                                           0,
                                           &error)
        && error != NULL
        && strstr(error, "at least one concrete fact") != NULL
        && air.evidence_count == 0;
    free(error);
    return ok;
}

static bool
test_air_append_rejects_fallback_evidence_counts(void)
{
    AIRProgram air = { 0 };
    char *error = NULL;
    bool ok = !air_append_evidence_node_ex(&air,
                                           AIR_EVIDENCE_DAG_METADATA,
                                           SIZE_MAX,
                                           "type-resolution-dag",
                                           "metadata-inventory",
                                           1,
                                           1,
                                           &error)
        && error != NULL
        && strstr(error, "does not accept fallback facts") != NULL
        && air.evidence_count == 0;
    free(error);
    return ok;
}

static bool
test_air_append_rejects_boundary_evidence_without_boundary_index(void)
{
    AIRProgram air = { 0 };
    char *error = NULL;
    bool ok = !air_append_evidence_node(&air,
                                        AIR_EVIDENCE_RIR_BOUNDARY,
                                        SIZE_MAX,
                                        "rir-scope",
                                        "CheckoutZone",
                                        &error)
        && error != NULL
        && strstr(error, "boundary evidence kind to carry a boundary index") != NULL
        && air.evidence_count == 0;
    free(error);
    return ok;
}

static bool
test_air_append_rejects_global_evidence_with_boundary_index(void)
{
    AIRProgram air = { 0 };
    char *error = NULL;
    bool ok = !air_append_evidence_node_ex(&air,
                                           AIR_EVIDENCE_DAG_METADATA,
                                           0,
                                           "type-resolution-dag",
                                           "metadata-inventory",
                                           1,
                                           0,
                                           &error)
        && error != NULL
        && strstr(error, "global evidence append must not carry a boundary index") != NULL
        && air.evidence_count == 0;
    free(error);
    return ok;
}

static bool
test_air_verify_rejects_empty_boundary_evidence(void)
{
    AIRIntentNode intents[] = {
        {
            .intent_owner = "ShipOrder",
            .step_name = "reserve",
            .step_index = 0,
            .sync_class = AIR_SYNC_SYNC,
            .failure_class = AIR_FAILURE_RECOVERABLE,
        },
    };
    AIRBoundaryNode boundaries[] = {
        {
            .kind = AIR_BOUNDARY_ZONE,
            .owner_name = "ShipOrder",
            .source_name = "WarehouseZone",
            .intent_index = 0,
            .step_index = 0,
            .sync_class = AIR_SYNC_SYNC,
        },
    };
    AIREvidenceNode empty_hir_routine[] = {
        {
            .kind = AIR_EVIDENCE_HIR_ROUTINE,
            .provider_kind = AIR_EVIDENCE_PROVIDER_HIR,
            .subject_kind = AIR_EVIDENCE_SUBJECT_ROUTINE,
            .boundary_index = 0,
            .provider_name = "reserve",
            .subject_name = "WarehouseZone",
            .fact_count = 0,
            .fallback_count = 0,
        },
    };
    AIRProgram air = {
        .intents = intents,
        .intent_count = 1,
        .boundaries = boundaries,
        .boundary_count = 1,
        .evidence_nodes = empty_hir_routine,
        .evidence_count = 1,
    };
    char *error = NULL;
    bool ok = !air_verify(&air, NULL, &error)
        && error != NULL
        && strstr(error, "boundary evidence node 0 has no evidence facts") != NULL;
    free(error);
    return ok;
}
static bool
test_air_verify_rejects_authority_evidence_shape_mismatch(void)
{
    AIRIntentNode intents[] = {
        {
            .intent_owner = "ShipOrder",
            .step_name = "reserve",
            .step_index = 0,
            .sync_class = AIR_SYNC_SYNC,
            .failure_class = AIR_FAILURE_RECOVERABLE,
        },
    };
    const char *authority_names[] = { "shipper" };
    AIRBoundaryNode authority_without_boundary[] = {
        {
            .kind = AIR_BOUNDARY_ZONE,
            .owner_name = "ShipOrder",
            .source_name = "WarehouseZone",
            .intent_index = 0,
            .step_index = 0,
            .sync_class = AIR_SYNC_SYNC,
            .authority_required = true,
            .authority_names = authority_names,
            .authority_name_count = 1,
            .has_rir_authority_evidence = true,
            .rir_authority_evidence_name = "shipper",
        },
    };
    AIRBoundaryNode authority_on_non_authority[] = {
        {
            .kind = AIR_BOUNDARY_ZONE,
            .owner_name = "ShipOrder",
            .source_name = "WarehouseZone",
            .intent_index = 0,
            .step_index = 0,
            .sync_class = AIR_SYNC_SYNC,
            .has_rir_boundary_evidence = true,
            .rir_boundary_evidence_scope = "WarehouseZone",
            .has_rir_authority_evidence = true,
            .rir_authority_evidence_name = "shipper",
        },
    };
    AIRBoundaryNode undeclared_authority[] = {
        {
            .kind = AIR_BOUNDARY_ZONE,
            .owner_name = "ShipOrder",
            .source_name = "WarehouseZone",
            .intent_index = 0,
            .step_index = 0,
            .sync_class = AIR_SYNC_SYNC,
            .authority_required = true,
            .authority_names = authority_names,
            .authority_name_count = 1,
            .has_rir_boundary_evidence = true,
            .rir_boundary_evidence_scope = "WarehouseZone",
            .has_rir_authority_evidence = true,
            .rir_authority_evidence_name = "carrier",
        },
    };
    AIRProgram missing_boundary = {
        .intents = intents,
        .intent_count = 1,
        .boundaries = authority_without_boundary,
        .boundary_count = 1,
    };
    AIRProgram non_authority = {
        .intents = intents,
        .intent_count = 1,
        .boundaries = authority_on_non_authority,
        .boundary_count = 1,
    };
    AIRProgram mismatched_authority = {
        .intents = intents,
        .intent_count = 1,
        .boundaries = undeclared_authority,
        .boundary_count = 1,
    };
    char *error = NULL;
    bool ok = !air_verify(&missing_boundary, NULL, &error)
        && error != NULL
        && strstr(error, "PGY_AIR_INVARIANT_INVALID") != NULL
        && strstr(error, "authority evidence without boundary evidence") != NULL;
    free(error);
    error = NULL;
    ok = ok
        && !air_verify(&non_authority, NULL, &error)
        && error != NULL
        && strstr(error, "PGY_AIR_INVARIANT_INVALID") != NULL
        && strstr(error, "authority evidence on non-authority boundary") != NULL;
    free(error);
    error = NULL;
    ok = ok
        && !air_verify(&mismatched_authority, NULL, &error)
        && error != NULL
        && strstr(error, "PGY_AIR_INVARIANT_INVALID") != NULL
        && strstr(error, "authority evidence for undeclared participant") != NULL;
    free(error);
    return ok;
}

static bool
test_air_verify_rejects_cfg_evidence_without_routine(void)
{
    AIRIntentNode intents[] = {
        {
            .intent_owner = "Work",
            .step_name = "run",
            .step_index = 0,
            .sync_class = AIR_SYNC_SYNC,
            .failure_class = AIR_FAILURE_RECOVERABLE,
        },
    };
    AIRBoundaryNode boundaries[] = {
        {
            .kind = AIR_BOUNDARY_EXECUTION,
            .owner_name = "Work",
            .source_name = "with",
            .intent_index = 0,
            .step_index = 0,
            .sync_class = AIR_SYNC_SYNC,
            .has_hir_cfg_evidence = true,
        },
    };
    AIRProgram air = {
        .intents = intents,
        .intent_count = 1,
        .boundaries = boundaries,
        .boundary_count = 1,
        .strict_evidence = true,
    };
    char *error = NULL;
    bool ok = !air_verify(&air, NULL, &error)
        && error != NULL
        && strstr(error, "HIR CFG evidence without routine evidence") != NULL;
    free(error);
    return ok;
}

static bool
test_air_verify_rejects_empty_evidence_provenance(void)
{
    AIRIntentNode intents[] = {
        {
            .intent_owner = "Work",
            .step_name = "run",
            .step_index = 0,
            .sync_class = AIR_SYNC_SYNC,
            .failure_class = AIR_FAILURE_RECOVERABLE,
        },
    };
    const char *authority_names[] = { "worker" };
    AIRBoundaryNode empty_hir[] = {
        {
            .kind = AIR_BOUNDARY_EXECUTION,
            .owner_name = "Work",
            .source_name = "with",
            .intent_index = 0,
            .step_index = 0,
            .sync_class = AIR_SYNC_SYNC,
            .has_hir_routine_evidence = true,
            .hir_routine_evidence_name = "",
        },
    };
    AIRBoundaryNode empty_rir_boundary[] = {
        {
            .kind = AIR_BOUNDARY_ZONE,
            .owner_name = "Work",
            .source_name = "WorkZone",
            .intent_index = 0,
            .step_index = 0,
            .sync_class = AIR_SYNC_SYNC,
            .has_rir_boundary_evidence = true,
            .rir_boundary_evidence_scope = "",
        },
    };
    AIRBoundaryNode empty_rir_authority[] = {
        {
            .kind = AIR_BOUNDARY_ZONE,
            .owner_name = "Work",
            .source_name = "WorkZone",
            .intent_index = 0,
            .step_index = 0,
            .sync_class = AIR_SYNC_SYNC,
            .authority_required = true,
            .authority_names = authority_names,
            .authority_name_count = 1,
            .has_rir_boundary_evidence = true,
            .rir_boundary_evidence_scope = "WorkZone",
            .has_rir_authority_evidence = true,
            .rir_authority_evidence_name = "",
        },
    };
    AIRProgram empty_hir_program = {
        .intents = intents,
        .intent_count = 1,
        .boundaries = empty_hir,
        .boundary_count = 1,
    };
    AIRProgram empty_rir_boundary_program = {
        .intents = intents,
        .intent_count = 1,
        .boundaries = empty_rir_boundary,
        .boundary_count = 1,
    };
    AIRProgram empty_rir_authority_program = {
        .intents = intents,
        .intent_count = 1,
        .boundaries = empty_rir_authority,
        .boundary_count = 1,
    };
    char *error = NULL;
    bool ok = !air_verify(&empty_hir_program, NULL, &error)
        && error != NULL
        && strstr(error, "HIR evidence without provenance") != NULL;
    free(error);
    error = NULL;
    ok = ok
        && !air_verify(&empty_rir_boundary_program, NULL, &error)
        && error != NULL
        && strstr(error, "RIR boundary evidence without provenance") != NULL;
    free(error);
    error = NULL;
    ok = ok
        && !air_verify(&empty_rir_authority_program, NULL, &error)
        && error != NULL
        && strstr(error, "RIR authority evidence without provenance") != NULL;
    free(error);
    return ok;
}

static bool
test_air_check_drift_is_verify_compatibility_wrapper(void)
{
    AIRIntentNode intents[] = {
        {
            .intent_owner = "ShipOrder",
            .step_name = "reserve",
            .step_index = 0,
            .sync_class = AIR_SYNC_SYNC,
            .failure_class = AIR_FAILURE_RECOVERABLE,
        },
    };
    AIRBoundaryNode boundaries[] = {
        {
            .kind = AIR_BOUNDARY_ZONE,
            .owner_name = "ShipOrder",
            .source_name = "WarehouseZone",
            .intent_index = 0,
            .step_index = 0,
            .sync_class = AIR_SYNC_ASYNC,
        },
    };
    AIRProgram air = {
        .intents = intents,
        .intent_count = 1,
        .boundaries = boundaries,
        .boundary_count = 1,
    };
    char *error = NULL;
    bool checked = air_check_drift(&air, &error);
    bool ok = checked
        && air.drift_count == 1
        && air.drifts[0].kind == AIR_DRIFT_SYNC_ASYNC_CONFLICT;
    test_air_clear_stack_drifts(&air);
    free(error);
    return ok;
}
static bool
test_air_collects_hir_and_rir_evidence(void)
{
    DIRNode nodes[] = {
        { .id = 1, .kind = DIR_NODE_INTENT, .name = "ShipOrder", .ast = NULL },
    };
    const char *authorized_by[] = { "shipper" };
    DIRIntentStep steps[] = {
        {
            .index = 0,
            .name = "reserve",
            .where_type_name = "WarehouseZone",
            .authorized_by = authorized_by,
            .authorized_by_count = 1,
        },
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
    HIRBasicBlock reserve_blocks[] = {
        { .id = 0, .terminator_kind = HIR_BLOCK_RETURN, .is_reachable = true },
    };
    HIRRoutine routines[] = {
        {
            .kind = HIR_TOPLEVEL_FUNCTION,
            .owner_name = "ShipOrder",
            .name = "reserve",
            .has_cfg = true,
            .cfg = {
                .blocks = reserve_blocks,
                .block_count = 1,
                .entry_block = 0,
            },
        },
    };
    HIRProgram hir = {
        .routines = routines,
        .routine_count = 1,
    };
    RIRFact facts[] = {
        {
            .kind = RIR_FACT_AUTHORITY,
            .name = "shipper",
            .resource_kind = RIR_RESOURCE_AUTHORITY_HANDLE,
            .state = RIR_STATE_AUTHORIZED,
        },
    };
    RIROp ops[] = {
        { .kind = RIR_OP_AUTHORIZE, .subject = "shipper" },
    };
    RIRScope scopes[] = {
        {
            .kind = RIR_SCOPE_ZONE,
            .owner_name = "ShipOrder",
            .name = "WarehouseZone",
            .facts = facts,
            .fact_count = 1,
            .ops = ops,
            .op_count = 1,
        },
    };
    RIRProgram rir = {
        .scopes = scopes,
        .scope_count = 1,
    };
    const char *dir_owner_before = dir.nodes[0].name;
    const char *dir_step_before = dir.intents[0].steps[0].name;
    const char *dir_where_before = dir.intents[0].steps[0].where_type_name;
    const char *dir_authority_before = dir.intents[0].steps[0].authorized_by[0];
    const char *hir_owner_before = hir.routines[0].owner_name;
    const char *hir_name_before = hir.routines[0].name;
    RIRScopeKind rir_kind_before = rir.scopes[0].kind;
    const char *rir_owner_before = rir.scopes[0].owner_name;
    const char *rir_name_before = rir.scopes[0].name;
    RIROpKind rir_op_before = rir.scopes[0].ops[0].kind;
    const char *rir_op_subject_before = rir.scopes[0].ops[0].subject;
    RIRFactKind rir_fact_before = rir.scopes[0].facts[0].kind;
    const char *rir_fact_name_before = rir.scopes[0].facts[0].name;
    char *error = NULL;
    AIRProgram *air = air_synthesize(&hir, &dir, &rir, NULL, &error);
    bool ok = air != NULL
        && air->hir_routine_evidence_count == 1
        && air->hir_cfg_evidence_count == 1
        && air->rir_boundary_evidence_count == 1
        && air->rir_authority_evidence_count == 1
        && air->boundaries[0].has_hir_routine_evidence
        && air->boundaries[0].has_hir_cfg_evidence
        && air->boundaries[0].has_rir_boundary_evidence
        && air->boundaries[0].has_rir_authority_evidence
        && air->boundaries[0].hir_routine_evidence_name != NULL
        && strcmp(air->boundaries[0].hir_routine_evidence_name, "reserve") == 0
        && air->boundaries[0].rir_boundary_evidence_scope != NULL
        && strcmp(air->boundaries[0].rir_boundary_evidence_scope, "WarehouseZone") == 0
        && air->boundaries[0].rir_authority_evidence_name != NULL
        && strcmp(air->boundaries[0].rir_authority_evidence_name, "shipper") == 0
        && dir.node_count == 1
        && dir.intent_count == 1
        && dir.intents[0].step_count == 1
        && dir.nodes[0].name == dir_owner_before
        && dir.intents[0].steps[0].name == dir_step_before
        && dir.intents[0].steps[0].where_type_name == dir_where_before
        && dir.intents[0].steps[0].authorized_by[0] == dir_authority_before
        && hir.routine_count == 1
        && hir.routines[0].owner_name == hir_owner_before
        && hir.routines[0].name == hir_name_before
        && rir.scope_count == 1
        && rir.scopes[0].kind == rir_kind_before
        && rir.scopes[0].owner_name == rir_owner_before
        && rir.scopes[0].name == rir_name_before
        && rir.scopes[0].op_count == 1
        && rir.scopes[0].ops[0].kind == rir_op_before
        && rir.scopes[0].ops[0].subject == rir_op_subject_before
        && rir.scopes[0].fact_count == 1
        && rir.scopes[0].facts[0].kind == rir_fact_before
        && rir.scopes[0].facts[0].name == rir_fact_name_before;
    air_destroy(air);
    free(error);
    return ok;
}
