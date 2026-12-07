    for (size_t case_i = 0; case_i < sizeof(hosted_cases) / sizeof(hosted_cases[0]); case_i++) {
        const char *hosted_source = hosted_cases[case_i].source;
        Lexer *hosted_lexer = lexer_create(hosted_source);
        Parser *hosted_parser = parser_create(hosted_lexer);
        ASTNode *hosted_program = parser_parse_program(hosted_parser);
        SemanticResult *hosted_sem = NULL;
        DIRProgram *hosted_dir = NULL;
        HIRProgram *hosted_hir = NULL;
        RIRProgram *hosted_rir = NULL;
        AIRProgram *hosted_control = NULL;
        HIRRoutine *hosted_method = NULL;
        HIRDecl *hosted_parent = NULL;
        RIRScope *hosted_scope = NULL;
        RIROp *hosted_readfile = NULL;
        char *hosted_error = NULL;
        bool admitted = false, layout_denied = false;
        bool layout_not_regenerated = false, layout_restored = false;
        bool identity_denied = true, identity_restored = true;
        if (hosted_program != NULL && !parser_has_error(hosted_parser))
            hosted_sem = semantic_analyze(hosted_program);
        if (hosted_sem != NULL && hosted_sem->success) {
            ASTNode *hosted_decl = ast_program_statement(hosted_sem->annotated_ast, 1);
            ASTNode *other_decl = ast_program_statement(hosted_sem->annotated_ast, 0);
            hosted_dir = dir_lower(hosted_sem->annotated_ast, &hosted_error);
            hosted_hir = hir_lower(hosted_sem->annotated_ast, &hosted_error);
            hosted_rir = rir_lower(hosted_sem->annotated_ast, &hosted_error);
            bool enriched = hosted_hir != NULL && hosted_rir != NULL &&
                rir_enrich_with_hir_flow(hosted_rir, hosted_hir, &hosted_error);
            for (size_t i = 0; hosted_hir != NULL && i < hosted_hir->routine_count; i++) {
                HIRRoutine *routine = &hosted_hir->routines[i];
                if (routine->is_hosted && routine->declaration_ast == hosted_decl &&
                    routine->owner_name != NULL &&
                    strcmp(routine->owner_name, hosted_cases[case_i].owner) == 0)
                    hosted_method = routine;
            }
            if (hosted_method != NULL && hosted_method->decl_id < hosted_hir->decl_count)
                hosted_parent = &hosted_hir->decls[hosted_method->decl_id];
            for (size_t i = 0; hosted_rir != NULL && hosted_method != NULL &&
                 i < hosted_rir->scope_count; i++) {
                RIRScope *scope = &hosted_rir->scopes[i];
                if (scope->kind == RIR_SCOPE_METHOD && scope->ast == hosted_method->ast &&
                    scope->owner_name != NULL &&
                    strcmp(scope->owner_name, hosted_cases[case_i].owner) == 0)
                    hosted_scope = scope;
            }
            size_t hosted_io_count = 0;
            for (size_t i = 0; hosted_scope != NULL && i < hosted_scope->op_count; i++) {
                RIROp *op = &hosted_scope->ops[i];
                if (op->kind == RIR_OP_IO && op->subject != NULL &&
                    strcmp(op->subject, "ReadFile") == 0 && op->ast != NULL) {
                    hosted_readfile = op;
                    hosted_io_count++;
                }
            }
            bool issued_owner = hosted_decl != NULL && other_decl != NULL &&
                hosted_decl->type == hosted_cases[case_i].owner_type &&
                hosted_parent != NULL && hosted_parent->ast == hosted_decl &&
                hosted_parent->name != NULL &&
                strcmp(hosted_parent->name, hosted_cases[case_i].owner) == 0 &&
                hosted_method->execution_layout != NULL && hosted_scope != NULL &&
                hosted_io_count == 1 && hosted_readfile != NULL &&
                hosted_scope->source_syntax_id == ast_node_stable_id(hosted_method->ast) &&
                hosted_scope->source_syntax_id != ast_node_stable_id(hosted_decl);
            hosted_control = hosted_dir != NULL && enriched && issued_owner ?
                air_synthesize(hosted_hir, hosted_dir, hosted_rir, NULL, &hosted_error) : NULL;
            admitted = hosted_control != NULL &&
                air_collect_dag_evidence(hosted_control, hosted_sem, &hosted_error) &&
                air_verify(hosted_control, NULL, &hosted_error) &&
                air_drift_count(hosted_control) == 0;
            bool hosted_io_not_projected = true;
            for (size_t i = 0; hosted_control != NULL &&
                 i < hosted_control->boundary_count; i++) {
                const AIRBoundaryNode *boundary = &hosted_control->boundaries[i];
                if (boundary->kind == AIR_BOUNDARY_IO &&
                    boundary->ast == hosted_readfile->ast)
                    hosted_io_not_projected = false;
            }
            admitted = admitted && hosted_io_not_projected;
            air_destroy(hosted_control); hosted_control = NULL;
            free(hosted_error); hosted_error = NULL;
            if (admitted) {
                HIRCFGExecutionWitness *saved_layout = hosted_method->execution_layout;
                hosted_method->execution_layout = NULL;
                hosted_control = air_synthesize(hosted_hir, hosted_dir, hosted_rir, NULL,
                                                &hosted_error);
                bool layout_collected = hosted_control != NULL &&
                    air_collect_dag_evidence(hosted_control, hosted_sem, &hosted_error);
                bool layout_verified = layout_collected &&
                    air_verify(hosted_control, NULL, &hosted_error) &&
                    air_drift_count(hosted_control) == 0;
                layout_denied = !layout_verified;
                layout_not_regenerated = hosted_method->execution_layout == NULL;
                air_destroy(hosted_control); hosted_control = NULL;
                free(hosted_error); hosted_error = NULL;
                hosted_method->execution_layout = saved_layout;
                hosted_control = air_synthesize(hosted_hir, hosted_dir, hosted_rir, NULL,
                                                &hosted_error);
                layout_restored = hosted_control != NULL &&
                    air_collect_dag_evidence(hosted_control, hosted_sem, &hosted_error) &&
                    air_verify(hosted_control, NULL, &hosted_error) &&
                    air_drift_count(hosted_control) == 0;
                air_destroy(hosted_control); hosted_control = NULL;
                free(hosted_error); hosted_error = NULL;

                const char *saved_parent_name = hosted_parent->name;
                size_t saved_decl_id = hosted_method->decl_id;
                ASTNode *saved_declaration_ast = hosted_method->declaration_ast;
                const char *saved_owner_name = hosted_method->owner_name;
                RIRScopeKind saved_scope_kind = hosted_scope->kind;
                const char *saved_scope_owner = hosted_scope->owner_name;
                uint32_t saved_scope_id = hosted_scope->source_syntax_id;
                for (unsigned fault = 0; fault < 8; fault++) {
                    if (fault == 0) hosted_parent->name = NULL;
                    if (fault == 1) hosted_parent->name = "OtherOwner";
                    if (fault == 2) hosted_method->decl_id = hosted_hir->decl_count;
                    if (fault == 3) hosted_method->declaration_ast = other_decl;
                    if (fault == 4) hosted_method->owner_name = "OtherOwner";
                    if (fault == 5) hosted_scope->kind = RIR_SCOPE_FUNCTION;
                    if (fault == 6) hosted_scope->owner_name = "OtherOwner";
                    if (fault == 7)
                        hosted_scope->source_syntax_id = ast_node_stable_id(hosted_decl);
                    hosted_control = air_synthesize(hosted_hir, hosted_dir, hosted_rir, NULL,
                                                    &hosted_error);
                    bool synthesized = hosted_control != NULL;
                    bool collected = hosted_control != NULL &&
                        air_collect_dag_evidence(hosted_control, hosted_sem, &hosted_error);
                    bool verified = collected && air_verify(hosted_control, NULL, &hosted_error) &&
                        air_drift_count(hosted_control) == 0;
                    bool denied = !verified;
                    air_destroy(hosted_control); hosted_control = NULL;
                    free(hosted_error); hosted_error = NULL;
                    hosted_parent->name = saved_parent_name;
                    hosted_method->decl_id = saved_decl_id;
                    hosted_method->declaration_ast = saved_declaration_ast;
                    hosted_method->owner_name = saved_owner_name;
                    hosted_scope->kind = saved_scope_kind;
                    hosted_scope->owner_name = saved_scope_owner;
                    hosted_scope->source_syntax_id = saved_scope_id;
                    hosted_control = air_synthesize(hosted_hir, hosted_dir, hosted_rir, NULL,
                                                    &hosted_error);
                    bool restored = hosted_control != NULL &&
                        air_collect_dag_evidence(hosted_control, hosted_sem, &hosted_error) &&
                        air_verify(hosted_control, NULL, &hosted_error) &&
                        air_drift_count(hosted_control) == 0;
                    air_destroy(hosted_control); hosted_control = NULL;
                    free(hosted_error); hosted_error = NULL;
                    printf("readfile hosted %s owner fault %u: synth=%d collect=%d verify=%d denied=%d restore=%d\n",
                           hosted_cases[case_i].label, fault, (int)synthesized,
                           (int)collected, (int)verified, (int)denied, (int)restored);
                    identity_denied = identity_denied && denied;
                    identity_restored = identity_restored && restored;
                }
            } else {
                identity_denied = false;
                identity_restored = false;
            }
        } else {
            identity_denied = false;
            identity_restored = false;
        }
        air_destroy(hosted_control);
        free(hosted_error);
        rir_destroy(hosted_rir);
        hir_destroy(hosted_hir);
        dir_destroy(hosted_dir);
        semantic_result_destroy(hosted_sem);
        ast_destroy(hosted_program);
        parser_destroy(hosted_parser);
        lexer_destroy(hosted_lexer);
        printf("readfile genuine hosted %s method: accepted=%d missing-layout=%d no-regeneration=%d restore=%d identity-denied=%d identity-restored=%d\n",
               hosted_cases[case_i].label, (int)admitted, (int)layout_denied,
               (int)layout_not_regenerated, (int)layout_restored,
               (int)identity_denied, (int)identity_restored);
        hosted_method_positive = hosted_method_positive && admitted;
        hosted_layout_denied = hosted_layout_denied && layout_denied;
        hosted_layout_not_regenerated = hosted_layout_not_regenerated &&
            layout_not_regenerated;
        hosted_layout_restored = hosted_layout_restored && layout_restored;
        hosted_identity_denied = hosted_identity_denied && identity_denied;
        hosted_identity_restored = hosted_identity_restored && identity_restored;
    }

    bool all_faults_denied = true;
    for (unsigned fault = 0; fault < 9; fault++) {
        air = air_synthesize(hir, dir, rir, NULL, &error);
        if (air == NULL || !air_collect_dag_evidence(air, sem, &error) ||
            !air_verify(air, NULL, &error) || air_drift_count(air) != 0) goto cleanup;
        bool found_io = false;
        for (size_t i = 0; i < air->boundary_count; i++) {
            const AIRBoundaryNode *boundary = &air->boundaries[i];
            if (boundary->kind == AIR_BOUNDARY_IO && boundary->ast == read_call &&
                boundary->source_name != NULL &&
                strcmp(boundary->source_name, "ReadFile") == 0 &&
                boundary->has_hir_cfg_evidence && boundary->has_rir_boundary_evidence)
                found_io = true;
        }
        air_destroy(air); air = NULL;
        free(error); error = NULL;
        if (!found_io) goto cleanup;

        RIROp saved = *io;
        if (fault == 0) io->kind = RIR_OP_READ;
        if (fault == 1) io->subject = NULL;
        if (fault == 2) io->subject = "WriteFile";
        if (fault == 3) io->ast = NULL;
        if (fault == 4) io->ast = defer_stmt;
        if (fault == 5) io->ast = ast_call_argument(read_call, 0);
        if (fault == 6) io->ast = ast_call_callee(read_call);
        if (fault == 7) io->has_source_statement_syntax_id = false;
        if (fault == 8) io->source_statement_syntax_id = ast_node_stable_id(other_stmt);
        air = air_synthesize(hir, dir, rir, NULL, &error);
        bool synthesized = air != NULL;
        bool missing_io = false, evidence_drift = false;
        bool denied = !synthesized;
        if (air != NULL) {
            for (size_t i = 0; i < air->boundary_count; i++) {
                const AIRBoundaryNode *boundary = &air->boundaries[i];
                if (boundary->kind == AIR_BOUNDARY_IO && boundary->ast == read_call &&
                    !boundary->has_rir_boundary_evidence) missing_io = true;
            }
            for (size_t i = 0; i < air->drift_count; i++)
                if (air->drifts[i].kind == AIR_DRIFT_BOUNDARY_EVIDENCE_MISSING)
                    evidence_drift = true;
            denied = missing_io && evidence_drift;
        }
        air_destroy(air); air = NULL;
        free(error); error = NULL;
        *io = saved;
        if (!denied) {
            printf("readfile deferred RIR fault %u accepted: air=%d missing_io=%d drift=%d\n",
                   fault, synthesized, missing_io, evidence_drift);
            all_faults_denied = false;
        }
    }
    /* The exact IO tuple in a foreign function cannot witness Main's deferred call. */
    size_t outside_op_count = outside_scope->op_count;
    RIROp *foreign_ops = (RIROp *)calloc(outside_op_count + 1, sizeof(RIROp));
    if (foreign_ops == NULL) goto cleanup;
    for (size_t i = 0; i < outside_op_count; i++)
        foreign_ops[i] = outside_scope->ops[i];
    foreign_ops[outside_op_count] = *io;
    RIRScope saved_outside = *outside_scope;
    RIROp saved_io = *io;
    io->kind = RIR_OP_READ;
    outside_scope->ops = foreign_ops;
    outside_scope->op_count = outside_op_count + 1;
    outside_scope->op_capacity = outside_op_count + 1;
    air = air_synthesize(hir, dir, rir, NULL, &error);
    bool foreign_synthesized = air != NULL;
    bool foreign_missing_io = false, foreign_evidence_drift = false;
    bool foreign_denied = !foreign_synthesized;
    if (air != NULL) {
        for (size_t i = 0; i < air->boundary_count; i++) {
            const AIRBoundaryNode *boundary = &air->boundaries[i];
            if (boundary->kind == AIR_BOUNDARY_IO && boundary->ast == read_call &&
                !boundary->has_rir_boundary_evidence) foreign_missing_io = true;
        }
        for (size_t i = 0; i < air->drift_count; i++)
            if (air->drifts[i].kind == AIR_DRIFT_BOUNDARY_EVIDENCE_MISSING)
                foreign_evidence_drift = true;
        foreign_denied = foreign_missing_io && foreign_evidence_drift;
    }
    air_destroy(air); air = NULL;
    free(error); error = NULL;
    *io = saved_io;
    *outside_scope = saved_outside;
    free(foreign_ops);
    if (!foreign_denied)
        printf("readfile deferred foreign RIR accepted: air=%d missing_io=%d drift=%d\n",
               foreign_synthesized, foreign_missing_io, foreign_evidence_drift);

    /* An executable IO row has exactly one matching RIR occurrence in its scope. */
    RIRScope saved_main = *main_scope;
    RIROp *duplicate_io = (RIROp *)calloc(saved_main.op_count + 1, sizeof(*duplicate_io));
    RIROp *without_io = (RIROp *)calloc(saved_main.op_count, sizeof(*without_io));
    if (duplicate_io == NULL || without_io == NULL) {
        free(duplicate_io);
        free(without_io);
        goto cleanup;
    }
    for (size_t i = 0; i < saved_main.op_count; i++)
        duplicate_io[i] = saved_main.ops[i];
    duplicate_io[saved_main.op_count] = saved_main.ops[io_index];
    main_scope->ops = duplicate_io;
    main_scope->op_count = saved_main.op_count + 1;
    main_scope->op_capacity = saved_main.op_count + 1;
    air = air_synthesize(hir, dir, rir, NULL, &error);
    bool duplicate_synthesized = air != NULL;
    bool duplicate_collected = air != NULL && air_collect_dag_evidence(air, sem, &error);
    bool duplicate_verified = duplicate_collected && air_verify(air, NULL, &error) &&
        air_drift_count(air) == 0;
    bool duplicate_rir_denied = !duplicate_verified;
    air_destroy(air); air = NULL;
    free(error); error = NULL;
    *main_scope = saved_main;
    air = air_synthesize(hir, dir, rir, NULL, &error);
    bool duplicate_rir_restored = air != NULL &&
        air_collect_dag_evidence(air, sem, &error) && air_verify(air, NULL, &error) &&
        air_drift_count(air) == 0;
    air_destroy(air); air = NULL;
    free(error); error = NULL;
    if (!duplicate_rir_denied || !duplicate_rir_restored)
        printf("readfile duplicate RIR IO: synth=%d collect=%d verify=%d restore=%d\n",
               duplicate_synthesized, duplicate_collected, duplicate_verified,
               duplicate_rir_restored);

    main_scope->ops = duplicate_io;
    main_scope->op_count = saved_main.op_count + 1;
    main_scope->op_capacity = saved_main.op_count + 1;
    main_scope->kind = RIR_SCOPE_METHOD;
    main_scope->owner_name = "Hosted";
    air = air_synthesize(hir, dir, rir, NULL, &error);
    bool method_duplicate_synthesized = air != NULL;
    bool method_duplicate_collected = air != NULL &&
        air_collect_dag_evidence(air, sem, &error);
    bool method_duplicate_verified = method_duplicate_collected &&
        air_verify(air, NULL, &error) && air_drift_count(air) == 0;
    bool method_duplicate_denied = !method_duplicate_verified;
    air_destroy(air); air = NULL;
    free(error); error = NULL;
    *main_scope = saved_main;
    air = air_synthesize(hir, dir, rir, NULL, &error);
    bool method_duplicate_restored = air != NULL &&
        air_collect_dag_evidence(air, sem, &error) && air_verify(air, NULL, &error) &&
        air_drift_count(air) == 0;
    air_destroy(air); air = NULL;
    free(error); error = NULL;
    if (!method_duplicate_denied || !method_duplicate_restored)
        printf("readfile method-kind duplicate RIR: synth=%d collect=%d verify=%d restore=%d\n",
               (int)method_duplicate_synthesized, (int)method_duplicate_collected,
               (int)method_duplicate_verified, (int)method_duplicate_restored);

    for (size_t i = 0, j = 0; i < saved_main.op_count; i++)
        if (i != io_index) without_io[j++] = saved_main.ops[i];
    main_scope->ops = without_io;
    main_scope->op_count = saved_main.op_count - 1;
    main_scope->op_capacity = saved_main.op_count - 1;
    air = air_synthesize(hir, dir, rir, NULL, &error);
    bool missing_synthesized = air != NULL;
    bool missing_collected = air != NULL && air_collect_dag_evidence(air, sem, &error);
    bool missing_verified = missing_collected && air_verify(air, NULL, &error) &&
        air_drift_count(air) == 0;
    bool missing_rir_denied = !missing_verified;
    air_destroy(air); air = NULL;
    free(error); error = NULL;
    *main_scope = saved_main;
    air = air_synthesize(hir, dir, rir, NULL, &error);
    bool missing_rir_restored = air != NULL &&
        air_collect_dag_evidence(air, sem, &error) && air_verify(air, NULL, &error) &&
        air_drift_count(air) == 0;
    air_destroy(air); air = NULL;
    free(error); error = NULL;
    free(duplicate_io);
    free(without_io);
    if (!missing_rir_denied || !missing_rir_restored)
        printf("readfile missing RIR IO: synth=%d collect=%d verify=%d restore=%d\n",
               missing_synthesized, missing_collected, missing_verified,
               missing_rir_restored);

    air = air_synthesize(hir, dir, rir, NULL, &error);
    if (air == NULL || !air_collect_dag_evidence(air, sem, &error) ||
        !air_verify(air, NULL, &error) || air_drift_count(air) != 0) goto cleanup;
    bool restored_io = false;
    for (size_t i = 0; i < air->boundary_count; i++) {
        const AIRBoundaryNode *boundary = &air->boundaries[i];
        if (boundary->kind == AIR_BOUNDARY_IO && boundary->ast == read_call &&
            boundary->source_name != NULL &&
            strcmp(boundary->source_name, "ReadFile") == 0 &&
            boundary->has_hir_cfg_evidence && boundary->has_rir_boundary_evidence)
            restored_io = true;
    }
    if (!restored_io) goto cleanup;
    AIRBoundaryNode *saved_boundaries = air->boundaries;
    size_t saved_boundary_count = air->boundary_count;
    size_t io_boundary_index = SIZE_MAX;
    for (size_t i = 0; i < saved_boundary_count; i++)
        if (saved_boundaries[i].kind == AIR_BOUNDARY_IO &&
            saved_boundaries[i].ast == read_call) io_boundary_index = i;
    if (io_boundary_index == SIZE_MAX) goto cleanup;
    AIRBoundaryNode *duplicate_boundary = (AIRBoundaryNode *)calloc(
        saved_boundary_count + 1, sizeof(*duplicate_boundary));
    if (duplicate_boundary == NULL) goto cleanup;
    for (size_t i = 0; i < saved_boundary_count; i++)
        duplicate_boundary[i] = saved_boundaries[i];
    duplicate_boundary[saved_boundary_count] = saved_boundaries[io_boundary_index];
    air->boundaries = duplicate_boundary;
    air->boundary_count = saved_boundary_count + 1;
    bool duplicate_air_denied = !air_verify(air, NULL, &error) ||
        air_drift_count(air) != 0;
    free(error); error = NULL;
    air->boundaries = saved_boundaries;
    air->boundary_count = saved_boundary_count;
    free(duplicate_boundary);
    bool duplicate_air_restored = air_verify(air, NULL, &error) &&
        air_drift_count(air) == 0;
    free(error); error = NULL;
    if (!duplicate_air_denied || !duplicate_air_restored)
        printf("readfile duplicate AIR IO boundary: refused=%d restore=%d\n",
               duplicate_air_denied, duplicate_air_restored);
    if (!duplicate_air_restored) goto cleanup;
    AIREvidenceNode *readfile_evidence = NULL;
    for (size_t i = 0; i < air->evidence_count; i++) {
        AIREvidenceNode *evidence = &air->evidence_nodes[i];
        if (evidence->kind != AIR_EVIDENCE_RIR_BOUNDARY ||
            evidence->boundary_index >= air->boundary_count ||
            air->boundaries[evidence->boundary_index].ast != read_call ||
            evidence->provider_name == NULL ||
            strcmp(evidence->provider_name, "Main") != 0) continue;
        readfile_evidence = evidence;
        break;
    }
    if (readfile_evidence == NULL) goto cleanup;
    const char *saved_provider_name = readfile_evidence->provider_name;
    readfile_evidence->provider_name = "Outside";
    bool foreign_provider_denied = !air_verify(air, NULL, &error) ||
        air_drift_count(air) != 0;
    free(error); error = NULL;
    readfile_evidence->provider_name = saved_provider_name;
    bool provider_restored = air_verify(air, NULL, &error) &&
        air_drift_count(air) == 0;
    if (!foreign_provider_denied)
        printf("readfile deferred AIR foreign provider accepted\n");
    printf("readfile duplicate RIR stage: synth=%d collect=%d verify=%d denied=%d restore=%d\n",
           (int)duplicate_synthesized, (int)duplicate_collected,
           (int)duplicate_verified, (int)duplicate_rir_denied,
           (int)duplicate_rir_restored);
    printf("readfile missing RIR stage: synth=%d collect=%d verify=%d denied=%d restore=%d\n",
           (int)missing_synthesized, (int)missing_collected,
           (int)missing_verified, (int)missing_rir_denied,
           (int)missing_rir_restored);
    printf("readfile duplicate AIR boundary: denied=%d restore=%d foreign=%d provider=%d\n",
           (int)duplicate_air_denied, (int)duplicate_air_restored,
           (int)foreign_denied, (int)foreign_provider_denied);
    printf("readfile RIR owner controls: missing_inventory=%d restore=%d method_duplicate=%d restore=%d\n",
           (int)missing_owner_denied, (int)missing_owner_restored,
           (int)method_duplicate_denied, (int)method_duplicate_restored);
    printf("readfile HIR owner projection: denied=%d restore=%d\n",
           (int)hir_projection_denied, (int)hir_projection_restored);
    if (!provider_restored) goto cleanup;
    ok = all_faults_denied && foreign_denied && duplicate_rir_denied &&
        duplicate_rir_restored && missing_rir_denied && missing_rir_restored &&
        duplicate_air_denied && foreign_provider_denied &&
        missing_owner_denied && missing_owner_restored &&
        method_duplicate_denied && method_duplicate_restored &&
        hir_projection_denied && hir_projection_restored &&
        dual_hir_denied && dual_hir_restored &&
        main_masks_denied && main_masks_restored &&
        triple_owner_denied && triple_owner_restored &&
        coherent_host_denied && coherent_host_restored &&
        scope_faults_denied && scope_faults_restored &&
        top_action_positive && top_action_restored && hosted_method_positive &&
        hosted_layout_denied && hosted_layout_not_regenerated &&
        hosted_layout_restored && hosted_identity_denied &&
        hosted_identity_restored;
cleanup:
    air_destroy(air);
    free(error);
    rir_destroy(rir);
    hir_destroy(hir);
    dir_destroy(dir);
    semantic_result_destroy(sem);
    ast_destroy(program);
    parser_destroy(parser);
    lexer_destroy(lexer);
    return ok;
