static void
test_mir_collection_ownership_validation_6(void)
{
    {
        const char *source =
            "func Consume(text:String)->Int{return StringLength(text);}"
            "func Main()->Int{let risk:Array<String> = [Concat(\"he\",\"ap\")];"
            "let path:String=\"tests/cases/backend_compare/string_io/io.txt\";"
            "Log(Consume(ReadFile(path)));Log(risk[0]);return 0;}";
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
        bool lowered = mir != NULL;
        MIRRoutine *main_routine = lowered ? find_mir_routine_mut(mir,
            "Main", MIR_SCOPE_FUNCTION) : NULL;
        const ASTNode *program = mir == NULL ? NULL : mir->collection_effect_source_program;
        ASTNode *main_decl = program == NULL ? NULL : ast_program_statement(program, 1);
        ASTNode *log = main_decl == NULL ? NULL :
            ast_block_statement(ast_func_body(main_decl), 2);
        ASTNode *consume = log == NULL ? NULL : ast_call_argument(log, 0);
        ASTNode *read_call = consume == NULL ? NULL : ast_call_argument(consume, 0);
        MIRBasicBlock *statement_block = NULL;
        MIRInstruction *statement_inst = NULL;
        size_t statement_index = 0;
        for (size_t b = 0; main_routine != NULL && b < main_routine->block_count; b++)
            for (size_t i = 0; i < main_routine->blocks[b].instruction_count; i++) {
                MIRInstruction *inst = &main_routine->blocks[b].instructions[i];
                if (inst->kind == MIR_INST_STMT && inst->ast == log && inst->expr0 == log) {
                    statement_block = &main_routine->blocks[b];
                    statement_inst = inst;
                    statement_index = i;
                }
            }
        PgyCollectionEffectView view = {0};
        bool control = lowered && main_routine != NULL && log != NULL &&
            read_call != NULL && read_call->type == AST_CALL && statement_inst != NULL &&
            statement_block != NULL &&
            semantic_collection_effect_snapshot_current(mir->collection_effect_snapshot,
                program, &view) && view.independent_string_result_count == 1 &&
            mir_validate_collection_effect_evidence(mir, main_routine, NULL) &&
            mir_validate(mir, NULL) &&
            mir_validate_emission_contract(main_routine,
                main_routine->has_cleanup_block, false, NULL);
        TEST("MIR nested ReadFile STMT has an original static execution occurrence");
        EXPECT(control);
        if (control) {
            MIRBasicBlock saved_block = *statement_block;
            size_t count = saved_block.instruction_count;
            MIRInstruction *duplicated = calloc(count + 1, sizeof(*duplicated));
            TEST("MIR nested ReadFile STMT duplicate has isolated instruction storage");
            EXPECT(duplicated != NULL);
            if (duplicated != NULL) {
                memcpy(duplicated, saved_block.instructions,
                    (statement_index + 1) * sizeof(*duplicated));
                duplicated[statement_index + 1] = *statement_inst;
                memcpy(&duplicated[statement_index + 2],
                    &saved_block.instructions[statement_index + 1],
                    (count - statement_index - 1) * sizeof(*duplicated));
                statement_block->instructions = duplicated;
                statement_block->instruction_count = count + 1;
                statement_block->instruction_capacity = count + 1;
                bool evidence_refused = !mir_validate_collection_effect_evidence(mir, main_routine, NULL);
                bool full_refused = !mir_validate(mir, NULL);
                bool emission_refused = !mir_validate_emission_contract(main_routine,
                    main_routine->has_cleanup_block, false, NULL);
                *statement_block = saved_block;
                free(duplicated);
                bool restored = mir_validate_collection_effect_evidence(mir, main_routine, NULL) &&
                    mir_validate(mir, NULL) &&
                    mir_validate_emission_contract(main_routine,
                        main_routine->has_cleanup_block, false, NULL);
                if (!evidence_refused || !full_refused || !emission_refused || !restored)
                    printf("\n  ReadFile nested STMT duplicate: evidence=%d full=%d emission=%d restore=%d\n",
                        (int)evidence_refused, (int)full_refused,
                        (int)emission_refused, (int)restored);
                TEST("MIR nested ReadFile static STMT duplicate rejects collection evidence");
                EXPECT(evidence_refused);
                TEST("MIR nested ReadFile static STMT duplicate rejects full validation");
                EXPECT(full_refused);
                TEST("MIR nested ReadFile static STMT duplicate rejects emission");
                EXPECT(emission_refused);
                TEST("MIR nested ReadFile static STMT restoration remains admitted");
                EXPECT(restored);
            }

            HIRRoutine *main_hir = NULL;
            for (size_t i = 0; i < hir->routine_count; i++)
                if (&hir->routines[i] == main_routine->hir_routine)
                    main_hir = &hir->routines[i];
            HIRBasicBlock *source_block = main_hir != NULL &&
                statement_block->source_hir_block_id < main_hir->cfg.block_count ?
                &main_hir->cfg.blocks[statement_block->source_hir_block_id] : NULL;
            size_t hir_index = SIZE_MAX, inventory_index = SIZE_MAX;
            for (size_t i = 0; source_block != NULL && source_block->statements != NULL &&
                i < source_block->statement_count; i++)
                if (source_block->statements[i] == log) hir_index = i;
            for (size_t i = 0; statement_block->source_statement_inventory.items != NULL &&
                i < statement_block->source_statement_inventory.count; i++)
                if (statement_block->source_statement_inventory.items[i] == log)
                    inventory_index = i;
            bool erasure_control = source_block != NULL && hir_index != SIZE_MAX &&
                inventory_index != SIZE_MAX && statement_block->instruction_count > 0 &&
                source_block->statement_count > 0 &&
                statement_block->source_statement_inventory.count > 0 &&
                hir_collection_effect_snapshot_current(sem, hir, NULL) &&
                mir_validate_collection_effect_evidence(mir, main_routine, NULL) &&
                mir_validate(mir, NULL) &&
                mir_validate_emission_contract(main_routine,
                    main_routine->has_cleanup_block, false, NULL);
            TEST("MIR nested ReadFile erasure control has original HIR, MIR and inventory roots");
            EXPECT(erasure_control);
            if (erasure_control) {
                HIRBasicBlock saved_source = *source_block;
                MIRBasicBlock saved_statement = *statement_block;
                size_t hir_count = saved_source.statement_count;
                size_t inventory_count = saved_statement.source_statement_inventory.count;
                size_t instruction_count = saved_statement.instruction_count;
                ASTNode **without_hir = calloc(hir_count, sizeof(*without_hir));
                ASTNode **without_inventory = calloc(inventory_count, sizeof(*without_inventory));
                MIRInstruction *without_stmt = calloc(instruction_count, sizeof(*without_stmt));
                bool isolated = without_hir != NULL && without_inventory != NULL &&
                    without_stmt != NULL;
                TEST("MIR nested ReadFile erasure has isolated HIR, inventory and instruction storage");
                EXPECT(isolated);
                if (isolated) {
                    for (size_t i = 0, j = 0; i < hir_count; i++)
                        if (i != hir_index) without_hir[j++] = saved_source.statements[i];
                    for (size_t i = 0, j = 0; i < inventory_count; i++)
                        if (i != inventory_index)
                            without_inventory[j++] = saved_statement.source_statement_inventory.items[i];
                    for (size_t i = 0, j = 0; i < instruction_count; i++)
                        if (i != statement_index) without_stmt[j++] = saved_statement.instructions[i];

                    source_block->statements = without_hir;
                    source_block->statement_count = hir_count - 1;
                    source_block->statement_capacity = hir_count - 1;
                    bool hir_only_refused = !hir_collection_effect_snapshot_current(sem, hir, NULL);
                    *source_block = saved_source;
                    bool hir_only_restored = hir_collection_effect_snapshot_current(sem, hir, NULL);
                    if (!hir_only_refused || !hir_only_restored)
                        printf("\n  ReadFile HIR STMT erasure: refused=%d restore=%d\n",
                            (int)hir_only_refused, (int)hir_only_restored);
                    TEST("ReadFile HIR execution STMT deletion rejects source validation");
                    EXPECT(hir_only_refused);
                    TEST("ReadFile HIR execution STMT deletion restores source validation");
                    EXPECT(hir_only_restored);

                    statement_block->instructions = without_stmt;
                    statement_block->instruction_count = instruction_count - 1;
                    statement_block->instruction_capacity = instruction_count - 1;
                    bool mir_only_evidence = !mir_validate_collection_effect_evidence(
                        mir, main_routine, NULL);
                    bool mir_only_full = !mir_validate(mir, NULL);
                    bool mir_only_emit = !mir_validate_emission_contract(main_routine,
                        main_routine->has_cleanup_block, false, NULL);
                    *statement_block = saved_statement;
                    bool mir_only_restored = mir_validate_collection_effect_evidence(
                        mir, main_routine, NULL) && mir_validate(mir, NULL) &&
                        mir_validate_emission_contract(main_routine,
                            main_routine->has_cleanup_block, false, NULL);
                    if (!mir_only_evidence || !mir_only_full || !mir_only_emit || !mir_only_restored)
                        printf("\n  ReadFile MIR STMT erasure: evidence=%d full=%d emit=%d restore=%d\n",
                            (int)mir_only_evidence, (int)mir_only_full,
                            (int)mir_only_emit, (int)mir_only_restored);
                    TEST("ReadFile MIR-only execution STMT deletion rejects collection evidence");
                    EXPECT(mir_only_evidence);
                    TEST("ReadFile MIR-only execution STMT deletion rejects full validation");
                    EXPECT(mir_only_full);
                    TEST("ReadFile MIR-only execution STMT deletion rejects emission");
                    EXPECT(mir_only_emit);
                    TEST("ReadFile MIR-only execution STMT deletion restores all MIR validators");
                    EXPECT(mir_only_restored);

                    source_block->statements = without_hir;
                    source_block->statement_count = hir_count - 1;
                    source_block->statement_capacity = hir_count - 1;
                    statement_block->source_statement_inventory.items = without_inventory;
                    statement_block->source_statement_inventory.count = inventory_count - 1;
                    statement_block->instructions = without_stmt;
                    statement_block->instruction_count = instruction_count - 1;
                    statement_block->instruction_capacity = instruction_count - 1;
                    bool coherent_hir = !hir_collection_effect_snapshot_current(sem, hir, NULL);
                    bool coherent_evidence = !mir_validate_collection_effect_evidence(
                        mir, main_routine, NULL);
                    bool coherent_full = !mir_validate(mir, NULL);
                    bool coherent_emit = !mir_validate_emission_contract(main_routine,
                        main_routine->has_cleanup_block, false, NULL);
                    *source_block = saved_source;
                    *statement_block = saved_statement;
                    bool coherent_restored = hir_collection_effect_snapshot_current(sem, hir, NULL) &&
                        mir_validate_collection_effect_evidence(mir, main_routine, NULL) &&
                        mir_validate(mir, NULL) &&
                        mir_validate_emission_contract(main_routine,
                            main_routine->has_cleanup_block, false, NULL);
                    if (!coherent_hir || !coherent_evidence || !coherent_full ||
                        !coherent_emit || !coherent_restored)
                        printf("\n  ReadFile coherent STMT erasure: HIR=%d evidence=%d full=%d emit=%d restore=%d\n",
                            (int)coherent_hir, (int)coherent_evidence,
                            (int)coherent_full, (int)coherent_emit, (int)coherent_restored);
                    TEST("ReadFile coherent execution erasure rejects HIR source validation");
                    EXPECT(coherent_hir);
                    TEST("ReadFile coherent execution erasure rejects collection evidence");
                    EXPECT(coherent_evidence);
                    TEST("ReadFile coherent execution erasure rejects full MIR validation");
                    EXPECT(coherent_full);
                    TEST("ReadFile coherent execution erasure rejects MIR emission");
                    EXPECT(coherent_emit);
                    TEST("ReadFile coherent execution erasure restores all four validators");
                    EXPECT(coherent_restored);
                }
                free(without_hir);
                free(without_inventory);
                free(without_stmt);

                ASTNode **repeated_hir = calloc(hir_count + 1, sizeof(*repeated_hir));
                TEST("ReadFile HIR duplicate has isolated source statement storage");
                EXPECT(repeated_hir != NULL);
                if (repeated_hir != NULL) {
                    for (size_t i = 0; i <= hir_index; i++)
                        repeated_hir[i] = saved_source.statements[i];
                    repeated_hir[hir_index + 1] = log;
                    for (size_t i = hir_index + 1; i < hir_count; i++)
                        repeated_hir[i + 1] = saved_source.statements[i];
                    source_block->statements = repeated_hir;
                    source_block->statement_count = hir_count + 1;
                    source_block->statement_capacity = hir_count + 1;
                    bool duplicate_hir_refused = !hir_collection_effect_snapshot_current(
                        sem, hir, NULL);
                    *source_block = saved_source;
                    bool duplicate_hir_restored = hir_collection_effect_snapshot_current(
                        sem, hir, NULL);
                    if (!duplicate_hir_refused || !duplicate_hir_restored)
                        printf("\n  ReadFile HIR static duplicate: refused=%d restore=%d\n",
                            (int)duplicate_hir_refused, (int)duplicate_hir_restored);
                    TEST("ReadFile duplicate original HIR execution STMT rejects source validation");
                    EXPECT(duplicate_hir_refused);
                    TEST("ReadFile duplicate original HIR execution STMT restores source validation");
                    EXPECT(duplicate_hir_restored);
                    free(repeated_hir);
                }

                ASTNode *saved_hir_root = source_block->statements[hir_index];
                source_block->statements[hir_index] = read_call;
                bool promoted_hir_refused = !hir_collection_effect_snapshot_current(sem, hir, NULL);
                source_block->statements[hir_index] = saved_hir_root;
                bool promoted_hir_restored = hir_collection_effect_snapshot_current(sem, hir, NULL);
                if (!promoted_hir_refused || !promoted_hir_restored)
                    printf("\n  ReadFile HIR wrapper promotion: refused=%d restore=%d\n",
                        (int)promoted_hir_refused, (int)promoted_hir_restored);
                TEST("ReadFile inner CALL cannot replace the original HIR wrapper STMT");
                EXPECT(promoted_hir_refused);
                TEST("ReadFile HIR wrapper STMT restoration remains admitted");
                EXPECT(promoted_hir_restored);

                MIRInstruction saved_wrapper = *statement_inst;
                ASTNode *saved_inventory_root =
                    statement_block->source_statement_inventory.items[inventory_index];
                source_block->statements[hir_index] = read_call;
                statement_block->source_statement_inventory.items[inventory_index] = read_call;
                statement_inst->ast = read_call;
                statement_inst->expr0 = read_call;
                bool promoted_hir = !hir_collection_effect_snapshot_current(sem, hir, NULL);
                bool promoted_evidence = !mir_validate_collection_effect_evidence(
                    mir, main_routine, NULL);
                bool promoted_full = !mir_validate(mir, NULL);
                bool promoted_emit = !mir_validate_emission_contract(main_routine,
                    main_routine->has_cleanup_block, false, NULL);
                *statement_inst = saved_wrapper;
                statement_block->source_statement_inventory.items[inventory_index] =
                    saved_inventory_root;
                source_block->statements[hir_index] = saved_hir_root;
                bool promoted_restored = hir_collection_effect_snapshot_current(sem, hir, NULL) &&
                    mir_validate_collection_effect_evidence(mir, main_routine, NULL) &&
                    mir_validate(mir, NULL) &&
                    mir_validate_emission_contract(main_routine,
                        main_routine->has_cleanup_block, false, NULL);
                if (!promoted_hir || !promoted_evidence || !promoted_full ||
                    !promoted_emit || !promoted_restored)
                    printf("\n  ReadFile coherent wrapper promotion: HIR=%d evidence=%d full=%d emit=%d restore=%d\n",
                        (int)promoted_hir, (int)promoted_evidence,
                        (int)promoted_full, (int)promoted_emit, (int)promoted_restored);
                TEST("ReadFile coherent inner CALL promotion rejects HIR source validation");
                EXPECT(promoted_hir);
                TEST("ReadFile coherent inner CALL promotion rejects collection evidence");
                EXPECT(promoted_evidence);
                TEST("ReadFile coherent inner CALL promotion rejects full MIR validation");
                EXPECT(promoted_full);
                TEST("ReadFile coherent inner CALL promotion rejects MIR emission");
                EXPECT(promoted_emit);
                TEST("ReadFile coherent inner CALL promotion restores original wrapper");
                EXPECT(promoted_restored);
            }
        }
        free(error);
        mir_destroy(mir); rir_destroy(rir); dir_destroy(dir); hir_destroy(hir);
        semantic_result_destroy(sem); ast_destroy(ast); parser_destroy(parser); lexer_destroy(lexer);
    }
    {
        const char *source =
            "func Main()->Void{let risk:Array<String> = [Concat(\"he\",\"ap\")];"
            "let loaded:String=ReadFile(\"tests/cases/backend_compare/string_io/io.txt\");"
            "Log(0);Log(risk[0]);}";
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
        MIRRoutine *main_routine = mir == NULL ? NULL :
            find_mir_routine_mut(mir, "Main", MIR_SCOPE_FUNCTION);
        const ASTNode *program = mir == NULL ? NULL : mir->collection_effect_source_program;
        ASTNode *main_decl = program == NULL ? NULL : ast_program_statement(program, 0);
        ASTNode *body = main_decl == NULL ? NULL : ast_func_body(main_decl);
        ASTNode *birth = body == NULL ? NULL : ast_block_statement(body, 1);
        ASTNode *read_call = birth == NULL ? NULL : ast_let_initializer(birth);
        ASTNode *log_zero = body == NULL ? NULL : ast_block_statement(body, 2);
        MIRBasicBlock *birth_block = NULL;
        MIRInstruction *birth_inst = NULL, *stmt_template = NULL;
        for (size_t b = 0; main_routine != NULL && b < main_routine->block_count; b++)
            for (size_t i = 0; i < main_routine->blocks[b].instruction_count; i++) {
                MIRInstruction *inst = &main_routine->blocks[b].instructions[i];
                if (inst->kind == MIR_INST_DEF && inst->ast == birth && inst->expr0 == read_call) {
                    birth_block = &main_routine->blocks[b];
                    birth_inst = inst;
                }
                if (inst->kind == MIR_INST_STMT && inst->ast == log_zero &&
                    inst->expr0 == log_zero) stmt_template = inst;
            }
        HIRRoutine *main_hir = NULL;
        for (size_t i = 0; hir != NULL && main_routine != NULL && i < hir->routine_count; i++)
            if (&hir->routines[i] == main_routine->hir_routine)
                main_hir = &hir->routines[i];
        HIRBasicBlock *source_block = main_hir != NULL && birth_block != NULL &&
            birth_block->source_hir_block_id < main_hir->cfg.block_count ?
            &main_hir->cfg.blocks[birth_block->source_hir_block_id] : NULL;
        size_t hir_index = SIZE_MAX, inventory_index = SIZE_MAX;
        for (size_t i = 0; source_block != NULL && source_block->statements != NULL &&
            i < source_block->statement_count; i++)
            if (source_block->statements[i] == birth) hir_index = i;
        for (size_t i = 0; birth_block != NULL &&
            birth_block->source_statement_inventory.items != NULL &&
            i < birth_block->source_statement_inventory.count; i++)
            if (birth_block->source_statement_inventory.items[i] == birth)
                inventory_index = i;
        PgyCollectionEffectView view = {0};
        bool control = mir != NULL && main_routine != NULL && birth != NULL &&
            read_call != NULL && read_call->type == AST_CALL && birth_inst != NULL &&
            stmt_template != NULL && source_block != NULL && hir_index != SIZE_MAX &&
            inventory_index != SIZE_MAX &&
            semantic_collection_effect_snapshot_current(mir->collection_effect_snapshot,
                program, &view) && view.independent_string_result_count == 1 &&
            hir_collection_effect_snapshot_current(sem, hir, NULL) &&
            mir_validate_collection_effect_evidence(mir, main_routine, NULL) &&
            mir_validate(mir, NULL) &&
            mir_validate_emission_contract(main_routine,
                main_routine->has_cleanup_block, false, NULL);
        TEST("ReadFile original unused LET birth and independent result are admitted");
        EXPECT(control);
        if (control) {
            ASTNode *saved_hir = source_block->statements[hir_index];
            source_block->statements[hir_index] = read_call;
            bool hir_role_refused = !hir_collection_effect_snapshot_current(sem, hir, NULL);
            source_block->statements[hir_index] = saved_hir;
            bool hir_restored = hir_collection_effect_snapshot_current(sem, hir, NULL);
            if (!hir_role_refused || !hir_restored)
                printf("\n  ReadFile LET-to-CALL HIR role erasure: refused=%d restore=%d\n",
                    (int)hir_role_refused, (int)hir_restored);
            TEST("ReadFile HIR LET-to-CALL role erasure rejects source validation");
            EXPECT(hir_role_refused);
            TEST("ReadFile HIR LET-to-CALL role restoration remains admitted");
            EXPECT(hir_restored);

            MIRInstruction saved_birth = *birth_inst;
            ASTNode *saved_inventory =
                birth_block->source_statement_inventory.items[inventory_index];
            MIRInstruction promoted = *stmt_template;
            promoted.id = saved_birth.id;
            promoted.ast = read_call;
            promoted.expr0 = read_call;
            promoted.expr1 = NULL;
            promoted.source_line = read_call->line;
            promoted.source_column = read_call->column;
            promoted.source_stable_id = ast_node_stable_id(read_call);
            promoted.source_node_type = AST_CALL;
            promoted.source_statement_stable_id = ast_node_stable_id(read_call);
            promoted.has_source_statement_stable_id = true;
            promoted.source_statement_index = hir_index;
            promoted.has_source_statement_index = true;
            source_block->statements[hir_index] = read_call;
            birth_block->source_statement_inventory.items[inventory_index] = read_call;
            *birth_inst = promoted;
            bool coherent_hir = !hir_collection_effect_snapshot_current(sem, hir, NULL);
            bool coherent_evidence = !mir_validate_collection_effect_evidence(
                mir, main_routine, NULL);
            bool coherent_full = !mir_validate(mir, NULL);
            bool coherent_emit = !mir_validate_emission_contract(main_routine,
                main_routine->has_cleanup_block, false, NULL);
            *birth_inst = saved_birth;
            birth_block->source_statement_inventory.items[inventory_index] = saved_inventory;
            source_block->statements[hir_index] = saved_hir;
            bool coherent_restored = hir_collection_effect_snapshot_current(sem, hir, NULL) &&
                mir_validate_collection_effect_evidence(mir, main_routine, NULL) &&
                mir_validate(mir, NULL) &&
                mir_validate_emission_contract(main_routine,
                    main_routine->has_cleanup_block, false, NULL);
            if (!coherent_hir || !coherent_evidence || !coherent_full ||
                !coherent_emit || !coherent_restored)
                printf("\n  ReadFile DEF-to-STMT role erasure: HIR=%d evidence=%d full=%d emit=%d restore=%d\n",
                    (int)coherent_hir, (int)coherent_evidence,
                    (int)coherent_full, (int)coherent_emit, (int)coherent_restored);
            TEST("ReadFile coherent DEF-to-STMT role erasure rejects HIR source validation");
            EXPECT(coherent_hir);
            TEST("ReadFile coherent DEF-to-STMT role erasure rejects collection evidence");
            EXPECT(coherent_evidence);
            TEST("ReadFile coherent DEF-to-STMT role erasure rejects full MIR validation");
            EXPECT(coherent_full);
            TEST("ReadFile coherent DEF-to-STMT role erasure rejects MIR emission");
            EXPECT(coherent_emit);
            TEST("ReadFile coherent DEF-to-STMT role restoration preserves the original LET");
            EXPECT(coherent_restored);
        }
        free(error);
        mir_destroy(mir); rir_destroy(rir); dir_destroy(dir); hir_destroy(hir);
        semantic_result_destroy(sem); ast_destroy(ast); parser_destroy(parser); lexer_destroy(lexer);
    }
}
