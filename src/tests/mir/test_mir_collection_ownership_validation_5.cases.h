static void
test_mir_collection_ownership_validation_5(void)
{
    {
        const char *source =
            "func Consume(text:String)->Int{return StringLength(text);}"
            "func Main()->Int{let risk:Array<String> = [Concat(\"he\",\"ap\")];"
            "let path:String=\"tests/cases/backend_compare/string_io/io.txt\";"
            "if StringLength(path)>0{Log(Consume(ReadFile(path)));Log(risk[0]);return 1;}"
            "else{Log(0);return 0;}}";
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
        HIRRoutine *main_hir = NULL;
        for (size_t i = 0; hir != NULL && main_routine != NULL && i < hir->routine_count; i++)
            if (&hir->routines[i] == main_routine->hir_routine)
                main_hir = &hir->routines[i];
        ASTNode *main_decl = sem == NULL ? NULL :
            ast_program_statement(sem->annotated_ast, 1);
        ASTNode *branch = main_decl == NULL ? NULL :
            ast_block_statement(ast_func_body(main_decl), 2);
        ASTNode *log = branch == NULL ? NULL :
            ast_block_statement(ast_if_then_branch(branch), 0);
        ASTNode *else_log = branch == NULL ? NULL :
            ast_block_statement(ast_if_else_branch(branch), 0);
        ASTNode *consume = log == NULL ? NULL : ast_call_argument(log, 0);
        ASTNode *read_call = consume == NULL ? NULL : ast_call_argument(consume, 0);
        HIRBasicBlock *read_block = NULL, *else_block = NULL;
        HIRBasicBlock *branch_block = NULL, *unreachable_block = NULL;
        size_t read_index = SIZE_MAX, else_index = SIZE_MAX;
        for (size_t b = 0; main_hir != NULL && b < main_hir->cfg.block_count; b++) {
            HIRBasicBlock *block = &main_hir->cfg.blocks[b];
            if (!block->is_reachable && block->statement_count == 0 &&
                unreachable_block == NULL) unreachable_block = block;
            if (block->terminator_kind == HIR_BLOCK_BRANCH &&
                block->terminator_condition == ast_if_condition(branch))
                branch_block = block;
            for (size_t i = 0; block->statements != NULL && i < block->statement_count; i++)
                if (block->statements[i] == log) {
                    read_block = block;
                    read_index = i;
                } else if (block->statements[i] == else_log) {
                    else_block = block;
                    else_index = i;
                }
        }
        bool control = mir != NULL && main_routine != NULL && main_hir != NULL &&
            read_call != NULL && read_call->type == AST_CALL && read_block != NULL &&
            read_block->is_reachable && read_index != SIZE_MAX &&
            else_log != NULL && else_block != NULL && else_block->is_reachable &&
            else_block != read_block && else_index != SIZE_MAX &&
            branch_block != NULL && branch_block->has_succ_true &&
            branch_block->has_succ_false &&
            branch_block->succ_true == read_block->id &&
            branch_block->succ_false == else_block->id &&
            unreachable_block != NULL && unreachable_block != read_block &&
            hir_collection_effect_snapshot_current(sem, hir, NULL) &&
            mir_validate_collection_effect_evidence(mir, main_routine, NULL) &&
            mir_validate(mir, NULL) &&
            mir_validate_emission_contract(main_routine,
                main_routine->has_cleanup_block, false, NULL);
        TEST("ReadFile reachable branch has a naturally unreachable empty join control");
        EXPECT(control);
        if (control) {
            void *saved_execution_layout = main_hir->execution_layout;
            TEST("ReadFile reachable HIR routine has an issued execution layout");
            EXPECT(saved_execution_layout != NULL);
            main_hir->execution_layout = NULL;
            bool missing_layout_hir = !hir_collection_effect_snapshot_current(sem, hir, NULL);
            bool missing_layout_evidence = !mir_validate_collection_effect_evidence(
                mir, main_routine, NULL);
            bool missing_layout_full = !mir_validate(mir, NULL);
            bool missing_layout_emit = !mir_validate_emission_contract(main_routine,
                main_routine->has_cleanup_block, false, NULL);
            bool missing_layout_not_regenerated = main_hir->execution_layout == NULL;
            main_hir->execution_layout = saved_execution_layout;
            bool missing_layout_restored = hir_collection_effect_snapshot_current(sem, hir, NULL) &&
                mir_validate_collection_effect_evidence(mir, main_routine, NULL) &&
                mir_validate(mir, NULL) &&
                mir_validate_emission_contract(main_routine,
                    main_routine->has_cleanup_block, false, NULL);
            if (!missing_layout_hir || !missing_layout_evidence || !missing_layout_full ||
                !missing_layout_emit || !missing_layout_not_regenerated ||
                !missing_layout_restored)
                printf("\n  ReadFile execution-layout withdrawal: HIR=%d evidence=%d full=%d emit=%d no_regen=%d restore=%d\n",
                    (int)missing_layout_hir, (int)missing_layout_evidence,
                    (int)missing_layout_full, (int)missing_layout_emit,
                    (int)missing_layout_not_regenerated, (int)missing_layout_restored);
            TEST("ReadFile missing HIR execution layout rejects source validation");
            EXPECT(missing_layout_hir);
            TEST("ReadFile missing HIR execution layout rejects MIR evidence");
            EXPECT(missing_layout_evidence);
            TEST("ReadFile missing HIR execution layout rejects full MIR validation");
            EXPECT(missing_layout_full);
            TEST("ReadFile missing HIR execution layout rejects MIR emission");
            EXPECT(missing_layout_emit);
            TEST("ReadFile execution layout withdrawal does not regenerate its owner fact");
            EXPECT(missing_layout_not_regenerated);
            TEST("ReadFile original HIR execution layout restores all validators");
            EXPECT(missing_layout_restored);

            HIRBasicBlock saved_read = *read_block;
            HIRBasicBlock saved_unreachable = *unreachable_block;
            ASTNode **without_read = calloc(saved_read.statement_count,
                sizeof(*without_read));
            ASTNode **moved_read = calloc(1, sizeof(*moved_read));
            bool isolated = without_read != NULL && moved_read != NULL;
            TEST("ReadFile reachable-to-unreachable statement move has isolated HIR storage");
            EXPECT(isolated);
            if (isolated) {
                for (size_t i = 0, j = 0; i < saved_read.statement_count; i++)
                    if (i != read_index) without_read[j++] = saved_read.statements[i];
                moved_read[0] = log;
                read_block->statements = without_read;
                read_block->statement_count = saved_read.statement_count - 1;
                read_block->statement_capacity = saved_read.statement_count - 1;
                unreachable_block->statements = moved_read;
                unreachable_block->statement_count = 1;
                unreachable_block->statement_capacity = 1;
                bool move_hir = !hir_collection_effect_snapshot_current(sem, hir, NULL);
                bool move_evidence = !mir_validate_collection_effect_evidence(
                    mir, main_routine, NULL);
                bool move_full = !mir_validate(mir, NULL);
                bool move_emit = !mir_validate_emission_contract(main_routine,
                    main_routine->has_cleanup_block, false, NULL);
                *read_block = saved_read;
                *unreachable_block = saved_unreachable;
                bool move_restored = hir_collection_effect_snapshot_current(sem, hir, NULL) &&
                    mir_validate_collection_effect_evidence(mir, main_routine, NULL) &&
                    mir_validate(mir, NULL) &&
                    mir_validate_emission_contract(main_routine,
                        main_routine->has_cleanup_block, false, NULL);
                if (!move_hir || !move_evidence || !move_full || !move_emit || !move_restored)
                    printf("\n  ReadFile unreachable move: HIR=%d evidence=%d full=%d emit=%d restore=%d\n",
                        (int)move_hir, (int)move_evidence, (int)move_full,
                        (int)move_emit, (int)move_restored);
                TEST("ReadFile execution statement moved to unreachable join rejects HIR snapshot");
                EXPECT(move_hir);
                TEST("ReadFile execution statement moved to unreachable join rejects MIR evidence");
                EXPECT(move_evidence);
                TEST("ReadFile execution statement moved to unreachable join rejects full MIR validation");
                EXPECT(move_full);
                TEST("ReadFile execution statement moved to unreachable join rejects MIR emission");
                EXPECT(move_emit);
                TEST("ReadFile execution statement move restoration preserves all validators");
                EXPECT(move_restored);
            }
            free(without_read);
            free(moved_read);

            read_block->is_reachable = false;
            bool flag_hir = !hir_collection_effect_snapshot_current(sem, hir, NULL);
            bool flag_evidence = !mir_validate_collection_effect_evidence(mir, main_routine, NULL);
            bool flag_full = !mir_validate(mir, NULL);
            bool flag_emit = !mir_validate_emission_contract(main_routine,
                main_routine->has_cleanup_block, false, NULL);
            read_block->is_reachable = saved_read.is_reachable;
            bool flag_restored = hir_collection_effect_snapshot_current(sem, hir, NULL) &&
                mir_validate_collection_effect_evidence(mir, main_routine, NULL) &&
                mir_validate(mir, NULL) &&
                mir_validate_emission_contract(main_routine,
                    main_routine->has_cleanup_block, false, NULL);
            if (!flag_hir || !flag_evidence || !flag_full || !flag_emit || !flag_restored)
                printf("\n  ReadFile reachable flag withdrawal: HIR=%d evidence=%d full=%d emit=%d restore=%d\n",
                    (int)flag_hir, (int)flag_evidence, (int)flag_full,
                    (int)flag_emit, (int)flag_restored);
            TEST("ReadFile reachable execution block cannot withdraw its HIR reachability");
            EXPECT(flag_hir);
            TEST("ReadFile reachable HIR flag withdrawal rejects MIR evidence");
            EXPECT(flag_evidence);
            TEST("ReadFile reachable HIR flag withdrawal rejects full MIR validation");
            EXPECT(flag_full);
            TEST("ReadFile reachable HIR flag withdrawal rejects MIR emission");
            EXPECT(flag_emit);
            TEST("ReadFile reachable HIR flag restoration preserves all validators");
            EXPECT(flag_restored);

            /* Both arms execute; changing the ReadFile statement's arm is
               different from withdrawing a block's reachability. */
            ASTNode *saved_then_statement = read_block->statements[read_index];
            ASTNode *saved_else_statement = else_block->statements[else_index];
            read_block->statements[read_index] = saved_else_statement;
            else_block->statements[else_index] = saved_then_statement;
            bool arm_hir = !hir_collection_effect_snapshot_current(sem, hir, NULL);
            bool arm_evidence = !mir_validate_collection_effect_evidence(
                mir, main_routine, NULL);
            bool arm_full = !mir_validate(mir, NULL);
            bool arm_emit = !mir_validate_emission_contract(main_routine,
                main_routine->has_cleanup_block, false, NULL);
            read_block->statements[read_index] = saved_then_statement;
            else_block->statements[else_index] = saved_else_statement;
            bool arm_restored = hir_collection_effect_snapshot_current(sem, hir, NULL) &&
                mir_validate_collection_effect_evidence(mir, main_routine, NULL) &&
                mir_validate(mir, NULL) &&
                mir_validate_emission_contract(main_routine,
                    main_routine->has_cleanup_block, false, NULL);
            if (!arm_hir || !arm_evidence || !arm_full || !arm_emit || !arm_restored)
                printf("\n  ReadFile reachable-arm statement swap: HIR=%d evidence=%d full=%d emit=%d restore=%d\n",
                    (int)arm_hir, (int)arm_evidence, (int)arm_full,
                    (int)arm_emit, (int)arm_restored);
            TEST("ReadFile reachable-arm statement swap rejects original HIR placement");
            EXPECT(arm_hir);
            TEST("ReadFile reachable-arm statement swap rejects MIR collection evidence");
            EXPECT(arm_evidence);
            TEST("ReadFile reachable-arm statement swap rejects full MIR validation");
            EXPECT(arm_full);
            TEST("ReadFile reachable-arm statement swap rejects MIR emission");
            EXPECT(arm_emit);
            TEST("ReadFile reachable-arm statement swap restores all validators");
            EXPECT(arm_restored);

            MIRBasicBlock *then_mir = NULL, *else_mir = NULL, *branch_mir = NULL;
            MIRInstruction *then_inst = NULL, *else_inst = NULL;
            size_t then_inventory = SIZE_MAX, else_inventory = SIZE_MAX;
            for (size_t b = 0; b < main_routine->block_count; b++) {
                MIRBasicBlock *block = &main_routine->blocks[b];
                if (block->source_hir_block_id == branch_block->id &&
                    block->has_succ_true && block->has_succ_false)
                    branch_mir = block;
                for (size_t i = 0; i < block->instruction_count; i++) {
                    MIRInstruction *inst = &block->instructions[i];
                    if (inst->kind != MIR_INST_STMT) continue;
                    if (inst->ast == log && inst->expr0 == log) {
                        then_mir = block;
                        then_inst = inst;
                    }
                    if (inst->ast == else_log && inst->expr0 == else_log) {
                        else_mir = block;
                        else_inst = inst;
                    }
                }
                for (size_t i = 0; block->source_statement_inventory.items != NULL &&
                    i < block->source_statement_inventory.count; i++) {
                    if (block->source_statement_inventory.items[i] == log)
                        then_inventory = i;
                    if (block->source_statement_inventory.items[i] == else_log)
                        else_inventory = i;
                }
            }
            bool arm_mir_control = then_mir != NULL && else_mir != NULL &&
                then_mir != else_mir && then_inst != NULL && else_inst != NULL &&
                then_inventory != SIZE_MAX && else_inventory != SIZE_MAX &&
                branch_mir != NULL && branch_mir->succ_true == then_mir->id &&
                branch_mir->succ_false == else_mir->id;
            TEST("ReadFile two reachable MIR arms and source inventories are distinct");
            EXPECT(arm_mir_control);
            if (arm_mir_control) {
                MIRInstruction saved_then_inst = *then_inst;
                MIRInstruction saved_else_inst = *else_inst;
                ASTNode *saved_then_inventory =
                    then_mir->source_statement_inventory.items[then_inventory];
                ASTNode *saved_else_inventory =
                    else_mir->source_statement_inventory.items[else_inventory];
                *then_inst = saved_else_inst;
                *else_inst = saved_then_inst;
                then_mir->source_statement_inventory.items[then_inventory] = saved_else_inventory;
                else_mir->source_statement_inventory.items[else_inventory] = saved_then_inventory;
                bool mir_arm_hir = !hir_collection_effect_snapshot_current(sem, hir, NULL);
                bool mir_arm_evidence = !mir_validate_collection_effect_evidence(
                    mir, main_routine, NULL);
                bool mir_arm_full = !mir_validate(mir, NULL);
                bool mir_arm_emit = !mir_validate_emission_contract(main_routine,
                    main_routine->has_cleanup_block, false, NULL);
                then_mir->source_statement_inventory.items[then_inventory] = saved_then_inventory;
                else_mir->source_statement_inventory.items[else_inventory] = saved_else_inventory;
                *then_inst = saved_then_inst;
                *else_inst = saved_else_inst;
                bool mir_arm_restored = hir_collection_effect_snapshot_current(sem, hir, NULL) &&
                    mir_validate_collection_effect_evidence(mir, main_routine, NULL) &&
                    mir_validate(mir, NULL) &&
                    mir_validate_emission_contract(main_routine,
                        main_routine->has_cleanup_block, false, NULL);
                if (mir_arm_hir || !mir_arm_evidence || !mir_arm_full ||
                    !mir_arm_emit || !mir_arm_restored)
                    printf("\n  ReadFile MIR-only reachable-arm swap: HIRrefused=%d evidence=%d full=%d emit=%d restore=%d\n",
                        (int)mir_arm_hir, (int)mir_arm_evidence,
                        (int)mir_arm_full, (int)mir_arm_emit, (int)mir_arm_restored);
                TEST("ReadFile MIR-only arm swap leaves original HIR owner current");
                EXPECT(!mir_arm_hir);
                TEST("ReadFile MIR-only arm swap rejects collection evidence");
                EXPECT(mir_arm_evidence);
                TEST("ReadFile MIR-only arm swap rejects full validation");
                EXPECT(mir_arm_full);
                TEST("ReadFile MIR-only arm swap rejects emission");
                EXPECT(mir_arm_emit);
                TEST("ReadFile MIR-only arm swap restores all validators");
                EXPECT(mir_arm_restored);

                read_block->statements[read_index] = saved_else_statement;
                else_block->statements[else_index] = saved_then_statement;
                *then_inst = saved_else_inst;
                *else_inst = saved_then_inst;
                then_mir->source_statement_inventory.items[then_inventory] = saved_else_inventory;
                else_mir->source_statement_inventory.items[else_inventory] = saved_then_inventory;
                bool coherent_arm_hir = !hir_collection_effect_snapshot_current(sem, hir, NULL);
                bool coherent_arm_evidence = !mir_validate_collection_effect_evidence(
                    mir, main_routine, NULL);
                bool coherent_arm_full = !mir_validate(mir, NULL);
                bool coherent_arm_emit = !mir_validate_emission_contract(main_routine,
                    main_routine->has_cleanup_block, false, NULL);
                then_mir->source_statement_inventory.items[then_inventory] = saved_then_inventory;
                else_mir->source_statement_inventory.items[else_inventory] = saved_else_inventory;
                *then_inst = saved_then_inst;
                *else_inst = saved_else_inst;
                read_block->statements[read_index] = saved_then_statement;
                else_block->statements[else_index] = saved_else_statement;
                bool coherent_arm_restored = hir_collection_effect_snapshot_current(sem, hir, NULL) &&
                    mir_validate_collection_effect_evidence(mir, main_routine, NULL) &&
                    mir_validate(mir, NULL) &&
                    mir_validate_emission_contract(main_routine,
                        main_routine->has_cleanup_block, false, NULL);
                if (!coherent_arm_hir || !coherent_arm_evidence || !coherent_arm_full ||
                    !coherent_arm_emit || !coherent_arm_restored)
                    printf("\n  ReadFile coherent reachable-arm swap: HIR=%d evidence=%d full=%d emit=%d restore=%d\n",
                        (int)coherent_arm_hir, (int)coherent_arm_evidence,
                        (int)coherent_arm_full, (int)coherent_arm_emit,
                        (int)coherent_arm_restored);
                TEST("ReadFile coherent reachable-arm swap rejects original HIR placement");
                EXPECT(coherent_arm_hir);
                TEST("ReadFile coherent reachable-arm swap rejects MIR collection evidence");
                EXPECT(coherent_arm_evidence);
                TEST("ReadFile coherent reachable-arm swap rejects full MIR validation");
                EXPECT(coherent_arm_full);
                TEST("ReadFile coherent reachable-arm swap rejects MIR emission");
                EXPECT(coherent_arm_emit);
                TEST("ReadFile coherent reachable-arm swap restores all validators");
                EXPECT(coherent_arm_restored);
            }

            size_t saved_hir_true = branch_block->succ_true;
            size_t saved_hir_false = branch_block->succ_false;
            branch_block->succ_true = saved_hir_false;
            branch_block->succ_false = saved_hir_true;
            bool edge_hir = !hir_collection_effect_snapshot_current(sem, hir, NULL);
            bool edge_evidence = !mir_validate_collection_effect_evidence(mir, main_routine, NULL);
            bool edge_full = !mir_validate(mir, NULL);
            bool edge_emit = !mir_validate_emission_contract(main_routine,
                main_routine->has_cleanup_block, false, NULL);
            branch_block->succ_true = saved_hir_true;
            branch_block->succ_false = saved_hir_false;
            bool edge_restored = hir_collection_effect_snapshot_current(sem, hir, NULL) &&
                mir_validate_collection_effect_evidence(mir, main_routine, NULL) &&
                mir_validate(mir, NULL) &&
                mir_validate_emission_contract(main_routine,
                    main_routine->has_cleanup_block, false, NULL);
            if (!edge_hir || !edge_evidence || !edge_full || !edge_emit || !edge_restored)
                printf("\n  ReadFile branch successor swap: HIR=%d evidence=%d full=%d emit=%d restore=%d\n",
                    (int)edge_hir, (int)edge_evidence, (int)edge_full,
                    (int)edge_emit, (int)edge_restored);
            TEST("ReadFile true/false successor swap rejects original HIR execution edge");
            EXPECT(edge_hir);
            TEST("ReadFile HIR successor swap rejects MIR collection evidence");
            EXPECT(edge_evidence);
            TEST("ReadFile HIR successor swap rejects full MIR validation");
            EXPECT(edge_full);
            TEST("ReadFile HIR successor swap rejects MIR emission");
            EXPECT(edge_emit);
            TEST("ReadFile HIR successor swap restores all validators");
            EXPECT(edge_restored);

            if (arm_mir_control) {
                size_t saved_mir_true = branch_mir->succ_true;
                size_t saved_mir_false = branch_mir->succ_false;
                branch_mir->succ_true = saved_mir_false;
                branch_mir->succ_false = saved_mir_true;
                bool mir_edge_hir = !hir_collection_effect_snapshot_current(sem, hir, NULL);
                bool mir_edge_evidence = !mir_validate_collection_effect_evidence(
                    mir, main_routine, NULL);
                bool mir_edge_full = !mir_validate(mir, NULL);
                bool mir_edge_emit = !mir_validate_emission_contract(main_routine,
                    main_routine->has_cleanup_block, false, NULL);
                branch_mir->succ_true = saved_mir_true;
                branch_mir->succ_false = saved_mir_false;
                bool mir_edge_restored = hir_collection_effect_snapshot_current(sem, hir, NULL) &&
                    mir_validate_collection_effect_evidence(mir, main_routine, NULL) &&
                    mir_validate(mir, NULL) &&
                    mir_validate_emission_contract(main_routine,
                        main_routine->has_cleanup_block, false, NULL);
                if (mir_edge_hir || !mir_edge_evidence || !mir_edge_full ||
                    !mir_edge_emit || !mir_edge_restored)
                    printf("\n  ReadFile MIR-only branch successor swap: HIRrefused=%d evidence=%d full=%d emit=%d restore=%d\n",
                        (int)mir_edge_hir, (int)mir_edge_evidence,
                        (int)mir_edge_full, (int)mir_edge_emit,
                        (int)mir_edge_restored);
                TEST("ReadFile MIR-only successor swap leaves original HIR owner current");
                EXPECT(!mir_edge_hir);
                TEST("ReadFile MIR-only successor swap rejects collection evidence");
                EXPECT(mir_edge_evidence);
                TEST("ReadFile MIR-only successor swap rejects full validation");
                EXPECT(mir_edge_full);
                TEST("ReadFile MIR-only successor swap rejects emission");
                EXPECT(mir_edge_emit);
                TEST("ReadFile MIR-only successor swap restores all validators");
                EXPECT(mir_edge_restored);

                branch_block->succ_true = saved_hir_false;
                branch_block->succ_false = saved_hir_true;
                branch_mir->succ_true = saved_mir_false;
                branch_mir->succ_false = saved_mir_true;
                bool coherent_edge_hir = !hir_collection_effect_snapshot_current(sem, hir, NULL);
                bool coherent_edge_evidence = !mir_validate_collection_effect_evidence(
                    mir, main_routine, NULL);
                bool coherent_edge_full = !mir_validate(mir, NULL);
                bool coherent_edge_emit = !mir_validate_emission_contract(main_routine,
                    main_routine->has_cleanup_block, false, NULL);
                branch_mir->succ_true = saved_mir_true;
                branch_mir->succ_false = saved_mir_false;
                branch_block->succ_true = saved_hir_true;
                branch_block->succ_false = saved_hir_false;
                bool coherent_edge_restored = hir_collection_effect_snapshot_current(sem, hir, NULL) &&
                    mir_validate_collection_effect_evidence(mir, main_routine, NULL) &&
                    mir_validate(mir, NULL) &&
                    mir_validate_emission_contract(main_routine,
                        main_routine->has_cleanup_block, false, NULL);
                if (!coherent_edge_hir || !coherent_edge_evidence || !coherent_edge_full ||
                    !coherent_edge_emit || !coherent_edge_restored)
                    printf("\n  ReadFile coherent branch successor swap: HIR=%d evidence=%d full=%d emit=%d restore=%d\n",
                        (int)coherent_edge_hir, (int)coherent_edge_evidence,
                        (int)coherent_edge_full, (int)coherent_edge_emit,
                        (int)coherent_edge_restored);
                TEST("ReadFile coherent true/false successor swap rejects original HIR edge");
                EXPECT(coherent_edge_hir);
                TEST("ReadFile coherent successor swap rejects MIR collection evidence");
                EXPECT(coherent_edge_evidence);
                TEST("ReadFile coherent successor swap rejects full MIR validation");
                EXPECT(coherent_edge_full);
                TEST("ReadFile coherent successor swap rejects MIR emission");
                EXPECT(coherent_edge_emit);
                TEST("ReadFile coherent successor swap restores all validators");
                EXPECT(coherent_edge_restored);
            }
        }
        free(error);
        mir_destroy(mir); rir_destroy(rir); dir_destroy(dir); hir_destroy(hir);
        semantic_result_destroy(sem); ast_destroy(ast); parser_destroy(parser); lexer_destroy(lexer);
    }
}
