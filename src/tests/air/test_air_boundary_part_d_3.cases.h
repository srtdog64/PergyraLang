static bool
test_air_original_callable_inventory_cannot_disappear(void)
{
    const struct {
        const char *label;
        unsigned kind;
        const char *source;
    } cases[] = {
        { "Main", 0,
          "func Main()->Void{}" },
        { "intent", 1,
          "func Main()->Void{}"
          "intent ToString(value: Int) { success: value == 7; failure: false; }" },
        { "hosted", 2,
          "func Consume(text:String)->Int{return StringLength(text);}"
          "func Main()->Void{}"
          "subject Hosted { let id:Int; action Fetch(self)->Void {"
          "Log(Consume(ReadFile(\"tests/cases/backend_compare/string_io/io.txt\"))); } }" },
    };
    bool all_ok = true;
    const struct {
        const char *label;
        const char *source;
        bool implicit_main;
    } baseline_sources[] = {
        { "empty", "", false },
        { "top-level", "Log(9);", true },
    };
    for (size_t i = 0; i < sizeof(baseline_sources) / sizeof(baseline_sources[0]); i++) {
        Lexer *lexer = lexer_create(baseline_sources[i].source);
        Parser *parser = parser_create(lexer);
        ASTNode *program = parser_parse_program(parser);
        SemanticResult *sem = NULL;
        DIRProgram *dir = NULL;
        HIRProgram *hir = NULL;
        RIRProgram *rir = NULL;
        AIRProgram *air = NULL;
        char *error = NULL;
        bool source_shape = false, admitted = false;
        bool census_denied = false, census_not_regenerated = false;
        bool census_restored = false, foreign_program_denied = false;
        bool foreign_source_denied = false, rir_root_denied = false;
        bool rir_root_not_regenerated = false;
        if (program != NULL && !parser_has_error(parser)) {
            size_t count = ast_program_statement_count(program);
            ASTNode *main_decl = count == 1 ? ast_program_statement(program, 0) : NULL;
            source_shape = baseline_sources[i].implicit_main ?
                count == 1 && main_decl != NULL && main_decl->type == AST_FUNC_DECL &&
                    ast_declaration_name(main_decl) != NULL &&
                    strcmp(ast_declaration_name(main_decl), "Main") == 0 :
                count == 0;
        }
        if (source_shape) sem = semantic_analyze(program);
        if (sem != NULL && sem->success) {
            dir = dir_lower(sem->annotated_ast, &error);
            hir = hir_lower(sem->annotated_ast, &error);
            rir = rir_lower(sem->annotated_ast, &error);
            if (dir != NULL && hir != NULL && rir != NULL &&
                rir_enrich_with_hir_flow(rir, hir, &error)) {
                size_t expected = baseline_sources[i].implicit_main ? 1u : 0u;
                source_shape = source_shape && hir->item_count == expected &&
                    hir->decl_count == expected && hir->routine_count == expected &&
                    hir->function_count == expected && rir->scope_count == expected;
                air = air_synthesize(hir, dir, rir, NULL, &error);
                admitted = source_shape && air != NULL &&
                    air_collect_dag_evidence(air, sem, &error) &&
                    air_verify(air, NULL, &error) && air_drift_count(air) == 0;
            }
        }
        if (admitted) {
            air_destroy(air); air = NULL;
            free(error); error = NULL;
            HIRProgramExecutionWitness *original_census = hir->execution_census;
            hir->execution_census = NULL;
            bool missing_current = !hir_cfg_program_execution_current(hir,
                sem->annotated_ast);
            air = air_synthesize(hir, dir, rir, NULL, &error);
            bool missing_verified = air != NULL &&
                air_collect_dag_evidence(air, sem, &error) &&
                air_verify(air, NULL, &error) && air_drift_count(air) == 0;
            census_denied = missing_current && !missing_verified;
            census_not_regenerated = hir->execution_census == NULL;
            air_destroy(air); air = NULL;
            free(error); error = NULL;
            hir->execution_census = original_census;

            /* Borrowed copies do not acquire another program's issuance. */
            HIRProgram detached_hir = *hir;
            air = air_synthesize(&detached_hir, dir, rir, NULL, &error);
            bool foreign_verified = air != NULL &&
                air_collect_dag_evidence(air, sem, &error) &&
                air_verify(air, NULL, &error) && air_drift_count(air) == 0;
            foreign_program_denied = !hir_cfg_program_execution_current(
                &detached_hir, sem->annotated_ast) && !foreign_verified;
            air_destroy(air); air = NULL;
            free(error); error = NULL;
            ASTNode detached_source = *sem->annotated_ast;
            foreign_source_denied = !hir_cfg_program_execution_current(hir,
                &detached_source);

            ASTNode *original_rir_root = rir->program_root;
            rir->program_root = NULL;
            air = air_synthesize(hir, dir, rir, NULL, &error);
            bool rootless_verified = air != NULL &&
                air_collect_dag_evidence(air, sem, &error) &&
                air_verify(air, NULL, &error) && air_drift_count(air) == 0;
            rir_root_denied = !rootless_verified;
            rir_root_not_regenerated = rir->program_root == NULL;
            air_destroy(air); air = NULL;
            free(error); error = NULL;
            rir->program_root = original_rir_root;

            air = air_synthesize(hir, dir, rir, NULL, &error);
            census_restored = hir_cfg_program_execution_current(hir,
                sem->annotated_ast) && air != NULL &&
                air_collect_dag_evidence(air, sem, &error) &&
                air_verify(air, NULL, &error) && air_drift_count(air) == 0;
        }
        printf("readfile original %s source baseline: shape=%d admitted=%d\n",
               baseline_sources[i].label, (int)source_shape, (int)admitted);
        printf("readfile original %s program census: missing-denied=%d no-regeneration=%d foreign-program=%d foreign-source=%d missing-rir-root=%d root-no-regeneration=%d restore=%d\n",
               baseline_sources[i].label, (int)census_denied,
               (int)census_not_regenerated, (int)foreign_program_denied,
               (int)foreign_source_denied, (int)rir_root_denied,
               (int)rir_root_not_regenerated, (int)census_restored);
        all_ok = all_ok && source_shape && admitted && census_denied &&
            census_not_regenerated && foreign_program_denied &&
            foreign_source_denied && rir_root_denied &&
            rir_root_not_regenerated && census_restored;
        air_destroy(air);
        free(error);
        rir_destroy(rir);
        hir_destroy(hir);
        dir_destroy(dir);
        semantic_result_destroy(sem);
        ast_destroy(program);
        parser_destroy(parser);
        lexer_destroy(lexer);
    }
    for (size_t case_i = 0; case_i < sizeof(cases) / sizeof(cases[0]); case_i++) {
        Lexer *lexer = lexer_create(cases[case_i].source);
        Parser *parser = parser_create(lexer);
        ASTNode *program = parser_parse_program(parser);
        SemanticResult *sem = NULL;
        DIRProgram *dir = NULL;
        HIRProgram *hir = NULL;
        RIRProgram *rir = NULL;
        AIRProgram *air = NULL;
        char *error = NULL;
        bool setup = false, baseline = false;
        bool masks_denied = true, masks_not_regenerated = true;
        bool masks_restored = true, masks_executed = false;
        if (program == NULL || parser_has_error(parser)) goto case_cleanup;
        sem = semantic_analyze(program);
        if (sem == NULL || !sem->success) goto case_cleanup;
        size_t statement_count = ast_program_statement_count(sem->annotated_ast);
        ASTNode *owner = statement_count == 0 ? NULL :
            ast_program_statement(sem->annotated_ast, statement_count - 1);
        dir = dir_lower(sem->annotated_ast, &error);
        hir = hir_lower_with_semantic_facts(sem, NULL, &error);
        if (hir) rir = rir_lower_with_hir_facts(sem->annotated_ast, hir, &error);
        if (owner == NULL || ast_node_stable_id(owner) == 0 || dir == NULL ||
            hir == NULL || rir == NULL ||
            !rir_enrich_with_hir_flow(rir, hir, &error) ||
            hir->item_count == 0 || hir->decl_count == 0 ||
            hir->routine_count == 0 || rir->scope_count == 0)
            goto case_cleanup;
        const HIRTopLevelItem *item = &hir->items[hir->item_count - 1];
        const HIRDecl *decl = &hir->decls[hir->decl_count - 1];
        const HIRRoutine *routine = &hir->routines[hir->routine_count - 1];
        const RIRScope *scope = &rir->scopes[rir->scope_count - 1];
        setup = item->ast == owner && decl->ast == owner &&
            decl->id == hir->decl_count - 1 &&
            decl->source_syntax_id == ast_node_stable_id(owner) &&
            routine->routine_id == hir->routine_count &&
            routine->ast != NULL && scope->ast != NULL &&
            routine->source_syntax_id == ast_node_stable_id(routine->ast) &&
            scope->source_syntax_id == ast_node_stable_id(scope->ast);
        if (cases[case_i].kind == 0) {
            setup = setup && owner->type == AST_FUNC_DECL &&
                hir->function_count != 0 &&
                hir->functions[hir->function_count - 1] == owner &&
                routine->ast == owner && routine->decl_id == decl->id &&
                scope->ast == owner && scope->kind == RIR_SCOPE_FUNCTION;
        } else if (cases[case_i].kind == 1) {
            setup = setup && owner->type == AST_INTENT_DECL &&
                hir->intent_count != 0 &&
                hir->intents[hir->intent_count - 1] == owner &&
                dir->node_count != 0 && dir->intent_count != 0 &&
                dir->nodes[dir->node_count - 1].ast == owner &&
                dir->intents[dir->intent_count - 1].ast == owner &&
                dir->intents[dir->intent_count - 1].node_id ==
                    dir->nodes[dir->node_count - 1].id &&
                routine->ast == owner && routine->decl_id == decl->id &&
                scope->ast == owner && scope->kind == RIR_SCOPE_INTENT;
        } else {
            setup = setup && owner->type == AST_CLASS_DECL &&
                routine->is_hosted && routine->declaration_ast == owner &&
                routine->decl_id == decl->id && scope->kind == RIR_SCOPE_METHOD &&
                scope->ast == routine->ast && scope->owner_name != NULL &&
                strcmp(scope->owner_name, "Hosted") == 0;
        }
        if (!setup) goto case_cleanup;
        air = air_synthesize(hir, dir, rir, NULL, &error);
        baseline = air != NULL && air_collect_dag_evidence(air, sem, &error) &&
            air_verify(air, NULL, &error) && air_drift_count(air) == 0;
        air_destroy(air); air = NULL;
        free(error); error = NULL;
        if (!baseline) goto case_cleanup;

        size_t original_function_count = hir->function_count;
        size_t original_hir_intent_count = hir->intent_count;
        size_t original_routine_count = hir->routine_count;
        size_t original_scope_count = rir->scope_count;
        size_t original_node_count = dir->node_count;
        size_t original_intent_count = dir->intent_count;
        unsigned mask_limit = cases[case_i].kind == 0 ? 8u :
            (cases[case_i].kind == 1 ? 32u : 4u);
        for (unsigned mask = 1; mask < mask_limit; mask++) {
            bool remove_function = cases[case_i].kind == 0 && (mask & 1u) != 0;
            bool remove_hir_intent = cases[case_i].kind == 1 && (mask & 1u) != 0;
            bool remove_dir_node = cases[case_i].kind == 1 && (mask & 2u) != 0;
            bool remove_dir_info = cases[case_i].kind == 1 && (mask & 4u) != 0;
            bool remove_routine =
                (cases[case_i].kind == 0 && (mask & 2u) != 0) ||
                (cases[case_i].kind == 1 && (mask & 8u) != 0) ||
                (cases[case_i].kind == 2 && (mask & 1u) != 0);
            bool remove_scope =
                (cases[case_i].kind == 0 && (mask & 4u) != 0) ||
                (cases[case_i].kind == 1 && (mask & 16u) != 0) ||
                (cases[case_i].kind == 2 && (mask & 2u) != 0);
            hir->function_count = original_function_count - (remove_function ? 1u : 0u);
            hir->intent_count = original_hir_intent_count -
                (remove_hir_intent ? 1u : 0u);
            dir->node_count = original_node_count - (remove_dir_node ? 1u : 0u);
            dir->intent_count = original_intent_count - (remove_dir_info ? 1u : 0u);
            hir->routine_count = original_routine_count - (remove_routine ? 1u : 0u);
            rir->scope_count = original_scope_count - (remove_scope ? 1u : 0u);
            air = air_synthesize(hir, dir, rir, NULL, &error);
            bool synthesized = air != NULL;
            bool collected = air != NULL && air_collect_dag_evidence(air, sem, &error);
            bool verified = collected && air_verify(air, NULL, &error) &&
                air_drift_count(air) == 0;
            bool denied = !verified;
            bool not_regenerated = hir->item_count != 0 && hir->decl_count != 0 &&
                hir->items[hir->item_count - 1].ast == owner &&
                hir->decls[hir->decl_count - 1].ast == owner &&
                hir->function_count == original_function_count -
                    (remove_function ? 1u : 0u) &&
                hir->intent_count == original_hir_intent_count -
                    (remove_hir_intent ? 1u : 0u) &&
                dir->node_count == original_node_count -
                    (remove_dir_node ? 1u : 0u) &&
                dir->intent_count == original_intent_count -
                    (remove_dir_info ? 1u : 0u) &&
                hir->routine_count == original_routine_count -
                    (remove_routine ? 1u : 0u) &&
                rir->scope_count == original_scope_count -
                    (remove_scope ? 1u : 0u);
            air_destroy(air); air = NULL;
            free(error); error = NULL;
            hir->function_count = original_function_count;
            hir->intent_count = original_hir_intent_count;
            dir->node_count = original_node_count;
            dir->intent_count = original_intent_count;
            hir->routine_count = original_routine_count;
            rir->scope_count = original_scope_count;
            air = air_synthesize(hir, dir, rir, NULL, &error);
            bool restored = air != NULL &&
                air_collect_dag_evidence(air, sem, &error) &&
                air_verify(air, NULL, &error) && air_drift_count(air) == 0;
            air_destroy(air); air = NULL;
            free(error); error = NULL;
            printf("readfile original %s inventory mask %u: synth=%d collect=%d verify=%d denied=%d no-regeneration=%d restore=%d\n",
                   cases[case_i].label, mask, (int)synthesized, (int)collected,
                   (int)verified, (int)denied, (int)not_regenerated, (int)restored);
            masks_denied = masks_denied && denied;
            masks_not_regenerated = masks_not_regenerated && not_regenerated;
            masks_restored = masks_restored && restored;
            masks_executed = true;
        }
case_cleanup:
        printf("readfile original %s inventory census: setup=%d baseline=%d executed=%d all-denied=%d no-regeneration=%d all-restored=%d\n",
               cases[case_i].label, (int)setup, (int)baseline,
               (int)masks_executed, (int)masks_denied,
               (int)masks_not_regenerated, (int)masks_restored);
        all_ok = all_ok && setup && baseline && masks_executed &&
            masks_denied && masks_not_regenerated && masks_restored;
        air_destroy(air);
        free(error);
        rir_destroy(rir);
        hir_destroy(hir);
        dir_destroy(dir);
        semantic_result_destroy(sem);
        ast_destroy(program);
        parser_destroy(parser);
        lexer_destroy(lexer);
    }
    return all_ok;
}

static bool
test_air_rejects_foreign_dir_program_with_matching_numeric_root_id(void)
{
    const struct {
        const char *label;
        const char *source_a;
        const char *source_b;
        bool expects_readfile;
        bool expects_intent;
    } cases[] = {
        { "ReadFile Main versus empty DIR",
          "func Main()->Void{Log(ReadFile(\"tests/cases/backend_compare/string_io/io.txt\"));}",
          "", true, false },
        { "empty versus foreign empty DIR", "", "", false, false },
        { "intent versus foreign intent DIR",
          "func Main()->Void{}"
          "intent ToString(value: Int) { success: value == 7; failure: false; }",
          "func Main()->Void{}"
          "intent Other(value: Int) { success: value == 9; failure: false; }",
          false, true },
    };
    bool all_ok = true;
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        Lexer *lexer_a = lexer_create(cases[i].source_a);
        Lexer *lexer_b = lexer_create(cases[i].source_b);
        Parser *parser_a = parser_create(lexer_a);
        Parser *parser_b = parser_create(lexer_b);
        ASTNode *program_a = parser_parse_program(parser_a);
        ASTNode *program_b = parser_parse_program(parser_b);
        SemanticResult *sem_a = NULL, *sem_b = NULL;
        DIRProgram *dir_a = NULL, *dir_b = NULL;
        HIRProgram *hir_a = NULL, *hir_b = NULL;
        RIRProgram *rir_a = NULL, *rir_b = NULL;
        AIRProgram *air = NULL;
        char *error_a = NULL, *error_b = NULL;
        bool issued = false, baseline_a = false, baseline_b = false;
        bool cross_synthesized = false, cross_collected = false;
        bool cross_verified = false, cross_denied = false;
        bool original_origin_current = false, foreign_origin_denied = false;
        bool direct_join_ready = false, direct_join_denied = false;
        bool direct_join_restored = false;
        bool faults_executed = false, faults_denied = true;
        bool faults_not_regenerated = true, faults_restored = true;
        bool metadata_unchanged = false, restored = false;
        if (program_a == NULL || program_b == NULL ||
            parser_has_error(parser_a) || parser_has_error(parser_b))
            goto pair_cleanup;
        sem_a = semantic_analyze(program_a);
        sem_b = semantic_analyze(program_b);
        if (sem_a == NULL || sem_b == NULL || !sem_a->success || !sem_b->success)
            goto pair_cleanup;
        dir_a = dir_lower(sem_a->annotated_ast, &error_a);
        hir_a = hir_lower_with_semantic_facts(sem_a, NULL, &error_a);
        if (hir_a) rir_a = rir_lower_with_hir_facts(sem_a->annotated_ast, hir_a, &error_a);
        dir_b = dir_lower(sem_b->annotated_ast, &error_b);
        hir_b = hir_lower_with_semantic_facts(sem_b, NULL, &error_b);
        if (hir_b) rir_b = rir_lower_with_hir_facts(sem_b->annotated_ast, hir_b, &error_b);
        if (dir_a == NULL || hir_a == NULL || rir_a == NULL ||
            dir_b == NULL || hir_b == NULL || rir_b == NULL ||
            !rir_enrich_with_hir_flow(rir_a, hir_a, &error_a) ||
            !rir_enrich_with_hir_flow(rir_b, hir_b, &error_b))
            goto pair_cleanup;
        ASTNode *root_a = sem_a->annotated_ast;
        ASTNode *root_b = sem_b->annotated_ast;
        uint32_t root_id = ast_node_stable_id(root_a);
        size_t readfile_count = 0;
        for (size_t s = 0; s < rir_a->scope_count; s++)
            for (size_t op = 0; op < rir_a->scopes[s].op_count; op++) {
                const RIROp *row = &rir_a->scopes[s].ops[op];
                if (row->kind == RIR_OP_IO && row->subject != NULL &&
                    strcmp(row->subject, "ReadFile") == 0 && row->ast != NULL)
                    readfile_count++;
            }
        issued = root_a != root_b && root_id != 0 &&
            ast_node_stable_id(root_b) == root_id &&
            dir_a->source_program_syntax_id == root_id &&
            dir_b->source_program_syntax_id == root_id &&
            dir_a->program_root == root_a && dir_b->program_root == root_b &&
            dir_a->source_origin != NULL && dir_b->source_origin != NULL &&
            hir_a->source_program_syntax_id == root_id &&
            hir_b->source_program_syntax_id == root_id &&
            rir_a->program_root == root_a && rir_b->program_root == root_b &&
            dir_a->intent_count == (cases[i].expects_intent ? 1u : 0u) &&
            dir_b->intent_count == (cases[i].expects_intent ? 1u : 0u) &&
            readfile_count == (cases[i].expects_readfile ? 1u : 0u);
        if (!issued) goto pair_cleanup;
        air = air_synthesize(hir_a, dir_a, rir_a, NULL, &error_a);
        baseline_a = air != NULL && air_collect_dag_evidence(air, sem_a, &error_a) &&
            air_verify(air, NULL, &error_a) && air_drift_count(air) == 0;
        air_destroy(air); air = NULL;
        free(error_a); error_a = NULL;
        air = air_synthesize(hir_b, dir_b, rir_b, NULL, &error_b);
        baseline_b = air != NULL && air_collect_dag_evidence(air, sem_b, &error_b) &&
            air_verify(air, NULL, &error_b) && air_drift_count(air) == 0;
        air_destroy(air); air = NULL;
        free(error_b); error_b = NULL;
        if (!baseline_a || !baseline_b) goto pair_cleanup;

        original_origin_current = dir_source_program_current(dir_a, root_a) &&
            dir_source_program_current(dir_b, root_b);
        foreign_origin_denied = !dir_source_program_current(dir_b, root_a) &&
            !dir_source_program_current(dir_a, root_b);
        if (!original_origin_current) goto pair_cleanup;

        uint32_t original_dir_a_id = dir_a->source_program_syntax_id;
        uint32_t original_dir_b_id = dir_b->source_program_syntax_id;
        uint64_t original_dir_a_graph = dir_a->domain_graph_id;
        uint64_t original_dir_b_graph = dir_b->domain_graph_id;
        DIRNode *original_dir_a_nodes = dir_a->nodes;
        DIRNode *original_dir_b_nodes = dir_b->nodes;
        size_t original_dir_a_node_count = dir_a->node_count;
        size_t original_dir_b_node_count = dir_b->node_count;
        DIRIntentInfo *original_dir_a_intents = dir_a->intents;
        DIRIntentInfo *original_dir_b_intents = dir_b->intents;
        size_t original_dir_a_intent_count = dir_a->intent_count;
        size_t original_dir_b_intent_count = dir_b->intent_count;
        const ASTNode *original_dir_a_root = dir_a->program_root;
        const ASTNode *original_dir_b_root = dir_b->program_root;
        DIRSourceOriginWitness *original_dir_a_origin = dir_a->source_origin;
        DIRSourceOriginWitness *original_dir_b_origin = dir_b->source_origin;
        ASTNode *original_rir_a_root = rir_a->program_root;
        ASTNode *original_rir_b_root = rir_b->program_root;

        /* A foreign root has the same numeric syntax ID; only the issued
           program identity and its borrowed witness distinguish it. */
        faults_executed = true;
        for (size_t fault = 0; fault < 4; fault++) {
            if (fault == 0) dir_a->program_root = NULL;
            if (fault == 1) dir_a->program_root = root_b;
            if (fault == 2) dir_a->source_origin = NULL;
            if (fault == 3) dir_a->source_origin = original_dir_b_origin;
            bool current = dir_source_program_current(dir_a, root_a);
            air = air_synthesize(hir_a, dir_a, rir_a, NULL, &error_a);
            bool synthesized = air != NULL;
            bool collected = synthesized &&
                air_collect_dag_evidence(air, sem_a, &error_a);
            bool verified = collected && air_verify(air, NULL, &error_a) &&
                air_drift_count(air) == 0;
            bool unchanged = dir_a->program_root ==
                    (fault == 0 ? NULL : fault == 1 ? root_b : original_dir_a_root) &&
                dir_a->source_origin ==
                    (fault == 2 ? NULL : fault == 3 ? original_dir_b_origin :
                     original_dir_a_origin);
            printf("readfile foreign DIR %s fault=%zu: current=%d synth=%d collect=%d verify=%d unchanged=%d\n",
                   cases[i].label, fault, (int)current, (int)synthesized,
                   (int)collected, (int)verified, (int)unchanged);
            faults_denied = faults_denied && !current && !verified;
            faults_not_regenerated = faults_not_regenerated && unchanged;
            air_destroy(air); air = NULL;
            free(error_a); error_a = NULL;
            dir_a->program_root = original_dir_a_root;
            dir_a->source_origin = original_dir_a_origin;
            bool current_restored = dir_source_program_current(dir_a, root_a);
            air = air_synthesize(hir_a, dir_a, rir_a, NULL, &error_a);
            bool air_restored = air != NULL &&
                air_collect_dag_evidence(air, sem_a, &error_a) &&
                air_verify(air, NULL, &error_a) && air_drift_count(air) == 0;
            faults_restored = faults_restored && current_restored && air_restored;
            printf("readfile foreign DIR %s fault=%zu restore: current=%d AIR=%d\n",
                   cases[i].label, fault, (int)current_restored,
                   (int)air_restored);
            air_destroy(air); air = NULL;
            free(error_a); error_a = NULL;
        }

        /* An AIR projection built without RIR must still join that RIR with
           the same original DIR; an empty IO set cannot erase the owner. */
        air = air_synthesize(hir_a, dir_a, NULL, NULL, &error_a);
        direct_join_ready = air != NULL;
        direct_join_denied = direct_join_ready &&
            !air_collect_rir_evidence(air, rir_a, hir_a, dir_b, &error_a);
        air_destroy(air); air = NULL;
        free(error_a); error_a = NULL;
        air = air_synthesize(hir_a, dir_a, NULL, NULL, &error_a);
        direct_join_restored = air != NULL &&
            air_collect_rir_evidence(air, rir_a, hir_a, dir_a, &error_a) &&
            air_collect_dag_evidence(air, sem_a, &error_a) &&
            air_verify(air, NULL, &error_a) && air_drift_count(air) == 0;
        air_destroy(air); air = NULL;
        free(error_a); error_a = NULL;

        air = air_synthesize(hir_a, dir_b, rir_a, NULL, &error_a);
        cross_synthesized = air != NULL;
        cross_collected = air != NULL && air_collect_dag_evidence(air, sem_a, &error_a);
        cross_verified = cross_collected && air_verify(air, NULL, &error_a) &&
            air_drift_count(air) == 0;
        cross_denied = !cross_verified;
        air_destroy(air); air = NULL;
        free(error_a); error_a = NULL;
        metadata_unchanged = dir_a->source_program_syntax_id == original_dir_a_id &&
            dir_b->source_program_syntax_id == original_dir_b_id &&
            dir_a->program_root == original_dir_a_root &&
            dir_b->program_root == original_dir_b_root &&
            dir_a->source_origin == original_dir_a_origin &&
            dir_b->source_origin == original_dir_b_origin &&
            dir_a->domain_graph_id == original_dir_a_graph &&
            dir_b->domain_graph_id == original_dir_b_graph &&
            dir_a->nodes == original_dir_a_nodes &&
            dir_b->nodes == original_dir_b_nodes &&
            dir_a->node_count == original_dir_a_node_count &&
            dir_b->node_count == original_dir_b_node_count &&
            dir_a->intents == original_dir_a_intents &&
            dir_b->intents == original_dir_b_intents &&
            dir_a->intent_count == original_dir_a_intent_count &&
            dir_b->intent_count == original_dir_b_intent_count &&
            rir_a->program_root == original_rir_a_root &&
            rir_b->program_root == original_rir_b_root &&
            ast_node_stable_id(root_a) == root_id &&
            ast_node_stable_id(root_b) == root_id;
        air = air_synthesize(hir_a, dir_a, rir_a, NULL, &error_a);
        restored = air != NULL && air_collect_dag_evidence(air, sem_a, &error_a) &&
            air_verify(air, NULL, &error_a) && air_drift_count(air) == 0;
pair_cleanup:
        printf("readfile foreign DIR %s: issued=%d baseline-A=%d baseline-B=%d origin=%d foreign-origin-denied=%d faults=%d/%d/%d/%d join=%d/%d/%d cross-synth=%d cross-collect=%d cross-verify=%d denied=%d unchanged=%d restore=%d\n",
               cases[i].label, (int)issued, (int)baseline_a, (int)baseline_b,
               (int)original_origin_current, (int)foreign_origin_denied,
               (int)faults_executed, (int)faults_denied,
               (int)faults_not_regenerated, (int)faults_restored,
               (int)direct_join_ready, (int)direct_join_denied,
               (int)direct_join_restored,
               (int)cross_synthesized, (int)cross_collected,
               (int)cross_verified, (int)cross_denied,
               (int)metadata_unchanged, (int)restored);
        all_ok = all_ok && issued && baseline_a && baseline_b &&
            original_origin_current && foreign_origin_denied &&
            faults_executed && faults_denied && faults_not_regenerated &&
            faults_restored && direct_join_ready && direct_join_denied &&
            direct_join_restored && cross_denied && metadata_unchanged &&
            restored;
        air_destroy(air);
        free(error_a);
        free(error_b);
        rir_destroy(rir_a);
        rir_destroy(rir_b);
        hir_destroy(hir_a);
        hir_destroy(hir_b);
        dir_destroy(dir_a);
        dir_destroy(dir_b);
        semantic_result_destroy(sem_a);
        semantic_result_destroy(sem_b);
        ast_destroy(program_a);
        ast_destroy(program_b);
        parser_destroy(parser_a);
        parser_destroy(parser_b);
        lexer_destroy(lexer_a);
        lexer_destroy(lexer_b);
    }
    return all_ok;
}
