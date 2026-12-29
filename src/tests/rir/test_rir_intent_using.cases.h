/* Mutate only validator inputs. Never emit a program from a changed row. */
static bool
using_hir_refused(SemanticResult *sem)
{
    HIRSemanticProjectionFailure failure;
    char *error = NULL;
    HIRProgram *bad = hir_lower_with_semantic_facts(sem, &failure, &error);
    bool refused = !bad && error && strstr(error, "intent using");
    hir_destroy(bad);
    free(error);
    return refused;
}

static void
test_checked_intent_using(void)
{
    const char *source =
        "subject Buyer { var hp: Int; action Read(self) -> Int { return hp; } }\n"
        "zone Desk { subject slot buyer: Buyer }\n"
        "zone Backup { subject slot buyer: Buyer }\n"
        "type Partner = Desk;\n"
        "intent Visit(left: Desk, right: Desk, third: Partner, buyer: Buyer) {\n"
        " step A { where: Desk; using: left; who: buyer; on: buyer.Read(); expect: true; }\n"
        " step B { where: Desk; using: right; who: buyer; expect: true; }\n"
        " step C { where: Desk; using: third; who: buyer; expect: true; }\n"
        "}\n";
    Lexer *lexer = lexer_create(source);
    Parser *parser = parser_create(lexer);
    ASTNode *ast = parser_parse_program(parser);
    SemanticResult *sem = semantic_analyze(ast);
    HIRSemanticProjectionFailure failure;
    char *error = NULL;
    HIRProgram *hir = NULL, *raw = NULL;
    RIRProgram *rir = NULL;
    TEST("checked ordinary intent has two distinct explicit reads");
    bool ok = !parser_has_error(parser) && sem && sem->success &&
        sem->intent_using_snapshot && sem->intent_using_count == 3;
    EXPECT(ok);
    if (!ok) goto done;
    PgyIntentUsingFact *a = sem->intent_using_facts, *b = a + 1;
    PgyIntentUsingFact saved = *b;
    EXPECT(a[2].kind == PGY_USING_VALUE && !a[2].expression_id &&
           a[2].participant_index == SIZE_MAX);
    ASTNode *intent = ast_program_statement(ast, 4);
    ASTNode **steps = ast_intent_decl_steps(intent, NULL);
    ASTNode **params = ast_intent_decl_involves(intent, NULL);
    uint32_t other = ast_node_stable_id(ast_program_statement(ast, 2));
    ok = steps && params && other && a->kind == PGY_USING_EXPLICIT_ZONE_READ &&
        b->kind == a->kind && a->participant_index == 0 && b->participant_index == 1 &&
        a->zone_decl_id != other && a->zone_decl_id == b->zone_decl_id &&
        a->participant_decl_id != b->participant_decl_id &&
        b->participant_decl_id == ast_node_stable_id(params[1]);
    EXPECT(ok);
    if (!ok) goto done;

    TEST("semantic public projection cannot re-authorize itself");
    b->participant_decl_id = a->participant_decl_id;
    EXPECT(using_hir_refused(sem));
    *b = saved;
    b->zone_decl_id = other;
    EXPECT(using_hir_refused(sem));
    *b = *a;
    EXPECT(using_hir_refused(sem));
    *b = saved;
    sem->intent_using_count--;
    EXPECT(using_hir_refused(sem));
    sem->intent_using_count++;
    hir = hir_lower_with_semantic_facts(sem, &failure, &error);
    if (error) fprintf(stderr, "HIR: %s\n", error);
    EXPECT(hir != NULL);
    if (!hir) goto done;
    HIRRoutine *routine = NULL;
    for (size_t i = 0; i < hir->routine_count; ++i)
        if (hir->routines[i].ast == intent) routine = &hir->routines[i];
    ok = routine && routine->ordinary_intent_checked && routine->intent_using_count == 3 &&
        routine->intent_using != a && pgy_using_same(routine->intent_using + 1, b);
    EXPECT(ok);
    if (!ok) goto done;

    TEST("stale same-ID source / missing or swapped step is refused");
    ASTNode *where = ast_intent_step_where_type(steps[1]);
    char *old = where->data.type.name;
    where->data.type.name = "Backup";
    EXPECT(!hir_validate(hir, NULL) && !pgy_using_current(sem->intent_using_snapshot, ast));
    where->data.type.name = old;
    ASTNode *alias = ast_type_alias_target_type(ast_program_statement(ast, 3));
    old = alias->data.type.name;
    alias->data.type.name = "Backup";
    EXPECT(!hir_validate(hir, NULL) && !pgy_using_current(sem->intent_using_snapshot, ast));
    alias->data.type.name = old;
    ASTNode *type = ast_intent_involves_subject_type(params[1]);
    old = type->data.type.name;
    type->data.type.name = "Backup";
    EXPECT(!hir_validate(hir, NULL));
    type->data.type.name = old;
    PgyUsingSnapshot *receipt = hir->intent_using_snapshot;
    hir->intent_using_snapshot = NULL;
    EXPECT(!hir_validate(hir, NULL));
    hir->intent_using_snapshot = receipt;
    old = params[1]->data.intent_involves.alias;
    params[1]->data.intent_involves.alias = "left";
    EXPECT(!hir_validate(hir, NULL));
    params[1]->data.intent_involves.alias = old;
    routine->intent_using[1].expression_id = a->expression_id;
    EXPECT(!hir_validate(hir, NULL));
    routine->intent_using[1] = saved;
    routine->intent_using_count--;
    EXPECT(!hir_validate(hir, NULL));
    routine->intent_using_count++;
    HIRBasicBlock *last = &routine->cfg.blocks[routine->cfg.block_count - 1];
    ASTNode *last_step = last->statements[0];
    last->statements[0] = steps[0];
    EXPECT(!hir_validate(hir, NULL));
    last->statements[0] = last_step;
    EXPECT(hir_validate(hir, NULL));
    raw = hir_lower(ast, NULL);
    EXPECT(raw && !rir_lower_with_hir_facts(ast, raw, NULL));

    TEST("HIR to RIR explicit read identity and order");
    rir = rir_lower_with_hir_facts(ast, hir, &error);
    if (error) fprintf(stderr, "RIR: %s\n", error);
    EXPECT(rir && rir_intent_reads_current(rir, hir));
    if (!rir) goto done;
    RIROp *reads[2] = {0}, *call = NULL;
    size_t n = 0;
    for (size_t i = 0; i < rir->scope_count; ++i) {
        RIRScope *scope = &rir->scopes[i];
        if (scope->kind != RIR_SCOPE_INTENT) continue;
        EXPECT(!scope->resource_identity_verified);
        bool mutated = false;
        for (size_t j = 0; j < scope->fact_count; ++j) {
            RIRFact *resource = &scope->facts[j];
            if (resource->kind == RIR_FACT_RESOURCE && resource->ast == params[1]) {
                resource->ast = params[0];
                EXPECT(!rir_intent_reads_current(rir, hir));
                resource->ast = params[1];
                RIRFact original = *resource;
                resource->name = "left";
                EXPECT(!rir_intent_reads_current(rir, hir));
                *resource = original;
                resource->slot_anchor = "left";
                EXPECT(!rir_intent_reads_current(rir, hir));
                *resource = original;
                resource->arg0 = "Backup";
                EXPECT(!rir_intent_reads_current(rir, hir));
                *resource = original;
                resource->declaration_syntax_id = a->participant_decl_id;
                EXPECT(!rir_intent_reads_current(rir, hir));
                *resource = original;
                mutated = true;
                break;
            }
        }
        EXPECT(mutated);
        for (size_t j = 0; j < scope->op_count; ++j)
            if (scope->ops[j].kind == RIR_OP_READ && scope->ops[j].ast &&
                scope->ops[j].ast->type == AST_CALL) {
                EXPECT(!call);
                call = &scope->ops[j];
            } else if (scope->ops[j].kind == RIR_OP_READ) {
                if (n < 2) reads[n++] = &scope->ops[j];
                else EXPECT(scope->ops[j].intent_read.kind == PGY_USING_NONE);
            }
    }
    EXPECT(n == 2);
    if (n != 2) goto done;
    EXPECT(pgy_using_same(&reads[0]->intent_read, a) &&
           pgy_using_same(&reads[1]->intent_read, b));
    TEST("a call to an action named Read is no using event and cannot claim one");
    EXPECT(call && call->intent_read.kind == PGY_USING_NONE);
    if (!call) goto done;
    call->intent_read = *a;
    EXPECT(!rir_intent_reads_current(rir, hir));
    call->intent_read = (PgyIntentUsingFact){0};
    ASTNode *read_step = reads[0]->ast;
    reads[0]->ast = call->ast;
    EXPECT(!rir_intent_reads_current(rir, hir));
    reads[0]->ast = read_step;
    EXPECT(rir_intent_reads_current(rir, hir));
    TEST("explicit reads keep checked displays after ResourceFlow enrichment");
    EXPECT(rir_enrich_with_hir_flow(rir, hir, &error));
    EXPECT(rir_validate_semantic_hir_flow_coverage(rir, hir, sem, NULL));
    RIROp original = *reads[1];
    reads[1]->subject = reads[0]->subject;
    EXPECT(!rir_validate_semantic_hir_flow_coverage(rir, hir, sem, NULL));
    *reads[1] = original;
    reads[1]->slot_anchor = reads[0]->slot_anchor;
    EXPECT(!rir_intent_reads_current(rir, hir));
    *reads[1] = original;
    reads[1]->arg0 = reads[0]->arg0;
    EXPECT(!rir_intent_reads_current(rir, hir));
    *reads[1] = original;
    reads[1]->arg1 = "Backup";
    EXPECT(!rir_intent_reads_current(rir, hir));
    *reads[1] = original;
    EXPECT(rir_validate_semantic_hir_flow_coverage(rir, hir, sem, NULL));
    reads[1]->intent_read = reads[0]->intent_read;
    EXPECT(!rir_intent_reads_current(rir, hir));
    reads[1]->intent_read = saved;
    reads[1]->intent_read.zone_decl_id = other;
    EXPECT(!rir_intent_reads_current(rir, hir));
    reads[1]->intent_read = saved;
    reads[1]->intent_read_ordinal = 0;
    EXPECT(!rir_intent_reads_current(rir, hir));
    reads[1]->intent_read_ordinal = 1;
    reads[1]->intent_read = (PgyIntentUsingFact){0};
    EXPECT(!rir_intent_reads_current(rir, hir));
    reads[1]->intent_read = saved;
    EXPECT(rir_intent_reads_current(rir, hir));
done:
    free(error);
    rir_destroy(rir);
    hir_destroy(raw);
    hir_destroy(hir);
    semantic_result_destroy(sem);
    ast_destroy(ast);
    parser_destroy(parser);
    lexer_destroy(lexer);
}
