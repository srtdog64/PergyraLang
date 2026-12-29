static void
test_intent_compression_semantics(void)
{
    printf("\n[intent_compression]\n");

    TEST("intent step derives who from single subject participant");
    {
        const char *source =
            "subject Player { var hp: Int; }\n"
            "effect Marked for bearer: Player {\n"
            "    subject slot bearer: Player\n"
            "}\n"
            "zone Arena {\n"
            "    subject slot player: Player\n"
            "    effect slot marked: Marked\n"
            "    authority player\n"
            "}\n"
            "intent Charge(arena: Arena, player: Player) {\n"
            "    step Verify {\n"
            "        where: Arena;\n"
            "        using: arena;\n"
            "        causes: Marked;\n"
            "        authorized by: player;\n"
            "        expect: true;\n"
            "    }\n"
            "}\n";
        Lexer *lexer = lexer_create(source);
        Parser *parser = parser_create(lexer);
        ASTNode *program = parser_parse_program(parser);
        SemanticResult *result = semantic_analyze(program);
        ASTNode *intent = NULL;
        ASTNode *step = NULL;

        if (program != NULL && program->type == AST_PROGRAM) {
            for (size_t i = 0; i < program->data.program.count; i++) {
                ASTNode *stmt = program->data.program.statements[i];
                if (stmt != NULL && stmt->type == AST_INTENT_DECL) {
                    intent = stmt;
                    break;
                }
            }
        }
        if (intent != NULL && intent->data.intent_decl.step_count > 0)
            step = intent->data.intent_decl.steps[0];

        EXPECT(!parser_has_error(parser));
        EXPECT(result != NULL && result->error_count == 0);
        EXPECT(result && result->intent_using_count == 1);
        if (result && result->intent_using_count == 1 && step) {
            const PgyIntentUsingFact *r = result->intent_using_facts;
            ASTNode *use = ast_intent_step_using_expr(step);
            ASTNode *participant = ast_intent_decl_involves(intent, NULL)[0];
            EXPECT(r->kind == PGY_USING_EXPLICIT_ZONE_READ);
            EXPECT(r->intent_id == ast_node_stable_id(intent) &&
                   r->step_id == ast_node_stable_id(step) &&
                   r->step_index == 0 && r->step_count == 1);
            EXPECT(r->expression_id && r->expression_id == ast_node_stable_id(use));
            EXPECT(r->participant_index == 0 && r->participant_decl_id &&
                   r->participant_decl_id == ast_node_stable_id(participant) &&
                   r->participant_decl_id == ast_identifier_binding_syntax_id(use));
            EXPECT(r->zone_decl_id && r->zone_decl_id ==
                   ast_node_stable_id(ast_program_statement(program, 2)));
        }
        EXPECT(step != NULL && step->data.intent_step.derived_who_from_single_participant);
        EXPECT(step != NULL && step->data.intent_step.who_count == 1);
        EXPECT(step != NULL && strcmp(step->data.intent_step.who_names[0], "player") == 0);
        EXPECT(step != NULL && !step->data.intent_step.derived_authorized_by_from_zone);
        EXPECT(step != NULL && step->data.intent_step.authorized_by_count == 1);
        EXPECT(step != NULL && strcmp(step->data.intent_step.authorized_by[0], "player") == 0);

        semantic_result_destroy(result);
        ast_destroy(program);
        parser_destroy(parser);
        lexer_destroy(lexer);
    }

    TEST("invalid second using discards the first checked read");
    {
        const char *source =
            "subject Buyer { var hp: Int; }\n"
            "zone Desk { subject slot buyer: Buyer }\n"
            "intent Visit(desk: Desk, buyer: Buyer) {\n"
            " step A { where: Desk; using: desk; who: buyer; expect: true; }\n"
            " step B { where: Desk; using: buyer; who: buyer; expect: true; }\n"
            "}\n";
        Lexer *lexer = lexer_create(source);
        Parser *parser = parser_create(lexer);
        ASTNode *program = parser_parse_program(parser);
        SemanticResult *result = semantic_analyze(program);
        EXPECT(!parser_has_error(parser));
        EXPECT(result && !result->success && result->error_count > 0);
        EXPECT(ctx_has_diagnostic_substring_from_result(result, "using binding must match zone type"));
        EXPECT(result && !result->intent_using_facts && !result->intent_using_count);
        semantic_result_destroy(result);
        ast_destroy(program);
        parser_destroy(parser);
        lexer_destroy(lexer);
    }

    TEST("intent step keeps who explicit when subject participant is ambiguous");
    {
        const char *source =
            "subject Player { var hp: Int; }\n"
            "effect Marked for bearer: Player {\n"
            "    subject slot bearer: Player\n"
            "}\n"
            "zone Arena {\n"
            "    subject slot player: Player\n"
            "    subject slot rival: Player\n"
            "    effect slot marked: Marked\n"
            "    authority player\n"
            "}\n"
            "intent Charge(arena: Arena, player: Player, rival: Player) {\n"
            "    step Verify {\n"
            "        where: Arena;\n"
            "        using: arena;\n"
            "        causes: Marked;\n"
            "        expect: true;\n"
            "    }\n"
            "}\n";
        Lexer *lexer = lexer_create(source);
        Parser *parser = parser_create(lexer);
        ASTNode *program = parser_parse_program(parser);
        SemanticResult *result = semantic_analyze(program);
        ASTNode *intent = NULL;
        ASTNode *step = NULL;

        if (program != NULL && program->type == AST_PROGRAM) {
            for (size_t i = 0; i < program->data.program.count; i++) {
                ASTNode *stmt = program->data.program.statements[i];
                if (stmt != NULL && stmt->type == AST_INTENT_DECL) {
                    intent = stmt;
                    break;
                }
            }
        }
        if (intent != NULL && intent->data.intent_decl.step_count > 0)
            step = intent->data.intent_decl.steps[0];

        EXPECT(!parser_has_error(parser));
        EXPECT(result != NULL && result->error_count > 0);
        EXPECT(step != NULL && !step->data.intent_step.derived_who_from_single_participant);
        EXPECT(step != NULL && step->data.intent_step.who_count == 0);

        semantic_result_destroy(result);
        ast_destroy(program);
        parser_destroy(parser);
        lexer_destroy(lexer);
    }

    TEST("intent step derives who from on-call receiver");
    {
        const char *source =
            "subject Player {\n"
            "    var hp: Int;\n"
            "    action Guard(self) -> Void within Arena authorized by self {\n"
            "        return;\n"
            "    }\n"
            "}\n"
            "zone Arena {\n"
            "    subject slot hero: Player\n"
            "    subject slot rival: Player\n"
            "    authority hero\n"
            "}\n"
            "intent Patrol(arena: Arena, hero: Player, rival: Player) {\n"
            "    step Guard {\n"
            "        where: Arena;\n"
            "        using: arena;\n"
            "        on: hero.Guard();\n"
            "        expect: true;\n"
            "    }\n"
            "}\n";
        Lexer *lexer = lexer_create(source);
        Parser *parser = parser_create(lexer);
        ASTNode *program = parser_parse_program(parser);
        SemanticResult *result = semantic_analyze(program);
        ASTNode *intent = NULL;
        ASTNode *step = NULL;

        if (program != NULL && program->type == AST_PROGRAM) {
            for (size_t i = 0; i < program->data.program.count; i++) {
                ASTNode *stmt = program->data.program.statements[i];
                if (stmt != NULL && stmt->type == AST_INTENT_DECL) {
                    intent = stmt;
                    break;
                }
            }
        }
        if (intent != NULL && intent->data.intent_decl.step_count > 0)
            step = intent->data.intent_decl.steps[0];

        EXPECT(!parser_has_error(parser));
        EXPECT(result != NULL && result->error_count == 0);
        EXPECT(step != NULL && step->data.intent_step.derived_who_from_on_receiver);
        EXPECT(step != NULL && !step->data.intent_step.derived_who_from_single_participant);
        EXPECT(step != NULL && step->data.intent_step.who_count == 1);
        EXPECT(step != NULL && strcmp(step->data.intent_step.who_names[0], "hero") == 0);
        EXPECT(step != NULL && step->data.intent_step.inherited_authorized_by_from_action);
        EXPECT(step != NULL && step->data.intent_step.authorized_by_count == 1);
        EXPECT(step != NULL && strcmp(step->data.intent_step.authorized_by[0], "hero") == 0);

        semantic_result_destroy(result);
        ast_destroy(program);
        parser_destroy(parser);
        lexer_destroy(lexer);
    }

    TEST("intent step derives where and using from on-call action contract");
    {
        const char *source =
            "subject Player {\n"
            "    var hp: Int;\n"
            "    action Guard(self) -> Void within Arena authorized by self {\n"
            "        return;\n"
            "    }\n"
            "}\n"
            "zone Arena {\n"
            "    subject slot hero: Player\n"
            "    authority hero\n"
            "}\n"
            "intent Patrol(arena: Arena, hero: Player) {\n"
            "    step Verify {\n"
            "        on: hero.Guard();\n"
            "        expect: true;\n"
            "    }\n"
            "}\n";
        Lexer *lexer = lexer_create(source);
        Parser *parser = parser_create(lexer);
        ASTNode *program = parser_parse_program(parser);
        SemanticResult *result = semantic_analyze(program);
        ASTNode *intent = NULL;
        ASTNode *step = NULL;

        if (program != NULL && program->type == AST_PROGRAM) {
            for (size_t i = 0; i < program->data.program.count; i++) {
                ASTNode *stmt = program->data.program.statements[i];
                if (stmt != NULL && stmt->type == AST_INTENT_DECL) {
                    intent = stmt;
                    break;
                }
            }
        }
        if (intent != NULL && intent->data.intent_decl.step_count > 0)
            step = intent->data.intent_decl.steps[0];

        EXPECT(!parser_has_error(parser));
        EXPECT(result != NULL && result->error_count == 0);
        EXPECT(step != NULL && step->data.intent_step.derived_who_from_on_receiver);
        EXPECT(step != NULL && step->data.intent_step.inherited_where_from_action);
        EXPECT(step != NULL && step->data.intent_step.derived_using_from_where);
        EXPECT(result && result->intent_using_count == 1 &&
               result->intent_using_facts[0].kind == PGY_USING_DERIVED_WHERE &&
               !result->intent_using_facts[0].expression_id);
        EXPECT(step != NULL && step->data.intent_step.inherited_authorized_by_from_action);
        EXPECT(step != NULL && step->data.intent_step.where_type != NULL);
        EXPECT(step != NULL && step->data.intent_step.where_type->type == AST_TYPE);
        EXPECT(step != NULL && strcmp(step->data.intent_step.where_type->data.type.name,
                                      "Arena") == 0);
        EXPECT(step != NULL && step->data.intent_step.using_expr != NULL);
        EXPECT(step != NULL && step->data.intent_step.using_expr->type == AST_IDENTIFIER);
        EXPECT(step != NULL && strcmp(step->data.intent_step.using_expr->data.identifier.name,
                                      "arena") == 0);

        semantic_result_destroy(result);
        ast_destroy(program);
        parser_destroy(parser);
        lexer_destroy(lexer);
    }

    TEST("intent step inherits requires causes and self authority from on-call action");
    {
        const char *source =
            "ability Prepared {\n"
            "    func Ready() -> Bool;\n"
            "}\n"
            "subject Hero {\n"
            "    var hp: Int;\n"
            "    action Guard(self) -> Void\n"
            "        requires Prepared\n"
            "        within BattleZone\n"
            "        authorized by self\n"
            "        causes Guarded {\n"
            "        self.hp = self.hp + 1;\n"
            "    }\n"
            "}\n"
            "role HeroPrepared for Hero {\n"
            "    impl ability Prepared {\n"
            "        func Ready() -> Bool { return true; }\n"
            "    }\n"
            "}\n"
            "effect Guarded for bearer: Hero { }\n"
            "zone BattleZone {\n"
            "    subject slot hero: Hero\n"
            "    effect slot guarded: Guarded\n"
            "    authority hero requires Prepared\n"
            "}\n"
            "intent Patrol(battle: BattleZone, hero: Hero) {\n"
            "    step Verify {\n"
            "        on: hero.Guard();\n"
            "        expect: true;\n"
            "    }\n"
            "}\n";
        Lexer *lexer = lexer_create(source);
        Parser *parser = parser_create(lexer);
        ASTNode *program = parser_parse_program(parser);
        SemanticResult *result = semantic_analyze(program);
        ASTNode *intent = NULL;
        ASTNode *step = NULL;

        if (program != NULL && program->type == AST_PROGRAM) {
            for (size_t i = 0; i < program->data.program.count; i++) {
                ASTNode *stmt = program->data.program.statements[i];
                if (stmt != NULL && stmt->type == AST_INTENT_DECL) {
                    intent = stmt;
                    break;
                }
            }
        }
        if (intent != NULL && intent->data.intent_decl.step_count > 0)
            step = intent->data.intent_decl.steps[0];

        EXPECT(!parser_has_error(parser));
        EXPECT(result != NULL && result->error_count == 0);
        EXPECT(step != NULL && step->data.intent_step.derived_who_from_on_receiver);
        EXPECT(step != NULL && step->data.intent_step.inherited_where_from_action);
        EXPECT(step != NULL && step->data.intent_step.inherited_requires_from_action);
        EXPECT(step != NULL && step->data.intent_step.inherited_causes_from_action);
        EXPECT(step != NULL && step->data.intent_step.inherited_authorized_by_from_action);
        EXPECT(step != NULL
            && step->data.intent_step.required_ability_count == 1
            && step->data.intent_step.required_abilities[0] != NULL
            && step->data.intent_step.required_abilities[0]->type == AST_TYPE
            && strcmp(step->data.intent_step.required_abilities[0]->data.type.name,
                      "Prepared") == 0);
        EXPECT(step != NULL
            && step->data.intent_step.causes_effect != NULL
            && strcmp(step->data.intent_step.causes_effect, "Guarded") == 0);
        EXPECT(step != NULL
            && step->data.intent_step.authorized_by_count == 1
            && strcmp(step->data.intent_step.authorized_by[0], "hero") == 0);

        semantic_result_destroy(result);
        ast_destroy(program);
        parser_destroy(parser);
        lexer_destroy(lexer);
    }

    TEST("intent step maps action parameter authority from on-call argument");
    {
        const char *source =
            "subject Hero {\n"
            "    var hp: Int;\n"
            "    action Protect(self, healer: Healer) -> Void\n"
            "        within BattleZone\n"
            "        authorized by healer\n"
            "        causes Protected {\n"
            "        self.hp = self.hp + 1;\n"
            "    }\n"
            "}\n"
            "subject Healer { let level: Int; }\n"
            "effect Protected for bearer: Hero {\n"
            "    subject slot bearer: Hero\n"
            "}\n"
            "zone BattleZone {\n"
            "    subject slot hero: Hero\n"
            "    subject slot healer: Healer\n"
            "    effect slot protected: Protected\n"
            "    authority healer\n"
            "}\n"
            "intent Rescue(battle: BattleZone, hero: Hero, healer: Healer) {\n"
            "    step Verify {\n"
            "        on: hero.Protect(healer);\n"
            "        expect: true;\n"
            "    }\n"
            "}\n";
        Lexer *lexer = lexer_create(source);
        Parser *parser = parser_create(lexer);
        ASTNode *program = parser_parse_program(parser);
        SemanticResult *result = semantic_analyze(program);
        ASTNode *intent = NULL;
        ASTNode *step = NULL;

        if (program != NULL && program->type == AST_PROGRAM) {
            for (size_t i = 0; i < program->data.program.count; i++) {
                ASTNode *stmt = program->data.program.statements[i];
                if (stmt != NULL && stmt->type == AST_INTENT_DECL) {
                    intent = stmt;
                    break;
                }
            }
        }
        if (intent != NULL && intent->data.intent_decl.step_count > 0)
            step = intent->data.intent_decl.steps[0];

        EXPECT(!parser_has_error(parser));
        EXPECT(result != NULL && result->error_count == 0);
        EXPECT(step != NULL && step->data.intent_step.derived_who_from_on_receiver);
        EXPECT(step != NULL && step->data.intent_step.inherited_where_from_action);
        EXPECT(step != NULL && step->data.intent_step.inherited_causes_from_action);
        EXPECT(step != NULL && step->data.intent_step.inherited_authorized_by_from_action);
        EXPECT(step != NULL
            && step->data.intent_step.authorized_by_count == 1
            && strcmp(step->data.intent_step.authorized_by[0], "healer") == 0);

        semantic_result_destroy(result);
        ast_destroy(program);
        parser_destroy(parser);
        lexer_destroy(lexer);
    }

    TEST("intent step outcome binding preserves exact action and return type");
    {
        const char *source =
            "subject Worker {\n"
            "    let id: Int;\n"
            "    action Produce(self) -> Int within WorkZone authorized by self {\n"
            "        return self.id;\n"
            "    }\n"
            "}\n"
            "zone WorkZone {\n"
            "    subject slot worker: Worker\n"
            "    authority worker\n"
            "}\n"
            "func Accepted(value: Int) -> Bool { return value >= 0; }\n"
            "intent Work(work: WorkZone, worker: Worker) {\n"
            "    step Produce {\n"
            "        using: work;\n"
            "        on outcome: worker.Produce();\n"
            "        post: outcome >= 0;\n"
            "        compensate: Accepted(outcome);\n"
            "        expect: Accepted(outcome);\n"
            "    }\n"
            "}\n";
        Lexer *lexer = lexer_create(source);
        Parser *parser = parser_create(lexer);
        ASTNode *program = parser_parse_program(parser);
        SemanticResult *result = semantic_analyze(program);
        ASTNode *step = NULL;
        ASTNode *action = NULL;

        if (program != NULL && program->type == AST_PROGRAM) {
            for (size_t i = 0; i < program->data.program.count; i++) {
                ASTNode *stmt = program->data.program.statements[i];
                if (stmt != NULL && stmt->type == AST_INTENT_DECL
                    && stmt->data.intent_decl.step_count == 1) {
                    step = stmt->data.intent_decl.steps[0];
                }
                if (stmt != NULL && stmt->type == AST_CLASS_DECL
                    && stmt->data.class_decl.nominal_kind == NOMINAL_DECL_SUBJECT) {
                    for (size_t j = 0; j < stmt->data.class_decl.method_count; j++) {
                        ASTNode *method = stmt->data.class_decl.methods[j];
                        if (method != NULL && ast_func_is_action(method)
                            && method->data.func_decl.name != NULL
                            && strcmp(method->data.func_decl.name,
                                      "Produce") == 0) {
                            action = method;
                        }
                    }
                }
            }
        }

        EXPECT(!parser_has_error(parser));
        EXPECT(result != NULL && result->error_count == 0);
        EXPECT(step != NULL
            && ast_intent_step_outcome_binding_name(step) != NULL
            && strcmp(ast_intent_step_outcome_binding_name(step), "outcome") == 0);
        EXPECT(step != NULL
            && ast_intent_step_outcome_binding_type_name(step) != NULL
            && strcmp(ast_intent_step_outcome_binding_type_name(step), "Int") == 0);
        EXPECT(step != NULL && action != NULL
            && ast_intent_step_outcome_action_decl_syntax_id(step)
                == ast_node_stable_id(action));

        semantic_result_destroy(result);
        ast_destroy(program);
        parser_destroy(parser);
        lexer_destroy(lexer);
    }

    TEST("intent step rejects binding a Void action result");
    {
        const char *source =
            "subject Worker {\n"
            "    let id: Int;\n"
            "    action Produce(self) -> Void within WorkZone authorized by self {\n"
            "        return;\n"
            "    }\n"
            "}\n"
            "zone WorkZone {\n"
            "    subject slot worker: Worker\n"
            "    authority worker\n"
            "}\n"
            "intent Work(work: WorkZone, worker: Worker) {\n"
            "    step Produce {\n"
            "        using: work;\n"
            "        on outcome: worker.Produce();\n"
            "        expect: true;\n"
            "    }\n"
            "}\n";
        Lexer *lexer = lexer_create(source);
        Parser *parser = parser_create(lexer);
        ASTNode *program = parser_parse_program(parser);
        SemanticResult *result = semantic_analyze(program);

        EXPECT(!parser_has_error(parser));
        EXPECT(result != NULL && result->error_count > 0);
        EXPECT(ctx_has_diagnostic_substring_from_result(
            result, "cannot bind Void action result"));

        semantic_result_destroy(result);
        ast_destroy(program);
        parser_destroy(parser);
        lexer_destroy(lexer);
    }

    TEST("intent outcome binding is unavailable in pre guard and later steps");
    {
        const char *source =
            "subject Worker {\n"
            "    let id: Int;\n"
            "    action Produce(self) -> Int within WorkZone authorized by self {\n"
            "        return self.id;\n"
            "    }\n"
            "}\n"
            "zone WorkZone {\n"
            "    subject slot worker: Worker\n"
            "    authority worker\n"
            "}\n"
            "intent Work(work: WorkZone, worker: Worker) {\n"
            "    step First {\n"
            "        using: work;\n"
            "        pre: outcome >= 0;\n"
            "        guard: outcome >= 0;\n"
            "        on outcome: worker.Produce();\n"
            "        expect: outcome >= 0;\n"
            "    }\n"
            "    step Second {\n"
            "        using: work;\n"
            "        on: worker.Produce();\n"
            "        expect: outcome >= 0;\n"
            "    }\n"
            "}\n";
        Lexer *lexer = lexer_create(source);
        Parser *parser = parser_create(lexer);
        ASTNode *program = parser_parse_program(parser);
        SemanticResult *result = semantic_analyze(program);

        EXPECT(!parser_has_error(parser));
        EXPECT(result != NULL && result->error_count >= 3);
        EXPECT(ctx_has_diagnostic_substring_from_result(result, "outcome"));

        semantic_result_destroy(result);
        ast_destroy(program);
        parser_destroy(parser);
        lexer_destroy(lexer);
    }

    TEST("intent invariant cannot read its current action outcome");
    {
        const char *source =
            "subject Worker { let id: Int; "
            "action Produce(self) -> Int within WorkZone authorized by self { return self.id; } }\n"
            "zone WorkZone { subject slot worker: Worker authority worker }\n"
            "intent Work(work: WorkZone, worker: Worker) {\n"
            " step First { using: work; on outcome: worker.Produce();\n"
            "  invariant: outcome >= 0; expect: outcome >= 0; } }\n";
        Lexer *lexer = lexer_create(source);
        Parser *parser = parser_create(lexer);
        ASTNode *program = parser_parse_program(parser);
        SemanticResult *result = semantic_analyze(program);
        EXPECT(!parser_has_error(parser));
        EXPECT(result != NULL && result->error_count > 0);
        EXPECT(ctx_has_diagnostic_substring_from_result(result,
            "Undefined symbol 'outcome'"));
        semantic_result_destroy(result);
        ast_destroy(program);
        parser_destroy(parser);
        lexer_destroy(lexer);
    }

    TEST("intent outcome binding requires exactly one on action");
    {
        const char *source =
            "subject Worker {\n"
            "    let id: Int;\n"
            "    action Produce(self) -> Int within WorkZone authorized by self {\n"
            "        return self.id;\n"
            "    }\n"
            "}\n"
            "zone WorkZone {\n"
            "    subject slot worker: Worker\n"
            "    authority worker\n"
            "}\n"
            "intent Work(work: WorkZone, worker: Worker) {\n"
            "    step Produce {\n"
            "        using: work;\n"
            "        on outcome: worker.Produce();\n"
            "        on: worker.Produce();\n"
            "        expect: true;\n"
            "    }\n"
            "}\n";
        Lexer *lexer = lexer_create(source);
        Parser *parser = parser_create(lexer);
        ASTNode *program = parser_parse_program(parser);
        SemanticResult *result = semantic_analyze(program);

        EXPECT(!parser_has_error(parser));
        EXPECT(result != NULL && result->error_count > 0);
        EXPECT(ctx_has_diagnostic_substring_from_result(
            result, "requires exactly one on-call"));

        semantic_result_destroy(result);
        ast_destroy(program);
        parser_destroy(parser);
        lexer_destroy(lexer);
    }

    TEST("intent outcome binding names are unique across rollback lifetime");
    {
        const char *source =
            "subject Worker {\n"
            "    let id: Int;\n"
            "    action Produce(self) -> Int within WorkZone authorized by self {\n"
            "        return self.id;\n"
            "    }\n"
            "}\n"
            "zone WorkZone {\n"
            "    subject slot worker: Worker\n"
            "    authority worker\n"
            "}\n"
            "intent Work(work: WorkZone, worker: Worker) {\n"
            "    step First {\n"
            "        using: work;\n"
            "        on outcome: worker.Produce();\n"
            "        expect: outcome >= 0;\n"
            "    }\n"
            "    step Second {\n"
            "        using: work;\n"
            "        on outcome: worker.Produce();\n"
            "        expect: outcome >= 0;\n"
            "    }\n"
            "}\n";
        Lexer *lexer = lexer_create(source);
        Parser *parser = parser_create(lexer);
        ASTNode *program = parser_parse_program(parser);
        SemanticResult *result = semantic_analyze(program);

        EXPECT(!parser_has_error(parser));
        EXPECT(result != NULL && result->error_count > 0);
        EXPECT(ctx_has_diagnostic_substring_from_result(
            result, "already used by an earlier step"));

        semantic_result_destroy(result);
        ast_destroy(program);
        parser_destroy(parser);
        lexer_destroy(lexer);
    }
