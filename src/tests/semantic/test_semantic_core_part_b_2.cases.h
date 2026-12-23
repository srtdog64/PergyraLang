static void
test_arrays_and_enums(void)
{
    printf("\n[arrays_enums]\n");

    TEST("array literal infers Array<Int>");
    {
        SemanticContext *ctx = semantic_context_create();
        ASTNode *arr = calloc(1, sizeof(ASTNode));
        arr->type = AST_ARRAY_LITERAL;
        arr->line = 1;
        arr->data.array_literal.count = 3;
        arr->data.array_literal.elements = calloc(3, sizeof(ASTNode *));
        arr->data.array_literal.elements[0] = make_number(1, 1);
        arr->data.array_literal.elements[1] = make_number(2, 1);
        arr->data.array_literal.elements[2] = make_number(3, 1);

        Type *t = type_check_expression(arr, ctx);
        EXPECT(!ctx->has_error && t != NULL
               && strcmp(t->name, "Array<Int>") == 0);
        semantic_context_destroy(ctx);
        ast_destroy(arr);
    }

    TEST("mixed array literal elements ->error");
    {
        SemanticContext *ctx = semantic_context_create();
        ASTNode *arr = calloc(1, sizeof(ASTNode));
        arr->type = AST_ARRAY_LITERAL;
        arr->line = 1;
        arr->data.array_literal.count = 2;
        arr->data.array_literal.elements = calloc(2, sizeof(ASTNode *));
        arr->data.array_literal.elements[0] = make_number(1, 1);
        arr->data.array_literal.elements[1] = make_string("oops", 1);

        type_check_expression(arr, ctx);
        EXPECT(ctx->has_error);
        semantic_context_destroy(ctx);
        ast_destroy(arr);
    }

    TEST("empty array literal carries unresolved element type");
    {
        SemanticContext *ctx = semantic_context_create();
        ASTNode *arr = calloc(1, sizeof(ASTNode));
        arr->type = AST_ARRAY_LITERAL;
        arr->line = 1;
        arr->data.array_literal.count = 0;
        arr->data.array_literal.elements = NULL;

        Type *t = type_check_expression(arr, ctx);
        EXPECT(!ctx->has_error && type_is_constructed_named(t, "Array")
               && t->data.constructed.arg_count == 1
               && t->data.constructed.args[0] == TYPE_UNKNOWN);
        semantic_context_destroy(ctx);
        ast_destroy(arr);
    }

    TEST("empty array let without annotation reports inference diagnostic");
    {
        SemanticContext *ctx = semantic_context_create();
        ASTNode *arr = calloc(1, sizeof(ASTNode));
        arr->type = AST_ARRAY_LITERAL;
        arr->line = 1;
        arr->data.array_literal.count = 0;
        arr->data.array_literal.elements = NULL;

        ASTNode *decl = ast_create_let_declaration("values");
        decl->data.let_decl.initializer = arr;
        type_check_let_decl(decl, ctx);
        EXPECT(ctx->has_error
               && ctx_has_diagnostic_substring(ctx,
                   "Cannot infer Array<T> from an empty array literal"));
        semantic_context_destroy(ctx);
        ast_destroy(decl);
    }

    TEST("empty array let with annotation is concrete");
    {
        SemanticContext *ctx = semantic_context_create();
        ASTNode *arr = calloc(1, sizeof(ASTNode));
        arr->type = AST_ARRAY_LITERAL;
        arr->line = 1;
        arr->data.array_literal.count = 0;
        arr->data.array_literal.elements = NULL;

        ASTNode *decl = ast_create_let_declaration("values");
        decl->data.let_decl.type = make_generic_type("Array", "String");
        decl->data.let_decl.initializer = arr;
        type_check_let_decl(decl, ctx);
        Symbol *sym = scope_lookup(ctx->scope, "values");
        EXPECT(!ctx->has_error && sym != NULL && sym->type != NULL
               && strcmp(sym->type->name, "Array<String>") == 0);
        semantic_context_destroy(ctx);
        ast_destroy(decl);
    }

    TEST("empty set let without annotation reports inference diagnostic");
    {
        SemanticContext *ctx = semantic_context_create();
        ASTNode *set = calloc(1, sizeof(ASTNode));
        set->type = AST_SET_LITERAL;
        set->line = 1;
        set->data.set_literal.count = 0;
        set->data.set_literal.elements = NULL;

        ASTNode *decl = ast_create_let_declaration("values");
        decl->data.let_decl.initializer = set;
        type_check_let_decl(decl, ctx);
        EXPECT(ctx->has_error
               && ctx_has_diagnostic_substring(ctx,
                   "Cannot infer Set<T> from an empty set literal"));
        semantic_context_destroy(ctx);
        ast_destroy(decl);
    }

    TEST("empty set let with annotation is concrete");
    {
        SemanticContext *ctx = semantic_context_create();
        ASTNode *set = calloc(1, sizeof(ASTNode));
        set->type = AST_SET_LITERAL;
        set->line = 1;
        set->data.set_literal.count = 0;
        set->data.set_literal.elements = NULL;

        ASTNode *decl = ast_create_let_declaration("values");
        decl->data.let_decl.type = make_generic_type("Set", "String");
        decl->data.let_decl.initializer = set;
        type_check_let_decl(decl, ctx);
        Symbol *sym = scope_lookup(ctx->scope, "values");
        EXPECT(!ctx->has_error && sym != NULL && sym->type != NULL
               && strcmp(sym->type->name, "Set<String>") == 0);
        semantic_context_destroy(ctx);
        ast_destroy(decl);
    }

    TEST("enum variants are visible as enum-typed identifiers");
    {
        SemanticContext *ctx = semantic_context_create();
        ASTNode *enum_decl = calloc(1, sizeof(ASTNode));
        enum_decl->type = AST_ENUM_DECL;
        enum_decl->line = 1;
        enum_decl->data.enum_decl.name = pergyra_strdup("Color");
        enum_decl->data.enum_decl.variant_count = 2;
        enum_decl->data.enum_decl.variants = calloc(2, sizeof(char *));
        enum_decl->data.enum_decl.variants[0] = pergyra_strdup("Red");
        enum_decl->data.enum_decl.variants[1] = pergyra_strdup("Blue");
        ASTNode *stmts[1] = { enum_decl };
        ASTNode *prog = make_program(stmts, 1);

        type_check_program(prog, ctx);
        Type *t = type_check_expression(make_identifier("Red", 2), ctx);
        EXPECT(!ctx->has_error && t != NULL && strcmp(t->name, "Color") == 0);
        semantic_context_destroy(ctx);
        ast_destroy(prog);
    }
}

static void
test_stdlib_and_io(void)
{
    printf("\n[stdlib_io]\n");

    {
        const char *labels[] = {
            "callable formal shadows stdlib spelling",
            "local callable shadows stdlib spelling",
            "non-callable local cannot fall back to stdlib spelling"
        };
        const char *sources[] = {
            "func Apply(StringLength: func(Int) -> Int) -> Int {"
            "    return StringLength(4);"
            "}",
            "func Main() -> Void {"
            "    let StringLength = (value: Int) => value + 1;"
            "    Log(StringLength(4));"
            "}",
            "func Main() -> Void {"
            "    let StringLength: Int = 7;"
            "    Log(StringLength(\"abc\"));"
            "}"
        };
        for (size_t i = 0; i < 3; i++) {
            Lexer *lexer = lexer_create(sources[i]);
            Parser *parser = parser_create(lexer);
            ASTNode *program = parser_parse_program(parser);
            SemanticResult *result = semantic_analyze(program);
            TEST(labels[i]);
            EXPECT(!parser_has_error(parser) && result != NULL
                && (i < 2 ? result->error_count == 0
                    : result->error_count > 0
                        && ctx_has_diagnostic_substring_from_result(
                            result, "function calls require a callable declaration")));
            semantic_result_destroy(result);
            ast_destroy(program);
            parser_destroy(parser);
            lexer_destroy(lexer);
        }
    }

    TEST("StringContains returns Bool with valid args");
    {
        SemanticContext *ctx = semantic_context_create();
        ASTNode *args[2] = { make_string("hello", 1), make_string("ell", 1) };
        Type *t = type_check_expression(make_call("StringContains", args, 2, 1), ctx);
        EXPECT(!ctx->has_error && type_equals(t, TYPE_BOOL));
        semantic_context_destroy(ctx);
    }

    TEST("StringIndexOf returns Int with valid args");
    {
        SemanticContext *ctx = semantic_context_create();
        ASTNode *args[2] = { make_string("hello", 1), make_string("ell", 1) };
        Type *t = type_check_expression(make_call("StringIndexOf", args, 2, 1), ctx);
        EXPECT(!ctx->has_error && type_equals(t, TYPE_INT));
        semantic_context_destroy(ctx);
    }

    TEST("ArrayLength requires Array<T>");
    {
        SemanticContext *ctx = semantic_context_create();
        ASTNode *args[1] = { make_number(42, 1) };
        type_check_expression(make_call("ArrayLength", args, 1, 1), ctx);
        EXPECT(ctx->has_error);
        semantic_context_destroy(ctx);
    }

    TEST("ReadFile requires String path");
    {
        SemanticContext *ctx = semantic_context_create();
        ASTNode *args[1] = { make_number(1, 1) };
        type_check_expression(make_call("ReadFile", args, 1, 1), ctx);
        EXPECT(ctx->has_error);
        semantic_context_destroy(ctx);
    }

    TEST("FileExists returns Bool for String path");
    {
        SemanticContext *ctx = semantic_context_create();
        ASTNode *args[1] = { make_string("input.txt", 1) };
        Type *t = type_check_expression(make_call("FileExists", args, 1, 1), ctx);
        EXPECT(!ctx->has_error && type_equals(t, TYPE_BOOL));
        semantic_context_destroy(ctx);
    }

    TEST("WriteFile accepts String path and data");
    {
        SemanticContext *ctx = semantic_context_create();
        ASTNode *args[2] = { make_string("out.txt", 1), make_string("data", 1) };
        Type *t = type_check_expression(make_call("WriteFile", args, 2, 1), ctx);
        EXPECT(!ctx->has_error && type_equals(t, TYPE_VOID));
        semantic_context_destroy(ctx);
    }

    TEST("ClaimDeviceSlot carries unresolved DeviceSlot<T> without annotation");
    {
        SemanticContext *ctx = semantic_context_create();
        Type *t = type_check_expression(make_call("ClaimDeviceSlot", NULL, 0, 1), ctx);
        EXPECT(!ctx->has_error
            && t != NULL
            && t->kind == TYPE_KIND_CONSTRUCTED
            && t->data.constructed.constructor == TYPE_DEVICE_SLOT
            && t->data.constructed.arg_count == 1
            && t->data.constructed.args[0] == TYPE_UNKNOWN);
        semantic_context_destroy(ctx);
    }

    TEST("ClaimDeviceSlot let without annotation reports inference diagnostic");
    {
        SemanticContext *ctx = semantic_context_create();
        ASTNode *decl = ast_create_let_declaration("device");
        decl->data.let_decl.initializer =
            make_call("ClaimDeviceSlot", NULL, 0, 1);
        type_check_let_decl(decl, ctx);
        EXPECT(ctx->has_error
               && ctx_has_diagnostic_substring(ctx,
                   "Cannot infer DeviceSlot<T> from ClaimDeviceSlot"));
        semantic_context_destroy(ctx);
        ast_destroy(decl);
    }

    TEST("ClaimDeviceSlot let with annotation is concrete");
    {
        SemanticContext *ctx = semantic_context_create();
        ASTNode *decl = ast_create_let_declaration("device");
        decl->data.let_decl.type = make_generic_type("DeviceSlot", "Long");
        decl->data.let_decl.initializer =
            make_call("ClaimDeviceSlot", NULL, 0, 1);
        type_check_let_decl(decl, ctx);
        Symbol *sym = scope_lookup(ctx->scope, "device");
        EXPECT(!ctx->has_error && sym != NULL && sym->type != NULL
               && strcmp(sym->type->name, "DeviceSlot<Long>") == 0);
        semantic_context_destroy(ctx);
        ast_destroy(decl);
    }

    TEST("DeviceRead returns inner type");
    {
        SemanticContext *ctx = semantic_context_create();
        scope_enter(&ctx->scope, SCOPE_GLOBAL);

        Type *args[1] = { TYPE_INT };
        Type *device_type = type_create_constructed(TYPE_DEVICE_SLOT, args, 1);
        scope_declare(ctx->scope,
            symbol_create_variable("dev", device_type, 1, 1));

        ASTNode *call_args[1] = { make_identifier("dev", 1) };
        Type *t = type_check_expression(make_call("DeviceRead", call_args, 1, 1), ctx);
        EXPECT(!ctx->has_error && type_equals(t, TYPE_INT));
        semantic_context_destroy(ctx);
    }

    TEST("SubmitDeviceRead returns RemoteFuture<Int>");
    {
        SemanticContext *ctx = semantic_context_create();
        scope_enter(&ctx->scope, SCOPE_GLOBAL);

        Type *args[1] = { TYPE_INT };
        Type *device_type = type_create_constructed(TYPE_DEVICE_SLOT, args, 1);
        scope_declare(ctx->scope,
            symbol_create_variable("dev", device_type, 1, 1));

        ASTNode *call_args[1] = { make_identifier("dev", 1) };
        Type *t = type_check_expression(make_call("SubmitDeviceRead", call_args, 1, 1), ctx);
        EXPECT(!ctx->has_error
            && t != NULL
            && t->kind == TYPE_KIND_CONSTRUCTED
            && t->data.constructed.constructor == TYPE_REMOTE_FUTURE
            && t->data.constructed.arg_count == 1
            && type_equals(t->data.constructed.args[0], TYPE_INT));
        semantic_context_destroy(ctx);
    }

    TEST("slot sugar let declaration registers Slot symbol");
    {
        SemanticContext *ctx = semantic_context_create();
        ASTNode *decl = ast_create_let_declaration("s");
        decl->data.let_decl.type = make_generic_type("Slot", "Int");
        decl->data.let_decl.initializer = make_number(42, 1);
        type_check_let_decl(decl, ctx);
        Symbol *sym = scope_lookup(ctx->scope, "s");
        EXPECT(!ctx->has_error && sym != NULL && sym->kind == SYMBOL_SLOT);
        semantic_context_destroy(ctx);
        ast_destroy(decl);
    }

    TEST("slot handle alias in let declaration is rejected");
    {
        SemanticContext *ctx = semantic_context_create();
        Symbol *slot_sym = symbol_create_slot(
            "s", type_create_slot(TYPE_INT, false), false, NULL, 1, 1);
        scope_declare(ctx->scope, slot_sym);
        scope_register_slot(ctx->scope, slot_sym);

        ASTNode *decl = ast_create_let_declaration("t");
        decl->data.let_decl.type = make_generic_type("Slot", "Int");
        decl->data.let_decl.initializer = make_identifier("s", 2);
        type_check_let_decl(decl, ctx);

        EXPECT(ctx->has_error);
        semantic_context_destroy(ctx);
        ast_destroy(decl);
    }

    TEST("secure slot handle alias in let declaration is rejected");
    {
        SemanticContext *ctx = semantic_context_create();
        Symbol *slot_sym = symbol_create_slot(
            "ss", type_create_slot(TYPE_INT, true), true, "tok", 1, 1);
        scope_declare(ctx->scope, slot_sym);
        scope_register_slot(ctx->scope, slot_sym);

        ASTNode *decl = ast_create_let_declaration("copy");
        decl->data.let_decl.type = make_generic_type("SecureSlot", "Int");
        decl->data.let_decl.initializer = make_identifier("ss", 2);
        type_check_let_decl(decl, ctx);

        EXPECT(ctx->has_error);
        semantic_context_destroy(ctx);
        ast_destroy(decl);
    }

    TEST("slot sugar assignment from inner value remains valid");
    {
        SemanticContext *ctx = semantic_context_create();
        Symbol *slot_sym = symbol_create_slot(
            "s", type_create_slot(TYPE_INT, false), false, NULL, 1, 1);
        scope_declare(ctx->scope, slot_sym);
        scope_register_slot(ctx->scope, slot_sym);

        ASTNode *assign = ast_create_assignment(make_identifier("s", 2), make_number(7, 2));
        Type *t = type_check_expression(assign, ctx);

        EXPECT(!ctx->has_error && t != NULL && t->kind == TYPE_KIND_SLOT);
        semantic_context_destroy(ctx);
        ast_destroy(assign);
    }

    TEST("slot sugar binary expression auto-reads inner value");
    {
        SemanticContext *ctx = semantic_context_create();
        Symbol *slot_sym = symbol_create_slot(
            "s", type_create_slot(TYPE_INT, false), false, NULL, 1, 1);
        scope_declare(ctx->scope, slot_sym);
        scope_register_slot(ctx->scope, slot_sym);

        ASTNode *expr = ast_create_binary(make_identifier("s", 2),
            (Token){ .type = TOKEN_PLUS }, make_number(1, 2));
        Type *t = type_check_expression(expr, ctx);

        EXPECT(!ctx->has_error && t != NULL && type_equals(t, TYPE_INT));
        semantic_context_destroy(ctx);
        ast_destroy(expr);
    }

    TEST("slot handle assignment from another slot is rejected");
    {
        SemanticContext *ctx = semantic_context_create();
        Symbol *slot_a = symbol_create_slot(
            "a", type_create_slot(TYPE_INT, false), false, NULL, 1, 1);
        Symbol *slot_b = symbol_create_slot(
            "b", type_create_slot(TYPE_INT, false), false, NULL, 1, 1);
        scope_declare(ctx->scope, slot_a);
        scope_register_slot(ctx->scope, slot_a);
        scope_declare(ctx->scope, slot_b);
        scope_register_slot(ctx->scope, slot_b);

        ASTNode *assign = ast_create_assignment(make_identifier("a", 2), make_identifier("b", 2));
        type_check_expression(assign, ctx);

        EXPECT(ctx->has_error
            && ctx_has_diagnostic_substring(ctx, "cannot be copied or rebound with '='"));
        semantic_context_destroy(ctx);
        ast_destroy(assign);
    }

    TEST("try operator accepts Option operand and unwraps inner type");
    {
        const char *source =
            "func Find(x: Int) -> Option<Int> {\n"
            "    if x > 0 {\n"
            "        return Some(x);\n"
            "    }\n"
            "    return None;\n"
            "}\n"
            "func Use(x: Int) -> Option<Int> {\n"
            "    let v: Int = Find(x)?;\n"
            "    return Some(v + 1);\n"
            "}\n";
        Lexer *lexer = lexer_create(source);
        Parser *parser = parser_create(lexer);
        ASTNode *program = parser_parse_program(parser);
        SemanticResult *result = semantic_analyze(program);

        EXPECT(!parser_has_error(parser));
        EXPECT(result != NULL && result->error_count == 0);

        semantic_result_destroy(result);
        ast_destroy(program);
        parser_destroy(parser);
        lexer_destroy(lexer);
    }

    TEST("try operator on non-Result non-Option operand is rejected");
    {
        const char *source =
            "func Use() -> Option<Int> {\n"
            "    let v: Int = 5?;\n"
            "    return Some(v);\n"
            "}\n";
        Lexer *lexer = lexer_create(source);
        Parser *parser = parser_create(lexer);
        ASTNode *program = parser_parse_program(parser);
        SemanticResult *result = semantic_analyze(program);

        EXPECT(!parser_has_error(parser));
        EXPECT(result != NULL && result->error_count > 0);
        EXPECT(ctx_has_diagnostic_substring_from_result(result,
            "'?' operator requires Result<T>, Result<T, E>, or Option<T>"));

        semantic_result_destroy(result);
        ast_destroy(program);
        parser_destroy(parser);
        lexer_destroy(lexer);
    }

    /* `?` returns the operand's error unchanged; native LLVM ran this
     * program and native C failed in the C compiler. */
    TEST("try operator error type must be the function's error type");
    {
        const char *source =
            "enum FaultA { Low }\n"
            "enum FaultB { Bad }\n"
            "func Check(n: Int) -> Result<Int, FaultA> {\n"
            "    if n < 0 { return Err(Low); }\n"
            "    return Ok(n);\n"
            "}\n"
            "func Wrap(n: Int) -> Result<Int, FaultB> {\n"
            "    let v: Int = Check(n)?;\n"
            "    return Ok(v + 1);\n"
            "}\n";
        Lexer *lexer = lexer_create(source);
        Parser *parser = parser_create(lexer);
        ASTNode *program = parser_parse_program(parser);
        SemanticResult *result = semantic_analyze(program);
        const Diagnostic *diag = NULL;

        for (size_t i = 0; result != NULL && i < result->diagnostic_count; i++) {
            if (result->diagnostics[i] != NULL
                && result->diagnostics[i]->message != NULL
                && strstr(result->diagnostics[i]->message,
                    "'?' cannot propagate error type 'FaultA' out of a function returning 'Result<Int, FaultB>'") != NULL)
                diag = result->diagnostics[i];
        }
        EXPECT(!parser_has_error(parser));
        EXPECT(result != NULL && result->error_count == 1);
        EXPECT(diag != NULL && diag->line == 8 && diag->col == 18
            && diag->code != NULL
            && strcmp(diag->code, PGY_CODE_SEM_TYPE_MISMATCH) == 0);

        semantic_result_destroy(result);
        ast_destroy(program);
        parser_destroy(parser);
        lexer_destroy(lexer);
    }

    TEST("try operator Result<T> error is String, not a declared enum");
    {
        const char *source =
            "enum Fault { Low }\n"
            "func Check(n: Int) -> Result<Int, Fault> {\n"
            "    if n < 0 { return Err(Low); }\n"
            "    return Ok(n);\n"
            "}\n"
            "func Wrap(n: Int) -> Result<Int> {\n"
            "    let v: Int = Check(n)?;\n"
            "    return Ok(v + 1);\n"
            "}\n";
        Lexer *lexer = lexer_create(source);
        Parser *parser = parser_create(lexer);
        ASTNode *program = parser_parse_program(parser);
        SemanticResult *result = semantic_analyze(program);

        EXPECT(!parser_has_error(parser));
        EXPECT(result != NULL && result->error_count == 1
            && ctx_has_diagnostic_code_from_result(result,
                PGY_CODE_SEM_TYPE_MISMATCH)
            && ctx_has_diagnostic_substring_from_result(result,
                "'?' cannot propagate error type 'Fault' out of a function returning 'Result<Int>'"));

        semantic_result_destroy(result);
        ast_destroy(program);
        parser_destroy(parser);
        lexer_destroy(lexer);
    }

    /* The payload may change across `?`; an Int function keeps its panic. */
    TEST("try operator accepts the same error type with another payload");
    {
        const char *source =
            "enum Fault { Low }\n"
            "func Check(n: Int) -> Result<Int, Fault> {\n"
            "    if n < 0 { return Err(Low); }\n"
            "    return Ok(n);\n"
            "}\n"
            "func Name(n: Int) -> Result<String, Fault> {\n"
            "    let v: Int = Check(n)?;\n"
            "    return Ok(\"ok\");\n"
            "}\n"
            "func Parse(n: Int) -> Result<Int> {\n"
            "    if n < 0 { return Err(\"negative\"); }\n"
            "    return Ok(n);\n"
            "}\n"
            "func Flag(n: Int) -> Result<Bool> {\n"
            "    let v: Int = Parse(n)?;\n"
            "    return Ok(v == 2);\n"
            "}\n"
            "func Plain(n: Int) -> Int {\n"
            "    let v: Int = Check(n)?;\n"
            "    return v + 1;\n"
            "}\n";
        Lexer *lexer = lexer_create(source);
        Parser *parser = parser_create(lexer);
        ASTNode *program = parser_parse_program(parser);
        SemanticResult *result = semantic_analyze(program);

        EXPECT(!parser_has_error(parser));
        EXPECT(result != NULL && result->error_count == 0);

        semantic_result_destroy(result);
        ast_destroy(program);
        parser_destroy(parser);
        lexer_destroy(lexer);
    }

    /* A `?` statement ran on neither backend, and an operand of a larger
     * expression ran on native LLVM only. */
    TEST("try operator is the whole initializer of a let outside a defer");
    {
        static const struct {
            const char *body;
            const char *message;
        } cases[] = {
            { "    Find(x)?;\n    return Some(1);\n",
              "'?' must be the whole initializer of a let" },
            { "    return Some(Find(x)? + 1);\n",
              "'?' must be the whole initializer of a let" },
            { "    let v: Int = Find(x)? + 1;\n    return Some(v);\n",
              "'?' must be the whole initializer of a let" },
            { "    var v: Int = 0;\n    v = Find(x)?;\n    return Some(v);\n",
              "'?' must be the whole initializer of a let" },
            { "    defer { let v: Int = Find(x)?; Log(v); }\n    return Some(1);\n",
              "'?' cannot leave a function from its defer" },
        };
        for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
            char source[512];
            snprintf(source, sizeof(source),
                "func Find(x: Int) -> Option<Int> { return Some(x); }\n"
                "func Use(x: Int) -> Option<Int> {\n%s}\n", cases[i].body);
            Lexer *lexer = lexer_create(source);
            Parser *parser = parser_create(lexer);
            ASTNode *program = parser_parse_program(parser);
            SemanticResult *result = semantic_analyze(program);

            EXPECT(!parser_has_error(parser));
            EXPECT(result != NULL && result->error_count == 1
                && ctx_has_diagnostic_code_from_result(result,
                    PGY_CODE_SEM_TRY_PLACEMENT_INVALID)
                && ctx_has_diagnostic_substring_from_result(result,
                    cases[i].message));

            semantic_result_destroy(result);
            ast_destroy(program);
            parser_destroy(parser);
            lexer_destroy(lexer);
        }
    }
}
