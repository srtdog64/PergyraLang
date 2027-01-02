/* An assigned `Ok`, `Err`, `Some` or `None` takes its type from the place it
 * is assigned to, as an initializer takes it from the declared type. */
static void
test_assigned_tag_takes_the_type_of_its_place(void)
{
#define ASSIGNED(type, value) \
    "struct Row { public name: String; }" \
    "struct Held { public last: " type "; }" \
    "func Put(inout held: Held, n: Int) -> Void { held.last = " value "; }" \
    "func Main() -> Void { var v: " type " = " value "; v = " value "; }"
    static const struct {
        const char *name;
        const char *source;
        const char *diagnostic; /* NULL: accepted */
    } cases[] = {
        {"assigned Ok of a record takes the type of its place",
         ASSIGNED("Result<Row, String>", "Ok(Row(\"a\"))"), NULL},
        {"assigned Err takes the type of its place",
         ASSIGNED("Result<Row, String>", "Err(\"a\")"), NULL},
        {"assigned Some of None takes the type of its place",
         ASSIGNED("Option<Option<Row>>", "Some(None())"), NULL},
        {"assigned Ok with a payload of another type is refused",
         "struct Row { public name: String; }"
         "func Main() -> Void { var v: Result<Row, String> = Err(\"a\"); v = Ok(5); }",
         "cannot assign 'Int' to 'Row'"},
        {"assigned Err with a payload of another type is refused",
         "struct Row { public name: String; }"
         "func Main() -> Void { var v: Result<Row, String> = Err(\"a\"); v = Err(5); }",
         "cannot assign 'Int' to 'String'"},
        {"Ok assigned to a field of another type is refused",
         "struct Held { public last: Result<Int, String>; }"
         "func Put(inout held: Held) -> Void { held.last = Ok(\"a\"); }",
         "cannot assign 'String' to 'Int'"},
    };
#undef ASSIGNED

    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        TEST(cases[i].name);
        Lexer *lexer = lexer_create(cases[i].source);
        Parser *parser = parser_create(lexer);
        ASTNode *program = parser_parse_program(parser);
        SemanticResult *result = semantic_analyze(program);

        EXPECT(!parser_has_error(parser) && result != NULL
            && (cases[i].diagnostic == NULL
                ? result->error_count == 0
                : ctx_has_diagnostic_substring_from_result(result,
                    cases[i].diagnostic)));
        semantic_result_destroy(result);
        ast_destroy(program);
        parser_destroy(parser);
        lexer_destroy(lexer);
    }
}
