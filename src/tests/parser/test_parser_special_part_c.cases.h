
static int
run_reserved_object_literal_diagnostic_test(void)
{
    const char *code =
        "func Main() -> Void {\n"
        "    let value = { hp: 10 };\n"
        "}\n";
    int failed = 0;
    Lexer *lexer = lexer_create(code);
    Parser *parser = lexer != NULL ? parser_create(lexer) : NULL;
    ASTNode *ast = parser != NULL ? parser_parse_program(parser) : NULL;
    const char *error = parser != NULL ? parser_get_error(parser) : NULL;

    printf("\n=== Test: Map Literal Parses ===\n");

    /* Bare `{ key: value }` is now implemented and builds an AST_MAP_LITERAL
     * node, so the parser must accept it. */
    if (parser == NULL || parser_has_error(parser) || ast == NULL) {
        printf("[FAIL] expected map literal to parse, got: %s\n",
            error != NULL ? error : "<none>");
        failed = 1;
    }

    ast_destroy(ast);
    parser_destroy(parser);
    lexer_destroy(lexer);
    return failed;
}

static int
run_reserved_object_initializer_diagnostic_test(void)
{
    const char *code =
        "func Main() -> Void {\n"
        "    let value = Player { hp: 10 };\n"
        "}\n";
    int failed = 0;
    Lexer *lexer = lexer_create(code);
    Parser *parser = lexer != NULL ? parser_create(lexer) : NULL;
    ASTNode *ast = parser != NULL ? parser_parse_program(parser) : NULL;
    const char *error = parser != NULL ? parser_get_error(parser) : NULL;

    printf("\n=== Test: Object Initializer Parses ===\n");

    /* Object initializer `Type { field: value }` is now implemented and
     * lowers to a named-argument constructor call, so it must parse cleanly. */
    if (parser == NULL || parser_has_error(parser) || ast == NULL) {
        printf("[FAIL] expected object initializer to parse, got: %s\n",
            error != NULL ? error : "<none>");
        failed = 1;
    }

    ast_destroy(ast);
    parser_destroy(parser);
    lexer_destroy(lexer);
    return failed;
}

static int
run_reserved_scoped_unsafe_diagnostic_test(void)
{
    const char *code =
        "func Main() -> Void {\n"
        "    unsafe(raw) {\n"
        "        Log(1);\n"
        "    }\n"
        "}\n";
    int failed = 0;
    Lexer *lexer = lexer_create(code);
    Parser *parser = lexer != NULL ? parser_create(lexer) : NULL;
    ASTNode *ast = parser != NULL ? parser_parse_program(parser) : NULL;
    const char *error = parser != NULL ? parser_get_error(parser) : NULL;

    printf("\n=== Test: Scoped Unsafe Parses ===\n");

    /* `unsafe(capability) { ... }` is now implemented and builds an
     * AST_UNSAFE_BLOCK node carrying the capability label. */
    if (parser == NULL || parser_has_error(parser) || ast == NULL) {
        printf("[FAIL] expected scoped unsafe block to parse, got: %s\n",
            error != NULL ? error : "<none>");
        failed = 1;
    }

    ast_destroy(ast);
    parser_destroy(parser);
    lexer_destroy(lexer);
    return failed;
}

static int
run_reserved_labeled_unsafe_diagnostic_test(void)
{
    const char *code =
        "func Main() -> Void {\n"
        "    unsafe raw {\n"
        "        Log(1);\n"
        "    }\n"
        "}\n";
    int failed = 0;
    Lexer *lexer = lexer_create(code);
    Parser *parser = lexer != NULL ? parser_create(lexer) : NULL;
    ASTNode *ast = parser != NULL ? parser_parse_program(parser) : NULL;
    const char *error = parser != NULL ? parser_get_error(parser) : NULL;

    printf("\n=== Test: Labeled Unsafe Parses ===\n");

    /* `unsafe capability { ... }` is now implemented and builds an
     * AST_UNSAFE_BLOCK node carrying the capability label. */
    if (parser == NULL || parser_has_error(parser) || ast == NULL) {
        printf("[FAIL] expected labeled unsafe block to parse, got: %s\n",
            error != NULL ? error : "<none>");
        failed = 1;
    }

    ast_destroy(ast);
    parser_destroy(parser);
    lexer_destroy(lexer);
    return failed;
}

static int
run_reserved_role_slot_union_diagnostic_test(void)
{
    const char *code =
        "party FlexibleTeam {\n"
        "    role slot support: Healing | Buffing\n"
        "}\n";
    int failed = 0;
    Lexer *lexer = lexer_create(code);
    Parser *parser = lexer != NULL ? parser_create(lexer) : NULL;
    ASTNode *ast = parser != NULL ? parser_parse_program(parser) : NULL;
    const char *error = parser != NULL ? parser_get_error(parser) : NULL;

    printf("\n=== Test: Reserved Role Slot Union Diagnostic ===\n");

    if (parser == NULL || !parser_has_error(parser)
        || error == NULL
        || strstr(error, "Role slot ability union '|' is reserved") == NULL
        || strstr(error, "bind-time ambiguity diagnostics") == NULL) {
        printf("[FAIL] expected role slot union diagnostic, got: %s\n",
            error != NULL ? error : "<none>");
        failed = 1;
    }

    ast_destroy(ast);
    parser_destroy(parser);
    lexer_destroy(lexer);
    return failed;
}

static int
run_reserved_role_slot_boolean_and_diagnostic_test(void)
{
    const char *code =
        "party DungeonTeam {\n"
        "    role slot tank: Damageable && Guardable\n"
        "}\n";
    int failed = 0;
    Lexer *lexer = lexer_create(code);
    Parser *parser = lexer != NULL ? parser_create(lexer) : NULL;
    ASTNode *ast = parser != NULL ? parser_parse_program(parser) : NULL;
    const char *error = parser != NULL ? parser_get_error(parser) : NULL;

    printf("\n=== Test: Role Slot Boolean And Diagnostic ===\n");

    if (parser == NULL || !parser_has_error(parser)
        || error == NULL
        || strstr(error, "uses '&', not '&&'") == NULL
        || strstr(error, "boolean expression operator") == NULL) {
        printf("[FAIL] expected role slot boolean-and diagnostic, got: %s\n",
            error != NULL ? error : "<none>");
        failed = 1;
    }

    ast_destroy(ast);
    parser_destroy(parser);
    lexer_destroy(lexer);
    return failed;
}

static int
run_reserved_container_role_slot_intersection_diagnostic_test(void)
{
    const char *code =
        "party CityDistrict {\n"
        "    role slot citizens: Array<Living & Economic>\n"
        "}\n";
    int failed = 0;
    Lexer *lexer = lexer_create(code);
    Parser *parser = lexer != NULL ? parser_create(lexer) : NULL;
    ASTNode *ast = parser != NULL ? parser_parse_program(parser) : NULL;
    const char *error = parser != NULL ? parser_get_error(parser) : NULL;

    printf("\n=== Test: Reserved Container Role Slot Intersection Diagnostic ===\n");

    if (parser == NULL || !parser_has_error(parser)
        || error == NULL
        || strstr(error, "Container-internal ability intersections") == NULL
        || strstr(error, "element provenance") == NULL) {
        printf("[FAIL] expected container role-slot diagnostic, got: %s\n",
            error != NULL ? error : "<none>");
        failed = 1;
    }

    ast_destroy(ast);
    parser_destroy(parser);
    lexer_destroy(lexer);
    return failed;
}

/* Witness for the diagnostic-truncation class: parser_error must render the
 * whole message, not a fixed-buffer prefix of it. The old sink clipped the
 * format expansion at 384 bytes and the assembled text at 512, so a parse
 * error naming a long identifier lost its tail -- and the output said
 * nothing about it. A silently lossy diagnostic is a lie about what the
 * compiler saw, so the check is on the FULL text: the long name survives
 * intact, and the Code/Reason/Fix/location suffix still follows it. */
static int
run_parser_error_no_silent_truncation_test(void)
{
    const size_t long_name_len = 4000;
    char *long_name;
    Lexer *lexer;
    Parser *parser;
    const char *rendered;
    int failed = 0;

    printf("\n=== Test: Parser Error Has No Silent Truncation ===\n");

    long_name = malloc(long_name_len + 1);
    if (long_name == NULL) {
        printf("[FAIL] Could not allocate the long identifier\n");
        return 1;
    }
    memset(long_name, 'A', long_name_len);
    long_name[long_name_len] = '\0';

    lexer = lexer_create("func Main() -> Void {}\n");
    parser = lexer != NULL ? parser_create(lexer) : NULL;
    if (parser == NULL) {
        printf("[FAIL] Could not create parser\n");
        free(long_name);
        lexer_destroy(lexer);
        return 1;
    }

    parser_error(parser, "Unexpected token '%s'", long_name);
    rendered = parser_get_error(parser);

    if (!parser_has_error(parser)) {
        printf("[FAIL] parser_error did not raise has_error\n");
        failed++;
    }
    if (strstr(rendered, long_name) == NULL) {
        printf("[FAIL] Long identifier was truncated out of the diagnostic"
               " (rendered %zu bytes)\n", strlen(rendered));
        failed++;
    }
    if (strstr(rendered, "\nCode: " PGY_CODE_PARSE_SYNTAX) == NULL) {
        printf("[FAIL] Diagnostic lost its Code: routing prefix\n");
        failed++;
    }
    if (strstr(rendered, "\nFix: " PGY_FIX_CHECK_SYNTAX) == NULL) {
        printf("[FAIL] Diagnostic lost its Fix: hint\n");
        failed++;
    }
    if (strstr(rendered, " at line ") == NULL) {
        printf("[FAIL] Diagnostic lost its source location suffix\n");
        failed++;
    }
    if (failed == 0)
        printf("[PASS] %zu-byte diagnostic survived whole\n", strlen(rendered));

    free(long_name);
    parser_destroy(parser);
    lexer_destroy(lexer);
    return failed;
}

/* Witness for the sinks that still cannot own a heap string (the LLVM ctx
 * error buffer, the intent contract summary, the C-backend reason text):
 * they may clip, but they must announce the clip. A clipped diagnostic that
 * reads as whole is worse than a short one, because the reader has no way to
 * know they are debugging a fragment. */
static int
run_fixed_sink_announces_clipping_test(void)
{
    char sink[64];
    char fits[64];
    int failed = 0;
    int needed;

    printf("\n=== Test: Fixed Diagnostic Sink Announces Clipping ===\n");

    needed = snprintf(sink, sizeof(sink), "%s",
                      "0123456789012345678901234567890123456789"
                      "0123456789012345678901234567890123456789");
    pergyra_str_mark_clipped(sink, sizeof(sink), needed);
    if (strstr(sink, "bytes clipped") == NULL) {
        printf("[FAIL] Clipped sink did not announce the loss: '%s'\n", sink);
        failed++;
    }
    if (strlen(sink) >= sizeof(sink)) {
        printf("[FAIL] Clip marker overran the sink\n");
        failed++;
    }

    needed = snprintf(fits, sizeof(fits), "%s", "short message");
    pergyra_str_mark_clipped(fits, sizeof(fits), needed);
    if (strcmp(fits, "short message") != 0) {
        printf("[FAIL] Marker fired on text that fit: '%s'\n", fits);
        failed++;
    }

    if (failed == 0)
        printf("[PASS] Clip is announced, and untouched when text fits\n");
    return failed;
}

static int
run_typed_intent_tobject_transition_parse_test(void)
{
    const char *code =
        "subject Actor {}\n"
        "intent Workflow(actor: Actor) -> WorkflowOutcome {\n"
        "    step A {\n"
        "        on outcome_a: actor.ForwardA();\n"
        "        success: ACommitted(receipt_a);\n"
        "        failure: ARejected(problem_a);\n"
        "    }\n"
        "    step B after A {\n"
        "        on outcome_b: actor.ForwardB(receipt_a);\n"
        "        success: BCommitted(receipt_b);\n"
        "        failure: BRejected(problem_b);\n"
        "    }\n"
        "    success B: WorkflowCommitted(receipt_b);\n"
        "    failure A: WorkflowFailedA(problem_a);\n"
        "    failure B: WorkflowFailedB(problem_b);\n"
        "}\n";
    Lexer *lexer = lexer_create(code);
    Parser *parser = NULL;
    ASTNode *program = NULL;
    ASTNode *intent = NULL;
    ASTNode **steps = NULL;
    int failed = 0;

    printf("\n=== Test: Typed Intent TObject Transition Parse ===\n");
    if (lexer == NULL)
        return 1;
    parser = parser_create(lexer);
    if (parser == NULL) {
        lexer_destroy(lexer);
        return 1;
    }
    program = parser_parse_program(parser);
    if (program != NULL && ast_program_statement_count(program) == 2)
        intent = ast_program_statement(program, 1);
    if (intent != NULL)
        steps = ast_intent_decl_steps(intent, NULL);

    if (parser_has_error(parser) || intent == NULL
        || !ast_intent_decl_has_typed_result(intent)
        || ast_intent_decl_return_type(intent) == NULL
        || strcmp(ast_type_name(ast_intent_decl_return_type(intent)),
                  "WorkflowOutcome") != 0
        || ast_intent_decl_step_count(intent) != 2
        || steps == NULL
        || ast_intent_step_predecessor_name(steps[0]) != NULL
        || ast_intent_step_predecessor_name(steps[1]) == NULL
        || strcmp(ast_intent_step_predecessor_name(steps[1]), "A") != 0
        || ast_intent_step_success_variant_name(steps[0]) == NULL
        || strcmp(ast_intent_step_success_variant_name(steps[0]),
                  "ACommitted") != 0
        || ast_intent_step_success_payload_name(steps[0]) == NULL
        || strcmp(ast_intent_step_success_payload_name(steps[0]),
                  "receipt_a") != 0
        || ast_intent_step_failure_variant_name(steps[1]) == NULL
        || strcmp(ast_intent_step_failure_variant_name(steps[1]),
                  "BRejected") != 0
        || ast_intent_step_failure_payload_name(steps[1]) == NULL
        || strcmp(ast_intent_step_failure_payload_name(steps[1]),
                  "problem_b") != 0
        || ast_intent_decl_success_terminal_step(intent) == NULL
        || strcmp(ast_intent_decl_success_terminal_step(intent), "B") != 0
        || ast_intent_decl_success_terminal_expr(intent) == NULL
        || ast_intent_decl_failure_terminal_count(intent) != 2
        || ast_intent_decl_failure_terminal_step(intent, 0) == NULL
        || strcmp(ast_intent_decl_failure_terminal_step(intent, 0), "A") != 0
        || ast_intent_decl_failure_terminal_step(intent, 1) == NULL
        || strcmp(ast_intent_decl_failure_terminal_step(intent, 1), "B") != 0
        || !ast_print_contains(intent, "IntentReturns: WorkflowOutcome")
        || !ast_print_contains(intent, "IntentStep: B after A")
        || !ast_print_contains(intent,
            "IntentTerminalFailure: B => WorkflowFailedB(problem_b)")) {
        printf("[FAIL] Typed intent transition AST facts drifted: %s\n",
            parser_get_error(parser) != NULL
                ? parser_get_error(parser) : "<no parser diagnostic>");
        failed = 1;
    }

    ast_destroy(program);
    parser_destroy(parser);
    lexer_destroy(lexer);
    return failed;
}

static int
run_parser_reentry_cleanup_test(void)
{
    const char *valid_code =
        "struct Vec2 {\n"
        "    x: Int;\n"
        "    y: Int;\n"
        "}\n"
        "func Main() -> Vec2 {\n"
        "    return Vec2(1, 2);\n"
        "}\n";
    const char *invalid_code =
        "func Main( -> Void {\n"
        "    return;\n"
        "}\n";
    int failed = 0;

    printf("\n=== Test: Parser Reentry Cleanup ===\n");

    for (int i = 0; i < 64; i++) {
        Lexer *lexer = lexer_create(valid_code);
        Parser *parser = NULL;
        ASTNode *ast = NULL;

        if (lexer == NULL) {
            printf("[FAIL] Failed to create lexer for valid reentry iteration %d\n", i);
            return 1;
        }

        parser = parser_create(lexer);
        if (parser == NULL) {
            printf("[FAIL] Failed to create parser for valid reentry iteration %d\n", i);
            lexer_destroy(lexer);
            return 1;
        }

        ast = parser_parse_program(parser);
        if (parser_has_error(parser) || ast == NULL || ast->type != AST_PROGRAM) {
            printf("[FAIL] Valid parser reentry iteration %d failed\n", i);
            failed = 1;
        }

        ast_destroy(ast);
        parser_destroy(parser);
        lexer_destroy(lexer);

        if (failed)
            return failed;
    }

    for (int i = 0; i < 64; i++) {
        Lexer *lexer = lexer_create(invalid_code);
        Parser *parser = NULL;
        ASTNode *ast = NULL;

        if (lexer == NULL) {
            printf("[FAIL] Failed to create lexer for invalid reentry iteration %d\n", i);
            return 1;
        }

        parser = parser_create(lexer);
        if (parser == NULL) {
            printf("[FAIL] Failed to create parser for invalid reentry iteration %d\n", i);
            lexer_destroy(lexer);
            return 1;
        }

        ast = parser_parse_program(parser);
        if (!parser_has_error(parser) || parser_get_error(parser) == NULL) {
            printf("[FAIL] Invalid parser reentry iteration %d unexpectedly succeeded\n", i);
            failed = 1;
        }

        ast_destroy(ast);
        parser_destroy(parser);
        lexer_destroy(lexer);

        if (failed)
            return failed;
    }

    printf("Parser success/error cleanup stays stable across repeated same-process runs!\n");
    return 0;
}

/* PP-070: an empty `case` arm is refused at its own `case`, because arms do
 * not fall through; and a `return` carries its position, so a diagnostic
 * about it (an unreachable statement) names a line instead of 0:0. */
static int
run_match_arm_and_return_position_test(void)
{
    const char *empty_arm =
        "func Status(code: Int) -> String {\n"
        "    match code {\n"
        "        case 401:\n"
        "        case 403: return \"auth\";\n"
        "        default: return \"other\";\n"
        "    }\n"
        "}\n";
    const char *returns =
        "func F() -> Int {\n"
        "    return 1;\n"
        "}\n";
    int failed = 0;
    Lexer *lexer = lexer_create(empty_arm);
    Parser *parser = lexer != NULL ? parser_create(lexer) : NULL;
    ASTNode *ast = parser != NULL ? parser_parse_program(parser) : NULL;
    const char *rendered;

    printf("\n=== Test: Match Arm And Return Positions ===\n");
    rendered = parser != NULL ? parser_get_error(parser) : NULL;
    if (parser == NULL || !parser_has_error(parser) || rendered == NULL
        || strstr(rendered, "match arms do not fall through") == NULL
        || strstr(rendered, "at line 3, column 9") == NULL) {
        printf("[FAIL] empty case arm was not refused at 3:9: %s\n",
               rendered != NULL ? rendered : "<no diagnostic>");
        failed++;
    }
    ast_destroy(ast);
    parser_destroy(parser);
    lexer_destroy(lexer);

    lexer = lexer_create(returns);
    parser = lexer != NULL ? parser_create(lexer) : NULL;
    ast = parser != NULL ? parser_parse_program(parser) : NULL;
    if (ast == NULL || parser_has_error(parser)
        || ast->type != AST_PROGRAM || ast->data.program.count < 1) {
        printf("[FAIL] return program did not parse\n");
        failed++;
    } else {
        ASTNode *body = ast->data.program.statements[0]->data.func_decl.body;
        ASTNode *ret = body != NULL && ast_block_statement_count(body) > 0
            ? ast_block_statement(body, 0) : NULL;
        if (ret == NULL || ret->type != AST_RETURN
            || ret->line != 2 || ret->column != 5) {
            printf("[FAIL] return statement lost its 2:5 position (%u:%u)\n",
                   ret != NULL ? ret->line : 0U,
                   ret != NULL ? ret->column : 0U);
            failed++;
        }
    }
    if (failed == 0)
        printf("[PASS] empty arm refused at its case; return keeps 2:5\n");
    ast_destroy(ast);
    parser_destroy(parser);
    lexer_destroy(lexer);
    return failed;
}

/* `var` is the only mutable-binding spelling; `let mut` is retired and must fail
 * with the replacement named, and `var` cannot destructure. */
static int
binding_surface_parse_error(const char *code, const char *needle)
{
    Lexer *lexer = lexer_create(code);
    Parser *parser = lexer != NULL ? parser_create(lexer) : NULL;
    ASTNode *ast = parser != NULL ? parser_parse_program(parser) : NULL;
    const char *error = parser != NULL ? parser_get_error(parser) : NULL;
    int failed = 0;

    if (parser == NULL || !parser_has_error(parser) || error == NULL
        || strstr(error, needle) == NULL) {
        printf("[FAIL] expected a parse error containing '%s', got: %s\n",
            needle, error != NULL ? error : "<none>");
        failed = 1;
    }
    ast_destroy(ast);
    parser_destroy(parser);
    lexer_destroy(lexer);
    return failed;
}

static int
run_binding_mutability_surface_test(void)
{
    const char *accepted =
        "subject Counter {\n"
        "    var count: Int;\n"
        "    let mut other: Int;\n"
        "}\n"
        "func Main() -> Void {\n"
        "    var total: Int = 0;\n"
        "    let fixed: Int = 1;\n"
        "    total = total + fixed;\n"
        "    let mut alias: Int = 0;\n"
        "    let mut: Int = 1;\n"
        "}\n";
    int failed = 0;
    Lexer *lexer = lexer_create(accepted);
    Parser *parser = lexer != NULL ? parser_create(lexer) : NULL;
    ASTNode *ast = parser != NULL ? parser_parse_program(parser) : NULL;

    printf("\n=== Test: Binding Mutability Surface ===\n");

    if (parser == NULL || parser_has_error(parser) || ast == NULL) {
        printf("[FAIL] expected var bindings and fields to parse, got: %s\n",
            parser != NULL && parser_get_error(parser) != NULL
                ? parser_get_error(parser) : "<none>");
        failed = 1;
    } else {
        ASTNode *main_func = ast_program_statement(ast, 1);
        ASTNode *body = main_func != NULL ? ast_func_body(main_func) : NULL;
        ASTNode *var_decl = body != NULL ? ast_block_statement(body, 0) : NULL;
        ASTNode *let_decl = body != NULL ? ast_block_statement(body, 1) : NULL;
        if (var_decl == NULL || !ast_let_is_mutable(var_decl)) {
            printf("[FAIL] `var total` must be a mutable binding\n");
            failed = 1;
        }
        if (let_decl == NULL || ast_let_is_mutable(let_decl)) {
            printf("[FAIL] `let fixed` must not be a mutable binding\n");
            failed = 1;
        }
        ASTNode *alias = ast_block_statement(body, 3);
        ASTNode *contextual = ast_block_statement(body, 4);
        ClassField *field = ast_program_statement(ast, 0)->data.class_decl.fields[1];
        if (!ast_let_is_mutable(alias) || ast_let_is_mutable(contextual)
            || strcmp(ast_let_name(contextual), "mut") != 0
            || field == NULL || !field->is_mutable) {
            printf("[FAIL] alias and contextual mut must preserve declaration modes\n");
            failed = 1;
        }
    }
    ast_destroy(ast);
    parser_destroy(parser);
    lexer_destroy(lexer);

    failed |= binding_surface_parse_error(
        "func Main() -> Void {\n    var (a, b) = Pair(1, 2);\n}\n",
        "Destructuring is a `let` binding");
    if (!failed)
        printf("[PASS] var and let mut bind mutably; mutable destructuring is refused\n");
    return failed;
}

/* Ownership landing identities are an exact rewrite receipt: every requested
 * node is wrapped once, while a missing or duplicate identity changes none of
 * the source tree. */
static int
run_stable_identity_builtin_wrap_receipt_test(void)
{
    int failed = 0;
    ASTNode *program = ast_create_program();
    ASTNode *first = ast_create_string("\"first\"");
    ASTNode *second = ast_create_string("\"second\"");

    printf("\n=== Test: Stable Identity Builtin Wrap Receipt ===\n");
    if (program == NULL || first == NULL || second == NULL) {
        ast_destroy(program);
        ast_destroy(first);
        ast_destroy(second);
        printf("[FAIL] could not construct identity receipt probe\n");
        return 1;
    }
    ast_add_statement(program, first);
    ast_add_statement(program, second);
    if (!ast_assign_stable_ids(program)) {
        printf("[FAIL] could not assign stable identities\n");
        ast_destroy(program);
        return 1;
    }

    uint32_t first_id = ast_node_stable_id(first);
    uint32_t second_id = ast_node_stable_id(second);
    uint32_t missing_ids[2] = { first_id, ast_stable_id_ceiling(program) + 1 };
    if (ast_wrap_nodes_in_builtin_call(program, missing_ids, 2, "Clone") ||
        first->type != AST_STRING || second->type != AST_STRING ||
        ast_node_stable_id(first) != first_id || ast_node_stable_id(second) != second_id) {
        printf("[FAIL] a missing identity partially rewrote the tree\n");
        failed = 1;
    }

    uint32_t duplicate_ids[2] = { first_id, first_id };
    if (ast_wrap_nodes_in_builtin_call(program, duplicate_ids, 2, "Clone") ||
        first->type != AST_STRING || second->type != AST_STRING ||
        ast_node_stable_id(first) != first_id || ast_node_stable_id(second) != second_id) {
        printf("[FAIL] duplicate landing identities were admitted\n");
        failed = 1;
    }

    /* Equal totals do not prove an exact receipt: two nodes with first_id
     * must not stand in for one first_id node and one second_id node. */
    second->stable_id = first_id;
    uint32_t exact_ids[2] = { first_id, second_id };
    if (ast_wrap_nodes_in_builtin_call(program, exact_ids, 2, "Clone") ||
        first->type != AST_STRING || second->type != AST_STRING ||
        ast_node_stable_id(first) != first_id ||
        ast_node_stable_id(second) != first_id) {
        printf("[FAIL] duplicate tree identity masked a missing receipt identity\n");
        failed = 1;
    }
    second->stable_id = second_id;

    if (!ast_wrap_nodes_in_builtin_call(program, exact_ids, 2, "Clone") ||
        first->type != AST_CALL || second->type != AST_CALL ||
        !ast_call_compiler_builtin(first) || !ast_call_compiler_builtin(second) ||
        ast_call_arg_count(first) != 1 || ast_call_arg_count(second) != 1 ||
        ast_call_argument(first, 0) == NULL || ast_call_argument(second, 0) == NULL ||
        ast_call_argument(first, 0)->type != AST_STRING ||
        ast_call_argument(second, 0)->type != AST_STRING ||
        ast_node_stable_id(ast_call_argument(first, 0)) != first_id ||
        ast_node_stable_id(ast_call_argument(second, 0)) != second_id) {
        printf("[FAIL] exact landing identities were not wrapped once\n");
        failed = 1;
    }
    if (!failed)
        printf("[PASS] missing and duplicate IDs fail closed; exact IDs wrap once\n");
    ast_destroy(program);
    return failed;
}

/* `body` starts with `var name = Clone(variable)`, before the statement the
 * source wrote. */
static bool
part_copy_starts_body(const ASTNode *body, const char *name, const char *variable)
{
    ASTNode *let = body != NULL && ast_block_statement_count(body) == 2
        ? ast_block_statement(body, 0) : NULL;
    ASTNode *call = let != NULL && let->type == AST_LET_DECL
        ? ast_let_initializer(let) : NULL;
    ASTNode *read = call != NULL && call->type == AST_CALL && ast_call_compiler_builtin(call)
        && ast_call_arg_count(call) == 1 ? ast_call_argument(call, 0) : NULL;
    return read != NULL && strcmp(ast_let_name(let), name) == 0
        && read->type == AST_IDENTIFIER && variable != NULL
        && strcmp(ast_identifier_name(read), variable) == 0;
}

/* A loop variable and a name a match case binds are no expressions: the copy
 * of one starts the body under the source's name. */
static int
run_bound_part_copy_rewrite_test(void)
{
    const char *code =
        "func Main() -> Void {\n"
        "    for unit in units { Log(unit); }\n"
        "    match held {\n"
        "        case Some(unit) if Ready(unit): Log(unit);\n"
        "        case None: Log(0);\n"
        "    }\n"
        "}\n";
    int failed = 0;
    Lexer *lexer = lexer_create(code);
    Parser *parser = lexer != NULL ? parser_create(lexer) : NULL;
    ASTNode *ast = parser != NULL ? parser_parse_program(parser) : NULL;

    printf("\n=== Test: Bound Part Copy Rewrite ===\n");
    ASTNode *body = ast != NULL && !parser_has_error(parser)
        ? ast_func_body(ast_program_statement(ast, 0)) : NULL;
    ASTNode *loop = body != NULL ? ast_block_statement(body, 0) : NULL;
    ASTNode *match = body != NULL ? ast_block_statement(body, 1) : NULL;
    ASTNode *some = match != NULL ? ast_match_case_at(match, 0) : NULL;
    ASTNode *bound = some != NULL ? ast_call_argument(ast_match_case_pattern_at(some, 0), 0) : NULL;
    if (bound == NULL || loop->type != AST_FOR_LOOP || !ast_assign_stable_ids(ast)) {
        printf("[FAIL] could not build the loop and the match\n");
        failed = 1;
    } else {
        uint32_t ids[2] = {ast_node_stable_id(loop), ast_node_stable_id(bound)};
        bool wrapped = ast_wrap_nodes_in_builtin_call(ast, ids, 2, "Clone");
        ASTNode *guard = ast_match_case_guard(some);
        if (!wrapped || strcmp(ast_for_variable(loop), "unit") == 0 ||
            !part_copy_starts_body(ast_for_body(loop), "unit", ast_for_variable(loop))) {
            printf("[FAIL] the loop body does not start with a copy of its variable\n");
            failed = 1;
        }
        if (!wrapped || strcmp(ast_identifier_name(bound), "unit") == 0 ||
            !part_copy_starts_body(ast_match_case_body(some), "unit", ast_identifier_name(bound)) ||
            strcmp(ast_identifier_name(ast_call_argument(guard, 0)), ast_identifier_name(bound)) != 0) {
            printf("[FAIL] the case body does not start with a copy, or the guard lost its name\n");
            failed = 1;
        }
    }
    if (!failed)
        printf("[PASS] a loop variable and a match payload are copied where they are bound\n");
    ast_destroy(ast);
    parser_destroy(parser);
    lexer_destroy(lexer);
    return failed;
}
