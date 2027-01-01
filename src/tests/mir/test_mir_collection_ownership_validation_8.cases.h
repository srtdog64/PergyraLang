/* MIR adds its own answers about calls to the facts and drops none. */
static bool
string_sites_kept(const PgyStringLifetime *kept, const PgyStringLifetime *given)
{
    for (size_t i = 0; i < given->count; i++)
        if ((kept->sites[i] & given->sites[i]) != given->sites[i]) return false;
    return true;
}

static void
test_mir_collection_ownership_validation_8(void)
{
    {
        HIRProgram *fresh_hir = NULL;
        RIRProgram *fresh_rir = NULL;
        MIRProgram *fresh_mir = NULL;
        MIRRoutine *fresh_routine = NULL;
        MIRInstruction *push = NULL;
        MIRBasicBlock *push_block = NULL;
        size_t push_index = 0;
        const char *fresh_source =
            "struct TextNode{text:String;}struct Arena{rows:Array<String>;}"
            "func Fresh(node:TextNode)->String{return Concat(\"fresh\",\" value\");}"
            "func Project(nodes:Array<TextNode>)->Arena{var rows:Array<String> = [\"seed\"];"
            "ArrayPush(rows,Fresh(nodes[0]));return Arena(rows);}"
            "func Main()->Void{let nodes:Array<TextNode> = [TextNode(\"name\")];"
            "let arena=Project(nodes);Log(arena.rows[1]);}";
        if (lower_mir_from_landed_source(
                fresh_source, &fresh_hir, &fresh_rir, &fresh_mir))
            fresh_routine = find_mir_routine_mut(fresh_mir, "Project", MIR_SCOPE_FUNCTION);
        for (size_t b = 0; fresh_routine != NULL && b < fresh_routine->block_count; b++)
            for (size_t i = 0; i < fresh_routine->blocks[b].instruction_count; i++) {
                MIRInstruction *inst = &fresh_routine->blocks[b].instructions[i];
                if (inst->has_collection_ownership_receipt &&
                    inst->collection_ownership_effect_kind ==
                        PGY_COLLECTION_EFFECT_SHALLOW_MUTATION) {
                    push = inst;
                    push_block = &fresh_routine->blocks[b];
                    push_index = i;
                }
            }
        ASTNode *stored = push == NULL ? NULL
            : ast_call_argument(push->expr0, 1);
        ASTNode *fresh_call = stored != NULL && stored->type == AST_CALL
            && ast_call_arg_count(stored) == 1
            ? ast_call_argument(stored, 0) : NULL;
        uint32_t fresh_id = fresh_call == NULL ? 0
            : ast_call_semantic_callee_decl_id(fresh_call);
        bool control = push != NULL && fresh_id != 0
            && push->collection_ownership_source_binding_id == 0
            && mir_validate(fresh_mir, NULL);
        TEST("MIR landed independent String copy retains its SHALLOW effect");
        EXPECT(control);
        if (control) {
            MIRCollectionEffectEvidenceReceipt receipt = {0};
            char *receipt_error = NULL;
            bool receipt_control = mir_validate_with_receipt(
                fresh_mir, &receipt, &receipt_error)
                && mir_validate_collection_ownership_transitions_with_receipt(
                    fresh_routine, &receipt, &receipt_error)
                && mir_validate_emission_contract_with_receipt(
                    fresh_routine,
                    fresh_routine->has_cleanup_block,
                    false,
                    &receipt,
                    &receipt_error);
            free(receipt_error);
            receipt_error = NULL;
            TEST("MIR collection-effect receipt admits its exact immutable generation");
            EXPECT(receipt_control);
            MIRRoutine specialized_view = *fresh_routine;
            specialized_view.name = "Project_Int";
            bool specialized_control =
                mir_validate_collection_ownership_transitions_with_receipt(
                    &specialized_view, &receipt, &receipt_error)
                && mir_validate_emission_contract_with_receipt(
                    &specialized_view,
                    specialized_view.has_cleanup_block,
                    false,
                    &receipt,
                    &receipt_error);
            free(receipt_error);
            receipt_error = NULL;
            MIRRoutine damaged_view = specialized_view;
            damaged_view.block_count++;
            bool specialized_drift_refused =
                !mir_validate_emission_contract_with_receipt(
                    &damaged_view,
                    damaged_view.has_cleanup_block,
                    false,
                    &receipt,
                    &receipt_error)
                && receipt_error != NULL;
            free(receipt_error);
            receipt_error = NULL;
            TEST("MIR collection-effect receipt admits ABI views and refuses body drift");
            EXPECT(specialized_control && specialized_drift_refused);
            MIRCollectionEffectEvidenceReceipt damaged_receipt = receipt;
            damaged_receipt.snapshot = NULL;
            bool snapshot_refused =
                !mir_validate_emission_contract_with_receipt(
                    fresh_routine,
                    fresh_routine->has_cleanup_block,
                    false,
                    &damaged_receipt,
                    &receipt_error)
                && receipt_error != NULL;
            free(receipt_error);
            receipt_error = NULL;
            damaged_receipt = receipt;
            damaged_receipt.routine_count++;
            bool inventory_refused =
                !mir_validate_collection_ownership_transitions_with_receipt(
                    fresh_routine, &damaged_receipt, &receipt_error)
                && receipt_error != NULL;
            free(receipt_error);
            TEST("MIR collection-effect receipt refuses snapshot and inventory drift");
            EXPECT(snapshot_refused && inventory_refused);
            MIRInstruction saved = *push;
            ASTNode saved_call = *push->expr0;
            for (unsigned fault = 0; fault < 7; fault++) {
                if (fault == 0) {
                    push->collection_ownership_effect_kind =
                        PGY_COLLECTION_EFFECT_OWNED_STRING_PUSH;
                    push->collection_ownership_source_binding_id = fresh_id;
                }
                if (fault == 1)
                    push->expr0->data.call.semantic_collection_effect_kind =
                        PGY_COLLECTION_EFFECT_OWNED_STRING_PUSH;
                if (fault == 2)
                    push->expr0->data.call.semantic_collection_receiver_binding_id++;
                if (fault == 3)
                    push->expr0->data.call.semantic_collection_source_binding_id++;
                if (fault == 4)
                    push->expr0->data.call.semantic_collection_effect_set = false;
                if (fault == 5)
                    push->has_collection_ownership_receipt = false;
                if (fault == 6)
                    push->collection_ownership_receiver_binding_id++;
                bool refused = !mir_validate_collection_ownership_transitions(fresh_routine, NULL);
                *saved.expr0 = saved_call; *push = saved;
                TEST("MIR landed independent copy cannot forge owned cleanup");
                if (!refused) printf("\n  empty independent effect fault=%u not refused\n", fault);
                EXPECT(refused && mir_validate_collection_ownership_transitions(fresh_routine, NULL));
            }
            bool emission_control = mir_validate_emission_contract(
                fresh_routine, fresh_routine->has_cleanup_block, false, NULL);
            TEST("MIR private String effect reaches the routine emission contract");
            EXPECT(emission_control);
            if (emission_control) {
                for (unsigned fault = 0; fault < 5; fault++) {
                    if (fault == 0) {
                        push->has_collection_ownership_receipt = false;
                        push->expr0->data.call.semantic_collection_effect_set = false;
                    }
                    if (fault == 1) {
                        push->collection_ownership_effect_kind =
                            PGY_COLLECTION_EFFECT_OWNED_STRING_PUSH;
                        push->collection_ownership_source_binding_id = fresh_id;
                        push->expr0->data.call.semantic_collection_effect_kind =
                            PGY_COLLECTION_EFFECT_OWNED_STRING_PUSH;
                        push->expr0->data.call.semantic_collection_source_binding_id =
                            fresh_id;
                    }
                    if (fault == 2) {
                        push->collection_ownership_receiver_binding_id++;
                        push->expr0->data.call.semantic_collection_receiver_binding_id++;
                    }
                    if (fault == 3) {
                        push->collection_ownership_source_binding_id++;
                        push->expr0->data.call.semantic_collection_source_binding_id++;
                    }
                    if (fault == 4) {
                        push->collection_ownership_effect_kind = PGY_COLLECTION_EFFECT_DROP;
                        push->expr0->data.call.semantic_collection_effect_kind =
                            PGY_COLLECTION_EFFECT_DROP;
                    }
                    char *validation_error = NULL;
                    bool refused = !mir_validate(fresh_mir, &validation_error)
                        && validation_error != NULL;
                    free(validation_error);
                    validation_error = NULL;
                    bool emission_refused = !mir_validate_emission_contract(
                        fresh_routine, fresh_routine->has_cleanup_block, false,
                        &validation_error) && validation_error != NULL;
                    free(validation_error);
                    *saved.expr0 = saved_call;
                    *push = saved;
                    TEST("MIR private String effect rejects coherent receipt and AST forgery");
                    if (!refused || !emission_refused)
                        printf("\n  coherent private effect fault=%u full=%d emission=%d\n",
                            fault, refused, emission_refused);
                    EXPECT(refused && emission_refused && mir_validate(fresh_mir, NULL)
                        && mir_validate_emission_contract(fresh_routine,
                            fresh_routine->has_cleanup_block, false, NULL));
                }
                MIRProgram saved_program = *fresh_mir;
                MIRRoutine *saved_routines = malloc(
                    fresh_mir->routine_count * sizeof(*saved_routines));
                TEST("MIR private effect erasure has isolated routine snapshots");
                EXPECT(saved_routines != NULL);
                if (saved_routines != NULL) {
                    memcpy(saved_routines, fresh_mir->routines,
                        fresh_mir->routine_count * sizeof(*saved_routines));
                    MIRInstruction saved_push = *push;
                    ASTNode saved_push_call = *push->expr0;
                    fresh_mir->collection_effect_snapshot = NULL;
                    fresh_mir->collection_effect_source_program = NULL;
                    fresh_mir->has_collection_ownership_facts = false;
                    for (size_t r = 0; r < fresh_mir->routine_count; r++) {
                        MIRRoutine *routine = &fresh_mir->routines[r];
                        routine->hir_routine = NULL;
                        routine->collection_ownership_facts = NULL;
                        routine->collection_ownership_fact_count = 0;
                        routine->collection_ownership_fact_capacity = 0;
                    }
                    push->has_collection_ownership_receipt = false;
                    push->collection_ownership_effect_kind = 0;
                    push->collection_ownership_receiver_binding_id = 0;
                    push->collection_ownership_source_binding_id = 0;
                    push->expr0->data.call.semantic_collection_effect_set = false;
                    push->expr0->data.call.semantic_collection_effect_kind = 0;
                    push->expr0->data.call.semantic_collection_receiver_binding_id = 0;
                    push->expr0->data.call.semantic_collection_source_binding_id = 0;
                    char *validation_error = NULL;
                    bool evidence_refused = !mir_validate_collection_effect_evidence(
                        fresh_mir, NULL, &validation_error) && validation_error != NULL;
                    free(validation_error);
                    validation_error = NULL;
                    bool full_refused = !mir_validate(fresh_mir,
                        &validation_error) && validation_error != NULL;
                    free(validation_error);
                    validation_error = NULL;
                    bool emission_refused = !mir_validate_emission_contract(
                        fresh_routine, fresh_routine->has_cleanup_block, false,
                        &validation_error) && validation_error != NULL;
                    free(validation_error);
                    *saved_push.expr0 = saved_push_call;
                    *push = saved_push;
                    memcpy(fresh_mir->routines, saved_routines,
                        fresh_mir->routine_count * sizeof(*saved_routines));
                    *fresh_mir = saved_program;
                    free(saved_routines);
                    bool restored = mir_validate_collection_effect_evidence(
                        fresh_mir, NULL, NULL) && mir_validate(fresh_mir, NULL)
                        && mir_validate_emission_contract(fresh_routine,
                            fresh_routine->has_cleanup_block, false, NULL);
                    TEST("MIR private effect rejects coherent whole-family erasure");
                    if (!evidence_refused || !full_refused || !emission_refused ||
                        !restored)
                        printf("\n  whole-family erasure evidence=%d full=%d emission=%d restored=%d\n",
                            evidence_refused, full_refused, emission_refused,
                            restored);
                    EXPECT(evidence_refused && full_refused && emission_refused &&
                        restored);
                }
                if (push_block != NULL) {
                    MIRBasicBlock saved_block = *push_block;
                    size_t count = saved_block.instruction_count;
                    MIRInstruction *changed = malloc((count + 1) * sizeof(*changed));
                    TEST("MIR private effect operation mutations have isolated storage");
                    EXPECT(changed != NULL);
                    if (changed != NULL) {
                        uint32_t saved_source_id = fresh_routine->source_syntax_id;
                        for (unsigned fault = 0; fault < 3; fault++) {
                            memcpy(changed, saved_block.instructions,
                                count * sizeof(*changed));
                            push_block->instructions = changed;
                            push_block->instruction_capacity = count + 1;
                            if (fault == 0 || fault == 2) {
                                memmove(&changed[push_index],
                                    &changed[push_index + 1],
                                    (count - push_index - 1) * sizeof(*changed));
                                push_block->instruction_count = count - 1;
                                if (fault == 2)
                                    fresh_routine->source_syntax_id = UINT32_MAX;
                            } else {
                                memmove(&changed[push_index + 2],
                                    &changed[push_index + 1],
                                    (count - push_index - 1) * sizeof(*changed));
                                changed[push_index + 1] = changed[push_index];
                                push_block->instruction_count = count + 1;
                            }
                            char *validation_error = NULL;
                            bool refused = !mir_validate(fresh_mir,
                                &validation_error) && validation_error != NULL;
                            free(validation_error);
                            validation_error = NULL;
                            bool emission_refused =
                                !mir_validate_emission_contract(fresh_routine,
                                    fresh_routine->has_cleanup_block, false,
                                    &validation_error) && validation_error != NULL;
                            free(validation_error);
                            *push_block = saved_block;
                            fresh_routine->source_syntax_id = saved_source_id;
                            TEST("MIR private effect needs one instruction in its exact caller");
                            if (!refused || !emission_refused)
                                printf("\n  private effect operation fault=%u full=%d emission=%d\n",
                                    fault, refused, emission_refused);
                            EXPECT(refused && emission_refused &&
                                mir_validate(fresh_mir, NULL) &&
                                mir_validate_emission_contract(fresh_routine,
                                    fresh_routine->has_cleanup_block, false,
                                    NULL));
                        }
                        free(changed);
                    }
                }
                Lexer *foreign_lexer = lexer_create(
                    "func Foreign() -> Void { return; }");
                Parser *foreign_parser = parser_create(foreign_lexer);
                ASTNode *foreign_program = parser_parse_program(foreign_parser);
                TEST("MIR private effect foreign program fault has an AST owner");
                EXPECT(foreign_program != NULL &&
                    !parser_has_error(foreign_parser));
                if (foreign_program != NULL &&
                    !parser_has_error(foreign_parser)) {
                    PgyCollectionEffectSnapshot *saved_snapshot =
                        fresh_mir->collection_effect_snapshot;
                    const ASTNode *saved_program =
                        fresh_mir->collection_effect_source_program;
                    MIRRoutine saved_routine = *fresh_routine;
                    for (unsigned fault = 0; fault < 7; fault++) {
                        if (fault == 0)
                            fresh_mir->collection_effect_snapshot = NULL;
                        if (fault == 1)
                            fresh_mir->collection_effect_source_program = NULL;
                        if (fault == 2)
                            fresh_mir->collection_effect_source_program =
                                foreign_program;
                        if (fault == 3) fresh_routine->source_syntax_id++;
                        if (fault == 4) fresh_routine->hir_routine = NULL;
                        if (fault == 5) fresh_routine->program = NULL;
                        if (fault == 6) fresh_routine->id = UINT32_MAX;
                        char *validation_error = NULL;
                        bool refused = !mir_validate(fresh_mir,
                            &validation_error) && validation_error != NULL;
                        free(validation_error);
                        validation_error = NULL;
                        bool emission_refused =
                            !mir_validate_emission_contract(fresh_routine,
                                fresh_routine->has_cleanup_block, false,
                                &validation_error) && validation_error != NULL;
                        free(validation_error);
                        fresh_mir->collection_effect_snapshot = saved_snapshot;
                        fresh_mir->collection_effect_source_program =
                            saved_program;
                        *fresh_routine = saved_routine;
                        TEST("MIR private effect requires its retained owner and exact routine");
                        if (!refused || !emission_refused)
                            printf("\n  private effect owner fault=%u full=%d emission=%d\n",
                                fault, refused, emission_refused);
                        EXPECT(refused && emission_refused &&
                            mir_validate(fresh_mir, NULL) &&
                            mir_validate_emission_contract(fresh_routine,
                                fresh_routine->has_cleanup_block, false,
                                NULL));
                    }
                }
                ast_destroy(foreign_program);
                parser_destroy(foreign_parser);
                lexer_destroy(foreign_lexer);
                char **view_param_names = calloc(
                    fresh_routine->param_count > 0 ? fresh_routine->param_count : 1,
                    sizeof(*view_param_names));
                TEST("MIR emission view has isolated ABI pointer storage");
                EXPECT(view_param_names != NULL);
                if (view_param_names != NULL) {
                    char view_name[] = "ProjectEmissionView";
                    for (size_t p = 0; p < fresh_routine->param_count; p++)
                        view_param_names[p] = fresh_routine->param_type_names[p];
                    MIRRoutine view = *fresh_routine;
                    view.name = view_name;
                    view.param_type_names = view_param_names;
                    bool view_control = mir_validate_emission_contract(
                        &view, view.has_cleanup_block, false, NULL);
                    TEST("MIR emission accepts a canonical-backed ABI/name view");
                    EXPECT(view_control);
                    if (view_control) {
                        MIRSourceLocalType detached_local = {0};
                        for (unsigned fault = 0; fault < 8; fault++) {
                            MIRRoutine damaged = view;
                            MIRCollectionOwnershipFact *copied_facts = NULL;
                            if (fault == 0) damaged.source_syntax_id = UINT32_MAX;
                            if (fault == 1) damaged.program = NULL;
                            if (fault == 2) damaged.hir_routine = NULL;
                            if (fault == 3) damaged.ast = NULL;
                            if (fault == 4) {
                                copied_facts = malloc(damaged.collection_ownership_fact_count *
                                    sizeof(*copied_facts));
                                if (copied_facts != NULL) {
                                    memcpy(copied_facts, damaged.collection_ownership_facts,
                                        damaged.collection_ownership_fact_count * sizeof(*copied_facts));
                                    damaged.collection_ownership_facts = copied_facts;
                                }
                            }
                            if (fault == 5) damaged.source_local_types =
                                damaged.source_local_types == NULL ? &detached_local : NULL;
                            if (fault == 6) damaged.source_local_type_count++;
                            if (fault == 7) damaged.source_local_type_capacity++;
                            char *validation_error = NULL;
                            bool refused = (fault != 4 || copied_facts != NULL) &&
                                !mir_validate_emission_contract(&damaged,
                                    damaged.has_cleanup_block, false,
                                    &validation_error) && validation_error != NULL;
                            free(validation_error);
                            free(copied_facts);
                            TEST("MIR emission view cannot replace canonical routine evidence");
                            if (!refused)
                                printf("\n  private effect view identity fault=%u not refused\n", fault);
                            EXPECT(refused && mir_validate(fresh_mir, NULL) &&
                                mir_validate_emission_contract(&view,
                                    view.has_cleanup_block, false, NULL));
                        }
                        if (push_block != NULL) {
                            MIRBasicBlock *detached_blocks = malloc(
                                fresh_routine->block_count * sizeof(*detached_blocks));
                            size_t count = push_block->instruction_count;
                            MIRInstruction *detached_instructions = malloc(
                                (count + 1) * sizeof(*detached_instructions));
                            TEST("MIR emission view mutation has detached block storage");
                            EXPECT(detached_blocks != NULL && detached_instructions != NULL);
                            if (detached_blocks != NULL && detached_instructions != NULL) {
                                size_t block_index = (size_t)(push_block - fresh_routine->blocks);
                                for (unsigned fault = 0; fault < 4; fault++) {
                                    memcpy(detached_blocks, fresh_routine->blocks,
                                        fresh_routine->block_count * sizeof(*detached_blocks));
                                    memcpy(detached_instructions, push_block->instructions,
                                        count * sizeof(*detached_instructions));
                                    detached_blocks[block_index].instructions = detached_instructions;
                                    detached_blocks[block_index].instruction_capacity = count + 1;
                                    ASTNode call_copy = *push->expr0;
                                    if (fault == 1)
                                        detached_instructions[push_index].has_collection_ownership_receipt = false;
                                    if (fault == 2) {
                                        memmove(&detached_instructions[push_index + 2],
                                            &detached_instructions[push_index + 1],
                                            (count - push_index - 1) * sizeof(*detached_instructions));
                                        detached_instructions[push_index + 1] =
                                            detached_instructions[push_index];
                                        detached_blocks[block_index].instruction_count = count + 1;
                                    }
                                    if (fault == 3) {
                                        detached_instructions[push_index].collection_ownership_effect_kind =
                                            PGY_COLLECTION_EFFECT_OWNED_STRING_PUSH;
                                        detached_instructions[push_index].collection_ownership_source_binding_id =
                                            fresh_id;
                                        call_copy.data.call.semantic_collection_effect_kind =
                                            PGY_COLLECTION_EFFECT_OWNED_STRING_PUSH;
                                        call_copy.data.call.semantic_collection_source_binding_id = fresh_id;
                                        detached_instructions[push_index].expr0 = &call_copy;
                                        detached_instructions[push_index].ast = &call_copy;
                                    }
                                    MIRRoutine damaged = view;
                                    damaged.blocks = detached_blocks;
                                    char *validation_error = NULL;
                                    bool refused = !mir_validate_emission_contract(&damaged,
                                        damaged.has_cleanup_block, false,
                                        &validation_error) && validation_error != NULL;
                                    free(validation_error);
                                    TEST("MIR emission view rejects detached or forged blocks");
                                    if (!refused)
                                        printf("\n  private effect detached view fault=%u not refused\n", fault);
                                    EXPECT(refused && mir_validate(fresh_mir, NULL) &&
                                        mir_validate_emission_contract(&view,
                                            view.has_cleanup_block, false, NULL));
                                }
                            }
                            free(detached_instructions);
                            free(detached_blocks);
                        }
                    }
                    free(view_param_names);
                }
            }
        }
        mir_destroy(fresh_mir); rir_destroy(fresh_rir); hir_destroy(fresh_hir);
    }
    {
        const char *transport_source =
            "struct TextNode{text:String;}struct Arena{rows:Array<String>;risk:Array<String>;}"
            "func Fresh(node:TextNode)->String{return Concat(\"fresh\",\" value\");}"
            "func Project(nodes:Array<TextNode>)->Arena{let risk:Array<String> = [];"
            "var rows:Array<String> = [\"a\"];ArrayPush(rows,Fresh(nodes[0]));return Arena(rows,risk);}"
            "func Main()->Void{let nodes:Array<TextNode> = [TextNode(\"name\")];"
            "let arena=Project(nodes);Log(arena.rows[1]);}";
        Lexer *lexer = lexer_create(transport_source);
        Parser *parser = parser_create(lexer);
        ASTNode *ast = parser_parse_program(parser);
        MIRLandingSource transport_landing = {transport_source};
        char *landing_error = NULL;
        SemanticResult *sem = parser_has_error(parser) ? NULL :
            semantic_analyze_landing_fixed_point(&ast,
                reload_mir_landing_source, &transport_landing,
                &landing_error);
        ASTNode *project = ast == NULL ? NULL : ast_program_statement(ast, 3);
        ASTNode *body = project == NULL ? NULL : ast_func_body(project);
        ASTNode *call = body == NULL ? NULL : ast_block_statement(body, 2);
        char *error = NULL;
        HIRSemanticProjectionFailure failure = HIR_SEMANTIC_PROJECTION_NONE;
        HIRProgram *accepted = sem == NULL || !sem->success ? NULL :
            hir_lower_with_semantic_facts(sem, &failure, &error);
        DIRProgram *accepted_dir = accepted == NULL ? NULL :
            dir_lower_with_hir_facts(ast, accepted, &error);
        RIRProgram *accepted_rir = accepted == NULL ? NULL : rir_lower(ast, &error);
        if (accepted_rir != NULL)
            (void)rir_enrich_with_hir_flow(accepted_rir, accepted, &error);
        MIRLowerRequest request;
        mir_lower_request_init(&request, accepted, accepted_rir, sem);
        mir_lower_request_bind_dir(&request, accepted_dir);
        MIRProgram *accepted_mir = accepted == NULL || accepted_rir == NULL ||
            accepted_dir == NULL ? NULL : mir_lower(&request, &error);
        bool control = accepted != NULL && call != NULL && call->type == AST_CALL &&
            accepted_mir != NULL && hir_collection_effect_snapshot_current(sem, accepted, NULL);
        TEST("HIR retains admitted private effects after semantic context teardown");
        if (!control) printf("\n  semantic=%d HIR=%d call=%d failure=%d error=%s\n",
            sem != NULL && sem->success, accepted != NULL, call != NULL,
            (int)failure, error != NULL ? error : "none");
        EXPECT(control);
        free(error); error = NULL;
        if (control) {
            ASTNode saved_call = *call;
            PgyCollectionEffectSnapshot *saved_snapshot = sem->collection_effect_snapshot;
            for (unsigned fault = 0; fault < 5; fault++) {
                if (fault == 0) call->data.call.semantic_collection_effect_set = false;
                if (fault == 1) call->data.call.semantic_collection_effect_kind = PGY_COLLECTION_EFFECT_OWNED_STRING_PUSH;
                if (fault == 2) call->data.call.semantic_collection_receiver_binding_id++;
                if (fault == 3) call->data.call.semantic_collection_source_binding_id++;
                if (fault == 4) sem->collection_effect_snapshot = NULL;
                HIRProgram *rejected = hir_lower_with_semantic_facts(sem, &failure, &error);
                bool refused = rejected == NULL &&
                    failure == HIR_SEMANTIC_PROJECTION_COLLECTION_OWNERSHIP && error != NULL;
                bool request_refused = !hir_collection_effect_snapshot_current(sem, accepted, NULL);
                hir_destroy(rejected); free(error); error = NULL;
                MIRProgram *rejected_mir = mir_lower(&request, &error);
                request_refused = request_refused && rejected_mir == NULL && error != NULL;
                mir_destroy(rejected_mir); free(error); error = NULL;
                *call = saved_call; sem->collection_effect_snapshot = saved_snapshot;
                TEST("HIR refuses deleted or rewritten borrowed independent effects before MIR");
                if (!refused || !request_refused) printf("\n  transport fault=%u HIR=%d request=%d\n",
                    fault, refused, request_refused);
                EXPECT(refused && request_refused && hir_collection_effect_snapshot_current(sem, accepted, NULL));
            }
            HIRRoutine *actual = NULL;
            for (size_t r = 0; r < accepted->routine_count; r++)
                if (accepted->routines[r].ast == project) actual = &accepted->routines[r];
            bool member = actual != NULL;
            TEST("HIR expected effect caller is present in the lowered routine owner");
            EXPECT(member);
            if (member) {
                HIRRoutine saved_routine = *actual;
                for (unsigned fault = 0; fault < 6; fault++) {
                    if (fault == 0) actual->body = NULL;
                    if (fault == 1) actual->source_syntax_id++;
                    if (fault == 2) actual->ast = body;
                    if (fault == 3) actual->has_cfg = false;
                    if (fault == 4) actual->cfg.blocks = NULL;
                    if (fault == 5) actual->cfg.block_capacity = 0;
                    bool refused = !hir_collection_effect_snapshot_current(sem, accepted, NULL);
                    MIRProgram *rejected_mir = mir_lower(&request, &error);
                    refused = refused && rejected_mir == NULL && error != NULL;
                    mir_destroy(rejected_mir); free(error); error = NULL;
                    *actual = saved_routine;
                    TEST("MIR request cannot use a detached expected caller body");
                    EXPECT(refused && hir_collection_effect_snapshot_current(sem, accepted, NULL));
                }
                HIRBasicBlock *effect_block = NULL;
                size_t effect_statement = 0, occurrences = 0;
                for (size_t b = 0; b < actual->cfg.block_count; b++)
                    for (size_t s = 0; s < actual->cfg.blocks[b].statement_count; s++)
                        if (actual->cfg.blocks[b].statements[s] == call) {
                            effect_block = &actual->cfg.blocks[b];
                            effect_statement = s; occurrences++;
                        }
                TEST("HIR private effect has one actual CFG statement witness");
                EXPECT(occurrences == 1 && effect_block != NULL);
                if (occurrences == 1 && effect_block != NULL) {
                    HIRBasicBlock saved_block = *effect_block;
                    size_t count = effect_block->statement_count;
                    ASTNode **changed = malloc((count + 1) * sizeof(*changed));
                    TEST("HIR effect omission mutation has isolated statement storage");
                    EXPECT(changed != NULL);
                    if (changed != NULL) {
                        for (unsigned fault = 0; fault < 3; fault++) {
                            memcpy(changed, saved_block.statements, count * sizeof(*changed));
                            effect_block->statements = changed;
                            if (fault == 0) {
                                memmove(&changed[effect_statement], &changed[effect_statement + 1],
                                    (count - effect_statement - 1) * sizeof(*changed));
                                effect_block->statement_count = count - 1;
                            }
                            if (fault == 1) changed[effect_statement] = ast_block_statement(body, 0);
                            if (fault == 2) {
                                changed[count] = call;
                                effect_block->statement_count = count + 1;
                                effect_block->statement_capacity = count + 1;
                            }
                            bool refused = !hir_collection_effect_snapshot_current(sem, accepted, NULL);
                            MIRProgram *rejected_mir = mir_lower(&request, &error);
                            refused = refused && rejected_mir == NULL && error != NULL;
                            mir_destroy(rejected_mir); free(error); error = NULL;
                            *effect_block = saved_block;
                            TEST("MIR request refuses erased, replaced or duplicated CFG effects");
                            if (!refused) printf("\n  actual CFG effect fault=%u not refused\n", fault);
                            EXPECT(refused && hir_collection_effect_snapshot_current(sem, accepted, NULL));
                        }
                        free(changed);
                    }
                }
            }
        }
        mir_destroy(accepted_mir); rir_destroy(accepted_rir); dir_destroy(accepted_dir);
        hir_destroy(accepted);
        TEST("semantic effect ledger survives MIR-first destruction");
        EXPECT(sem != NULL && sem->success &&
            semantic_collection_effect_snapshot_current(
                sem->collection_effect_snapshot, sem->annotated_ast, NULL));
        free(landing_error);
        semantic_result_destroy(sem);
        ast_destroy(ast); parser_destroy(parser); lexer_destroy(lexer);
    }
    {
        const char *source =
            "struct TextNode{text:String;}struct Arena{rows:Array<String>;}"
            "func Fresh(node:TextNode)->String{return Concat(\"fresh\",\" value\");}"
            "func Project(nodes:Array<TextNode>)->Arena{var rows:Array<String> = [];"
            "ArrayPush(rows,Fresh(nodes[0]));return Arena(rows);}"
            "func Main()->Void{let nodes:Array<TextNode> = [TextNode(\"name\")];"
            "let arena=Project(nodes);Log(arena.rows[0]);}";
        Lexer *lexer = lexer_create(source);
        Parser *parser = parser_create(lexer);
        ASTNode *ast = parser_parse_program(parser);
        SemanticResult *sem = parser_has_error(parser) ? NULL :
            semantic_analyze(ast);
        char *error = NULL;
        HIRProgram *hir = sem == NULL || !sem->success ? NULL :
            hir_lower_with_semantic_facts(sem, NULL, &error);
        DIRProgram *dir = hir == NULL ? NULL :
            dir_lower_with_hir_facts(ast, hir, &error);
        RIRProgram *rir = hir == NULL ? NULL : rir_lower(ast, &error);
        if (hir != NULL && rir != NULL)
            (void)rir_enrich_with_hir_flow(rir, hir, &error);
        MIRProgram *mir = NULL;
        if (hir != NULL && dir != NULL && rir != NULL &&
            dir_validate(dir, &error)) {
            MIRLowerRequest request;
            mir_lower_request_init(&request, hir, rir, sem);
            mir_lower_request_bind_dir(&request, dir);
            mir = mir_lower(&request, &error);
        }
        bool control = sem != NULL && sem->success && mir != NULL &&
            mir->collection_effect_snapshot == sem->collection_effect_snapshot &&
            mir_validate(mir, NULL);
        TEST("MIR retains exact independent String lifetime site facts");
        EXPECT(control && mir->string_lifetime != &sem->string_lifetime &&
            mir->string_lifetime->count == sem->string_lifetime.count &&
            mir->string_lifetime->count != 0 &&
            mir->string_lifetime->sites != sem->string_lifetime.sites &&
            string_sites_kept(mir->string_lifetime, &sem->string_lifetime));
        TEST("MIR owns a reference to the semantic effect ledger");
        if (!control) printf("\n  semantic-first lifetime error=%s\n",
            error != NULL ? error : "none");
        EXPECT(control);
        free(error);
        /* The ledger is independently retained, but existing IR Type borrows
         * still require their original registry until all IRs are destroyed. */
        TypeRegistry *borrowed_types = sem == NULL ? NULL : sem->owned_types;
        if (sem != NULL) sem->owned_types = NULL;
        semantic_result_destroy(sem);
        sem = NULL;
        TEST("MIR private effect evidence survives semantic result destruction");
        EXPECT(control && mir_validate(mir, NULL));
        mir_destroy(mir); rir_destroy(rir); dir_destroy(dir);
        hir_destroy(hir); ast_destroy(ast);
        type_registry_destroy(borrowed_types);
        parser_destroy(parser); lexer_destroy(lexer);
    }
}
