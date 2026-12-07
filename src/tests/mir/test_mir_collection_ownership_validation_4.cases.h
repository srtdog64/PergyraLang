static void
test_mir_collection_ownership_validation_4(void)
{
    {
        const struct {
            const char *label;
            const char *source_a;
            const char *source_b;
            bool same_name_rir;
        } pairs[] = {
            { "ReadFile Main/empty", "func Main()->Void{Log(ReadFile(\"tests/cases/backend_compare/string_io/io.txt\"));}", "", false },
            { "empty/empty", "", "", false },
            { "intent/foreign intent",
              "func Main()->Void{}intent ToString(value:Int){success:value==7;failure:false;}",
              "func Main()->Void{}intent Other(value:Int){success:value==9;failure:false;}", false },
            { "same-name Main/foreign Main",
              "func Main()->Void{Log(ReadFile(\"tests/cases/backend_compare/string_io/io.txt\"));}",
              "func Main()->Void{Log(ReadFile(\"foreign-input.txt\"));}", true },
        };
        for (size_t p = 0; p < sizeof(pairs) / sizeof(pairs[0]); p++) {
            const char *sources[] = { pairs[p].source_a, pairs[p].source_b };
            Lexer *lexers[2] = { NULL, NULL };
            Parser *parsers[2] = { NULL, NULL };
            ASTNode *programs[2] = { NULL, NULL };
            SemanticResult *semantics[2] = { NULL, NULL };
            HIRProgram *hirs[2] = { NULL, NULL };
            DIRProgram *dirs[2] = { NULL, NULL };
            RIRProgram *rirs[2] = { NULL, NULL };
            MIRLowerRequest requests[2];
            bool baselines[2] = { false, false };
            bool issued = false, denied = false, restored = false;
            char *error = NULL;
            for (size_t i = 0; i < 2; i++) {
                lexers[i] = lexer_create(sources[i]);
                parsers[i] = parser_create(lexers[i]);
                programs[i] = parser_parse_program(parsers[i]);
                if (programs[i] == NULL || parser_has_error(parsers[i]))
                    continue;
                semantics[i] = semantic_analyze(programs[i]);
                if (semantics[i] == NULL || !semantics[i]->success)
                    continue;
                hirs[i] = hir_lower_with_semantic_facts(semantics[i], NULL, &error);
                free(error); error = NULL;
                if (hirs[i] != NULL)
                    dirs[i] = dir_lower_with_hir_facts(semantics[i]->annotated_ast,
                        hirs[i], &error);
                free(error); error = NULL;
                rirs[i] = rir_lower(semantics[i]->annotated_ast, &error);
                free(error); error = NULL;
                if (hirs[i] == NULL || dirs[i] == NULL || rirs[i] == NULL ||
                    !rir_enrich_with_hir_flow(rirs[i], hirs[i], &error))
                    continue;
                free(error); error = NULL;
                mir_lower_request_init(&requests[i], hirs[i], rirs[i], semantics[i]);
                mir_lower_request_bind_dir(&requests[i], dirs[i]);
                MIRProgram *probe = mir_lower(&requests[i], &error);
                baselines[i] = probe != NULL && mir_validate(probe, NULL);
                mir_destroy(probe);
                free(error); error = NULL;
            }
            if (baselines[0] && baselines[1]) {
                issued = programs[0] != programs[1] &&
                    programs[0]->stable_id != 0 &&
                    programs[0]->stable_id == programs[1]->stable_id &&
                    dirs[0]->source_program_syntax_id == dirs[1]->source_program_syntax_id;
                mir_lower_request_bind_dir(&requests[0], dirs[1]);
                MIRProgram *probe = mir_lower(&requests[0], &error);
                denied = probe == NULL;
                mir_destroy(probe);
                free(error); error = NULL;
                mir_lower_request_bind_dir(&requests[0], dirs[0]);
                probe = mir_lower(&requests[0], &error);
                restored = probe != NULL && mir_validate(probe, NULL);
                mir_destroy(probe);
                free(error); error = NULL;
            }
            printf("\n  MIR foreign DIR %s: baseline-A=%d baseline-B=%d issued=%d denied=%d restore=%d\n",
                pairs[p].label, (int)baselines[0], (int)baselines[1],
                (int)issued, (int)denied, (int)restored);
            TEST("MIR source admission rejects foreign same-ID DIR and restores the original");
            EXPECT(baselines[0] && baselines[1] && issued && denied && restored);
            if (baselines[0] && baselines[1] && issued && restored) {
                const ASTNode *original_root = dirs[0]->program_root;
                DIRSourceOriginWitness *original_origin = dirs[0]->source_origin;
                uint32_t original_id = dirs[0]->source_program_syntax_id;
                const char *mutations[] = {
                    "missing root", "same-ID foreign root", "missing witness",
                    "foreign witness", "detached DIR owner", "missing source ID",
                };
                for (size_t m = 0; m < sizeof(mutations) / sizeof(mutations[0]); m++) {
                    DIRProgram detached = *dirs[0];
                    DIRProgram *target = m == 4 ? &detached : dirs[0];
                    if (m == 0) target->program_root = NULL;
                    if (m == 1) target->program_root = programs[1];
                    if (m == 2) target->source_origin = NULL;
                    if (m == 3) target->source_origin = dirs[1]->source_origin;
                    if (m == 5) target->source_program_syntax_id = 0;
                    const ASTNode *mutated_root = target->program_root;
                    DIRSourceOriginWitness *mutated_origin = target->source_origin;
                    uint32_t mutated_id = target->source_program_syntax_id;
                    bool origin_denied = !dir_source_program_current(target, programs[0]);
                    bool validation_denied = !dir_validate(target, NULL);
                    mir_lower_request_bind_dir(&requests[0], target);
                    MIRProgram *probe = mir_lower(&requests[0], &error);
                    bool entry_denied = probe == NULL;
                    mir_destroy(probe);
                    free(error); error = NULL;
                    bool no_regeneration = target->program_root == mutated_root &&
                        target->source_origin == mutated_origin &&
                        target->source_program_syntax_id == mutated_id;
                    dirs[0]->program_root = original_root;
                    dirs[0]->source_origin = original_origin;
                    dirs[0]->source_program_syntax_id = original_id;
                    mir_lower_request_bind_dir(&requests[0], dirs[0]);
                    probe = mir_lower(&requests[0], &error);
                    bool exact_restore = probe != NULL && mir_validate(probe, NULL) &&
                        dir_source_program_current(dirs[0], programs[0]) &&
                        dirs[0]->source_origin == original_origin;
                    mir_destroy(probe);
                    free(error); error = NULL;
                    printf("\n  MIR DIR origin %s/%s: query-deny=%d validate-deny=%d entry-deny=%d no-regeneration=%d restore=%d\n",
                        pairs[p].label, mutations[m], (int)origin_denied,
                        (int)validation_denied, (int)entry_denied,
                        (int)no_regeneration, (int)exact_restore);
                    TEST("MIR DIR origin mutation refuses without reissuing and restores exactly");
                    EXPECT(origin_denied && validation_denied && entry_denied &&
                        no_regeneration && exact_restore);
                }
                DIRProgram *foreign_hir = dir_lower_with_hir_facts(
                    programs[0], hirs[1], &error);
                bool foreign_hir_denied = foreign_hir == NULL;
                dir_destroy(foreign_hir);
                free(error); error = NULL;
                DIRProgram *same_hir = dir_lower_with_hir_facts(
                    programs[0], hirs[0], &error);
                bool same_hir_admitted = same_hir != NULL &&
                    dir_source_program_current(same_hir, programs[0]);
                dir_destroy(same_hir);
                free(error); error = NULL;
                TEST("DIR issuer rejects foreign same-ID HIR and accepts original HIR");
                EXPECT(foreign_hir_denied && same_hir_admitted);

                if (pairs[p].same_name_rir && rirs[0]->scope_count == 1 &&
                    rirs[1]->scope_count == 1) {
                    const char *rir_mutations[] = {
                        "whole foreign RIR", "missing root", "relabeled root",
                        "relabeled root and scope", "foreign scope under original RIR",
                        "missing scope", "duplicate original scope",
                    };
                    for (size_t m = 0; m < sizeof(rir_mutations) / sizeof(rir_mutations[0]); m++) {
                        RIRProgram *selected = m >= 4 ? rirs[0] : rirs[1];
                        ASTNode *saved_root = selected->program_root;
                        RIRScope *saved_scopes = selected->scopes;
                        RIRScope saved_scope = saved_scopes[0];
                        size_t saved_count = selected->scope_count;
                        RIRScope duplicate_scopes[2] = { saved_scope, saved_scope };
                        if (m == 1) selected->program_root = NULL;
                        if (m == 2 || m == 3) selected->program_root = programs[0];
                        if (m == 3) selected->scopes[0].program_root = programs[0];
                        if (m == 4) {
                            selected->scopes[0] = rirs[1]->scopes[0];
                            selected->scopes[0].program_root = programs[0];
                        }
                        if (m == 5) selected->scope_count = 0;
                        if (m == 6) {
                            selected->scopes = duplicate_scopes;
                            selected->scope_count = 2;
                        }
                        ASTNode *mutated_root = selected->program_root;
                        RIRScope *mutated_scopes = selected->scopes;
                        size_t mutated_count = selected->scope_count;
                        ASTNode *mutated_ast = selected->scopes[0].ast;
                        uint32_t mutated_id = selected->scopes[0].source_syntax_id;
                        requests[0].rir = selected;
                        MIRProgram *probe = mir_lower(&requests[0], &error);
                        bool entry_denied = probe == NULL;
                        mir_destroy(probe);
                        free(error); error = NULL;
                        bool no_regeneration = selected->program_root == mutated_root &&
                            selected->scopes == mutated_scopes &&
                            selected->scope_count == mutated_count &&
                            selected->scopes[0].ast == mutated_ast &&
                            selected->scopes[0].source_syntax_id == mutated_id;
                        selected->program_root = saved_root;
                        selected->scopes = saved_scopes;
                        selected->scopes[0] = saved_scope;
                        selected->scope_count = saved_count;
                        requests[0].rir = rirs[0];
                        probe = mir_lower(&requests[0], &error);
                        bool exact_restore = probe != NULL && mir_validate(probe, NULL);
                        mir_destroy(probe);
                        free(error); error = NULL;
                        printf("\n  MIR RIR origin %s: entry-deny=%d no-regeneration=%d restore=%d\n",
                            rir_mutations[m], (int)entry_denied,
                            (int)no_regeneration, (int)exact_restore);
                        TEST("MIR consumes unique original RIR scope identity, never name-only facts");
                        EXPECT(entry_denied && no_regeneration && exact_restore);
                    }
                }
            }
            free(error);
            for (size_t i = 0; i < 2; i++) {
                rir_destroy(rirs[i]); dir_destroy(dirs[i]); hir_destroy(hirs[i]);
                semantic_result_destroy(semantics[i]); ast_destroy(programs[i]);
                parser_destroy(parsers[i]); lexer_destroy(lexers[i]);
            }
        }
    }
    {
        const char *source =
            "func Load(path:String)->String{return ReadFile(path);}"
            "func Main()->Void{let risk:Array<String> = [Concat(\"he\",\"ap\")];"
            "var rows:Array<String> = [];let alternate:String = \"missing-result-source-probe.txt\";"
            "let loaded:String = ReadFile(\"tests/cases/backend_compare/string_io/io.txt\");"
            "ArrayPush(rows,loaded);Log(rows[0]);Log(risk[0]);}";
        Lexer *lexer = lexer_create(source);
        Parser *parser = parser_create(lexer);
        ASTNode *ast = parser_parse_program(parser);
        SemanticResult *sem = ast != NULL && !parser_has_error(parser) ? semantic_analyze(ast) : NULL;
        HIRProgram *readfile_hir = NULL;
        DIRProgram *readfile_dir = NULL;
        RIRProgram *readfile_rir = NULL;
        MIRProgram *readfile_mir = NULL;
        char *error = NULL;
        if (sem != NULL && sem->success) {
            readfile_hir = hir_lower_with_semantic_facts(sem, NULL, &error);
            if (readfile_hir != NULL)
                readfile_dir = dir_lower_with_hir_facts(sem->annotated_ast,
                    readfile_hir, &error);
            readfile_rir = rir_lower(sem->annotated_ast, &error);
            if (readfile_hir != NULL && readfile_rir != NULL &&
                rir_enrich_with_hir_flow(readfile_rir, readfile_hir, &error) &&
                readfile_dir != NULL && dir_validate(readfile_dir, &error)) {
                MIRLowerRequest request;
                mir_lower_request_init(&request, readfile_hir, readfile_rir, sem);
                mir_lower_request_bind_dir(&request, readfile_dir);
                readfile_mir = mir_lower(&request, &error);
            }
        }
        bool lowered = readfile_mir != NULL;
        MIRRoutine *main_routine = lowered ? find_mir_routine_mut(readfile_mir,
            "Main", MIR_SCOPE_FUNCTION) : NULL;
        MIRRoutine *load_routine = lowered ? find_mir_routine_mut(readfile_mir,
            "Load", MIR_SCOPE_FUNCTION) : NULL;
        const ASTNode *program = readfile_mir == NULL ? NULL :
            readfile_mir->collection_effect_source_program;
        ASTNode *load_ast = program == NULL ? NULL : ast_program_statement(program, 0);
        ASTNode *main_ast = program == NULL ? NULL : ast_program_statement(program, 1);
        ASTNode *load_return = load_ast == NULL ? NULL :
            ast_block_statement(ast_func_body(load_ast), 0);
        ASTNode *load_call = load_return == NULL ? NULL : ast_return_value(load_return);
        ASTNode *body = main_ast == NULL ? NULL : ast_func_body(main_ast);
        ASTNode *alternate = body == NULL ? NULL : ast_block_statement(body, 2);
        ASTNode *alternate_value = alternate == NULL ? NULL : ast_let_initializer(alternate);
        ASTNode *birth = body == NULL ? NULL : ast_block_statement(body, 3);
        ASTNode *call = birth == NULL ? NULL : ast_let_initializer(birth);
        MIRInstruction *birth_inst = NULL, *load_return_inst = NULL;
        MIRBasicBlock *birth_block = NULL;
        size_t birth_index = 0;
        for (size_t b = 0; main_routine != NULL && b < main_routine->block_count; b++)
            for (size_t i = 0; i < main_routine->blocks[b].instruction_count; i++) {
                MIRInstruction *inst = &main_routine->blocks[b].instructions[i];
                if (inst->kind == MIR_INST_DEF && inst->ast == birth) {
                    birth_inst = inst;
                    birth_block = &main_routine->blocks[b];
                    birth_index = i;
                }
            }
        for (size_t b = 0; load_routine != NULL && b < load_routine->block_count; b++)
            for (size_t i = 0; i < load_routine->blocks[b].instruction_count; i++) {
                MIRInstruction *inst = &load_routine->blocks[b].instructions[i];
                if (inst->kind == MIR_INST_RETURN && inst->expr0 == load_call)
                    load_return_inst = inst;
            }
        PgyCollectionEffectView view = {0};
        bool control = lowered && main_routine != NULL && load_routine != NULL &&
            call != NULL && call->type == AST_CALL && alternate_value != NULL &&
            load_call != NULL && load_call->type == AST_CALL &&
            birth_inst != NULL && birth_inst->expr0 == call && birth_block != NULL &&
            load_return_inst != NULL &&
            semantic_collection_effect_snapshot_current(readfile_mir->collection_effect_snapshot,
                program, &view) && view.independent_string_result_count == 2 &&
            mir_validate_collection_effect_evidence(readfile_mir, NULL, NULL) &&
            mir_validate(readfile_mir, NULL) &&
            mir_validate_emission_contract(main_routine,
                main_routine->has_cleanup_block, false, NULL) &&
            mir_validate_emission_contract(load_routine,
                load_routine->has_cleanup_block, false, NULL);
        TEST("MIR ReadFile direct and RETURN results have an admitted independent source ledger");
        EXPECT(control);
        if (control) {
            const PgyCollectionEffectSnapshot *snapshot = readfile_mir->collection_effect_snapshot;
            bool original_evaluation = semantic_collection_effect_snapshot_source_evaluation(
                snapshot, main_routine->source_syntax_id, call);
            bool original_return = semantic_collection_effect_snapshot_source_return(
                snapshot, load_routine->source_syntax_id, load_return, load_call);
            TEST("MIR ReadFile original actual and RETURN roles are current");
            EXPECT(original_evaluation && original_return);

            size_t saved_hir_routines = readfile_hir->routine_count;
            size_t saved_hir_functions = readfile_hir->function_count;
            readfile_hir->routine_count = 0;
            readfile_hir->function_count = 0;
            bool missing_hir_caller = !hir_collection_effect_snapshot_current(
                sem, readfile_hir, NULL);
            MIRLowerRequest missing_request;
            mir_lower_request_init(&missing_request, readfile_hir, readfile_rir, sem);
            mir_lower_request_bind_dir(&missing_request, readfile_dir);
            MIRProgram *missing_projection = mir_lower(&missing_request, NULL);
            bool missing_hir_lowering = missing_projection == NULL;
            mir_destroy(missing_projection);
            readfile_hir->routine_count = saved_hir_routines;
            readfile_hir->function_count = saved_hir_functions;
            TEST("ReadFile original caller ledger rejects whole HIR callable erasure");
            EXPECT(missing_hir_caller && missing_hir_lowering);
            TEST("ReadFile exact HIR callable inventory restores its original ledger");
            EXPECT(hir_collection_effect_snapshot_current(sem, readfile_hir, NULL));

            size_t saved_mir_routines = readfile_mir->routine_count;
            size_t saved_mir_functions = readfile_mir->function_count;
            readfile_mir->routine_count = 0;
            readfile_mir->function_count = 0;
            bool missing_mir_ledger = !mir_validate_collection_effect_evidence(
                readfile_mir, NULL, NULL);
            bool missing_mir_full = !mir_validate(readfile_mir, NULL);
            bool missing_mir_scoped = !mir_validate_collection_effect_evidence(
                readfile_mir, main_routine, NULL);
            bool missing_mir_emit = !mir_validate_emission_contract(main_routine,
                main_routine->has_cleanup_block, false, NULL);
            readfile_mir->routine_count = saved_mir_routines;
            readfile_mir->function_count = saved_mir_functions;
            TEST("ReadFile retained caller ledger rejects whole MIR callable erasure");
            EXPECT(missing_mir_ledger);
            TEST("ReadFile whole MIR callable erasure rejects full program validation");
            EXPECT(missing_mir_full);
            TEST("ReadFile erased caller cannot pass scoped or emission validation");
            EXPECT(missing_mir_scoped && missing_mir_emit);
            TEST("ReadFile exact MIR callable inventory restores every boundary");
            EXPECT(mir_validate_collection_effect_evidence(readfile_mir, NULL, NULL) &&
                mir_validate(readfile_mir, NULL) &&
                mir_validate_emission_contract(main_routine,
                    main_routine->has_cleanup_block, false, NULL));

            ASTNode *saved_actual = call->data.call.arguments[0];
            call->data.call.arguments[0] = alternate_value;
            bool slot_evidence = !mir_validate_collection_effect_evidence(readfile_mir, main_routine, NULL);
            bool slot_full = !mir_validate(readfile_mir, NULL);
            bool slot_emit = !mir_validate_emission_contract(main_routine,
                main_routine->has_cleanup_block, false, NULL);
            call->data.call.arguments[0] = saved_actual;
            TEST("MIR ReadFile original AST and executable call-slot crosswire is rejected");
            EXPECT(slot_evidence && slot_full && slot_emit &&
                mir_validate_collection_effect_evidence(readfile_mir, main_routine, NULL));

            ASTNode detached = *call;
            ASTNode *detached_actuals[1] = {alternate_value};
            detached.data.call.arguments = detached_actuals;
            ASTNode *saved_birth = birth_inst->expr0;
            birth_inst->expr0 = &detached;
            bool root_evidence = !mir_validate_collection_effect_evidence(readfile_mir, main_routine, NULL);
            bool root_full = !mir_validate(readfile_mir, NULL);
            bool root_emit = !mir_validate_emission_contract(main_routine,
                main_routine->has_cleanup_block, false, NULL);
            birth_inst->expr0 = saved_birth;
            TEST("MIR ReadFile DEF cannot substitute a detached same-ID actual root");
            EXPECT(root_evidence && root_full && root_emit &&
                mir_validate_collection_effect_evidence(readfile_mir, main_routine, NULL));

            ASTNode *saved_return = load_return_inst->expr0;
            load_return_inst->expr0 = call;
            bool return_evidence = !mir_validate_collection_effect_evidence(readfile_mir, load_routine, NULL);
            bool return_full = !mir_validate(readfile_mir, NULL);
            bool return_emit = !mir_validate_emission_contract(load_routine,
                load_routine->has_cleanup_block, false, NULL);
            load_return_inst->expr0 = saved_return;
            TEST("MIR ReadFile RETURN cannot adopt another caller's result");
            EXPECT(return_evidence && return_full && return_emit &&
                mir_validate_collection_effect_evidence(readfile_mir, load_routine, NULL));

            uint32_t caller_id = main_routine->source_syntax_id;
            main_routine->source_syntax_id = load_routine->source_syntax_id;
            bool caller_evidence = !mir_validate_collection_effect_evidence(readfile_mir, main_routine, NULL);
            bool caller_full = !mir_validate(readfile_mir, NULL);
            bool caller_emit = !mir_validate_emission_contract(main_routine,
                main_routine->has_cleanup_block, false, NULL);
            main_routine->source_syntax_id = caller_id;
            TEST("MIR ReadFile result claim cannot be replayed under another caller");
            EXPECT(caller_evidence && caller_full && caller_emit &&
                mir_validate_collection_effect_evidence(readfile_mir, main_routine, NULL));

            PgyCollectionEffectSnapshot *saved_snapshot = readfile_mir->collection_effect_snapshot;
            readfile_mir->collection_effect_snapshot = NULL;
            bool missing_evidence = !mir_validate_collection_effect_evidence(readfile_mir, main_routine, NULL);
            bool missing_full = !mir_validate(readfile_mir, NULL);
            bool missing_emit = !mir_validate_emission_contract(main_routine,
                main_routine->has_cleanup_block, false, NULL);
            readfile_mir->collection_effect_snapshot = saved_snapshot;
            TEST("MIR ReadFile active independent result cannot lose its snapshot witness");
            EXPECT(missing_evidence && missing_full && missing_emit &&
                mir_validate_collection_effect_evidence(readfile_mir, main_routine, NULL));

            MIRBasicBlock saved_block = *birth_block;
            size_t count = saved_block.instruction_count;
            MIRInstruction *duplicated = calloc(count + 1, sizeof(*duplicated));
            TEST("MIR ReadFile duplicate birth has isolated instruction storage");
            EXPECT(duplicated != NULL);
            if (duplicated != NULL) {
                memcpy(duplicated, saved_block.instructions,
                    (birth_index + 1) * sizeof(*duplicated));
                duplicated[birth_index + 1] = *birth_inst;
                memcpy(&duplicated[birth_index + 2],
                    &saved_block.instructions[birth_index + 1],
                    (count - birth_index - 1) * sizeof(*duplicated));
                birth_block->instructions = duplicated;
                birth_block->instruction_count = count + 1;
                birth_block->instruction_capacity = count + 1;
                bool duplicate_evidence = !mir_validate_collection_effect_evidence(
                    readfile_mir, main_routine, NULL);
                bool duplicate_full = !mir_validate(readfile_mir, NULL);
                bool duplicate_emit = !mir_validate_emission_contract(main_routine,
                    main_routine->has_cleanup_block, false, NULL);
                *birth_block = saved_block;
                free(duplicated);
                TEST("MIR ReadFile static result DEF cannot occur twice");
                EXPECT(duplicate_evidence && duplicate_full && duplicate_emit &&
                    mir_validate_collection_effect_evidence(readfile_mir, main_routine, NULL) &&
                    mir_validate(readfile_mir, NULL) &&
                    mir_validate_emission_contract(main_routine,
                        main_routine->has_cleanup_block, false, NULL));
            }
        }
        free(error);
        mir_destroy(readfile_mir); rir_destroy(readfile_rir); dir_destroy(readfile_dir);
        hir_destroy(readfile_hir); semantic_result_destroy(sem); ast_destroy(ast);
        parser_destroy(parser); lexer_destroy(lexer);
    }
    {
        const char *source =
            "func Load(path:String)->String{return ReadFile(path);}"
            "func Main()->Void{let risk:Array<String> = [Concat(\"he\",\"ap\")];"
            "Log(Load(\"tests/cases/backend_compare/string_io/io.txt\"));Log(risk[0]);}";
        Lexer *lexer = lexer_create(source);
        Parser *parser = parser_create(lexer);
        ASTNode *ast = parser_parse_program(parser);
        SemanticResult *sem = ast != NULL && !parser_has_error(parser) ? semantic_analyze(ast) : NULL;
        HIRProgram *hir = NULL;
        DIRProgram *dir = NULL;
        RIRProgram *rir = NULL;
        MIRProgram *mir = NULL;
        char *error = NULL;
        if (sem != NULL && sem->success) {
            hir = hir_lower_with_semantic_facts(sem, NULL, &error);
            if (hir != NULL) dir = dir_lower_with_hir_facts(sem->annotated_ast, hir, &error);
            rir = rir_lower(sem->annotated_ast, &error);
            if (hir != NULL && rir != NULL && rir_enrich_with_hir_flow(rir, hir, &error) &&
                dir != NULL && dir_validate(dir, &error)) {
                MIRLowerRequest request;
                mir_lower_request_init(&request, hir, rir, sem);
                mir_lower_request_bind_dir(&request, dir);
                mir = mir_lower(&request, &error);
            }
        }
        MIRRoutine *load = mir == NULL ? NULL : find_mir_routine_mut(mir, "Load", MIR_SCOPE_FUNCTION);
        ASTNode *load_decl = sem == NULL ? NULL : ast_program_statement(sem->annotated_ast, 0);
        ASTNode *return_stmt = load_decl == NULL ? NULL :
            ast_block_statement(ast_func_body(load_decl), 0);
        ASTNode *read_call = return_stmt == NULL ? NULL : ast_return_value(return_stmt);
        HIRRoutine *load_hir = NULL;
        for (size_t i = 0; hir != NULL && load != NULL && i < hir->routine_count; i++)
            if (&hir->routines[i] == load->hir_routine) load_hir = &hir->routines[i];
        MIRBasicBlock *return_block = NULL;
        MIRInstruction *return_inst = NULL;
        for (size_t b = 0; load != NULL && b < load->block_count; b++)
            for (size_t i = 0; i < load->blocks[b].instruction_count; i++)
                if (load->blocks[b].instructions[i].kind == MIR_INST_RETURN &&
                    load->blocks[b].instructions[i].expr0 == read_call) {
                    return_block = &load->blocks[b];
                    return_inst = &load->blocks[b].instructions[i];
                }
        HIRBasicBlock *source_block = return_block != NULL && load_hir != NULL &&
            return_block->source_hir_block_id < load_hir->cfg.block_count ?
            &load_hir->cfg.blocks[return_block->source_hir_block_id] : NULL;
        size_t last = source_block == NULL || source_block->statement_count == 0 ?
            0 : source_block->statement_count - 1;
        bool control = mir != NULL && load != NULL && read_call != NULL &&
            read_call->type == AST_CALL && return_inst != NULL && source_block != NULL &&
            source_block->statement_count > 0 &&
            source_block->statements != NULL && source_block->statements[last] == return_stmt &&
            source_block->terminator_kind == HIR_BLOCK_RETURN &&
            source_block->terminator_value == read_call &&
            return_block->source_statement_inventory.items != NULL &&
            return_block->source_statement_inventory.count == source_block->statement_count &&
            return_block->source_statement_inventory.items[last] == return_stmt &&
            hir_collection_effect_snapshot_current(sem, hir, NULL) &&
            mir_validate_collection_effect_evidence(mir, load, NULL) &&
            mir_validate(mir, NULL) &&
            mir_validate_emission_contract(load, load->has_cleanup_block, false, NULL);
        TEST("ReadFile original RETURN parent is present in HIR and MIR source inventories");
        EXPECT(control);
        if (control) {
            source_block->statements[last] = read_call;
            return_block->source_statement_inventory.items[last] = read_call;
            bool hir_refused = !hir_collection_effect_snapshot_current(sem, hir, NULL);
            bool evidence_refused = !mir_validate_collection_effect_evidence(mir, load, NULL);
            bool full_refused = !mir_validate(mir, NULL);
            bool emission_refused = !mir_validate_emission_contract(load,
                load->has_cleanup_block, false, NULL);
            source_block->statements[last] = return_stmt;
            return_block->source_statement_inventory.items[last] = return_stmt;
            bool restored = hir_collection_effect_snapshot_current(sem, hir, NULL) &&
                mir_validate_collection_effect_evidence(mir, load, NULL) &&
                mir_validate(mir, NULL) &&
                mir_validate_emission_contract(load, load->has_cleanup_block, false, NULL);
            if (!hir_refused || !evidence_refused || !full_refused || !emission_refused || !restored)
                printf("\n  ReadFile RETURN parent erasure: HIR=%d evidence=%d full=%d emission=%d restore=%d\n",
                    (int)hir_refused, (int)evidence_refused, (int)full_refused,
                    (int)emission_refused, (int)restored);
            TEST("ReadFile RETURN parent erasure rejects HIR collection snapshot");
            EXPECT(hir_refused);
            TEST("ReadFile RETURN parent erasure rejects MIR collection evidence");
            EXPECT(evidence_refused);
            TEST("ReadFile RETURN parent erasure rejects full MIR validation");
            EXPECT(full_refused);
            TEST("ReadFile RETURN parent erasure rejects MIR emission");
            EXPECT(emission_refused);
            TEST("ReadFile RETURN parent restoration preserves all four boundaries");
            EXPECT(restored);
        }
        free(error);
        mir_destroy(mir); rir_destroy(rir); dir_destroy(dir); hir_destroy(hir);
        semantic_result_destroy(sem); ast_destroy(ast); parser_destroy(parser); lexer_destroy(lexer);
    }
}
