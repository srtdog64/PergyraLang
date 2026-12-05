/*
 * Copyright (c) 2025 Pergyra Language Project
 * Parser implementation with generic-first design
 */

#include "parser_internal.h"
#include "ast_constructors_internal.h"
#include "../semantic/diag_codes.h"
#include "../common/string_compat.h"
#include <stdint.h>

/*
 * Recursive-descent depth guard. The grammar recurses on nested types
 * (Wrap<Wrap<...>>), parenthesized expressions, and nested blocks; without a
 * bound a deeply nested input overflows the native call stack (SIGSEGV).
 * The chokepoint functions (parse_type, parser_parse_expression,
 * parser_parse_block, parser_parse_statement) call parser_enter_recursion
 * on entry and parser_leave_recursion on exit through thin wrappers.
 * Statement dispatch is guarded because statement-in-statement nesting
 * (an else-if tail) otherwise bypasses the other three chokepoints.
 */
void
parser_set_recovered_error_output(Parser *parser, bool enabled)
{
    if (parser != NULL)
        parser->emit_recovered_errors = enabled;
}

bool
parser_enter_recursion(Parser *parser)
{
    if (parser == NULL)
        return false;
    if (parser->recursion_depth >= PARSER_MAX_RECURSION_DEPTH) {
        parser_error(parser,
            "Expression, type, statement, or block nesting is too deep "
            "(limit is 400); refactor the deeply nested construct");
        return false;
    }
    parser->recursion_depth++;
    return true;
}

void
parser_leave_recursion(Parser *parser)
{
    if (parser != NULL && parser->recursion_depth > 0)
        parser->recursion_depth--;
}

// 파서 생성
Parser* parser_create(Lexer* lexer) {
    Parser* parser = calloc(1, sizeof(Parser));
    if (!parser) return NULL;

    ast_reset_node_budget();

    parser->lexer = lexer;
    parser->has_error = false;
    parser->emit_recovered_errors = true;
    parser->error_msg = NULL;
    parser->scope_depth = 0;
    parser->in_parallel_block = false;
    parser->in_with_statement = false;
    parser->in_extern_block = false;
    parser->next_decl_exported = false;
    parser->last_func_decl_async = false;
    parser->pending_doc_comment = NULL;
    parser->source_path = NULL;
    parser->decl_hint_names = NULL;
    parser->decl_hint_types = NULL;
    parser->decl_hint_nominal_kinds = NULL;
    parser->decl_hint_count = 0;
    parser->decl_hint_capacity = 0;

    // 첫 번째 토큰 읽기
    parser->current_token = lexer_next_token(lexer);
    parser->token_stream = parser->current_token.stream;
    if (parser->token_stream.source_fingerprint == 0)
        parser_error(parser, "parser received an unanchored token stream");

    return parser;
}

// 파서 소멸
void parser_destroy(Parser* parser) {
    if (parser) {
        free(parser->error_msg);
        ast_destroy_structured_comment(parser->pending_doc_comment);
        if (parser->decl_hint_names != NULL) {
            for (size_t i = 0; i < parser->decl_hint_count; i++)
                free(parser->decl_hint_names[i]);
        }
        free(parser->decl_hint_names);
        free(parser->decl_hint_types);
        free(parser->decl_hint_nominal_kinds);
        free(parser);
    }
}

// 토큰 진행
Token parser_advance(Parser* parser) {
    parser->previous_token = parser->current_token;
    parser->current_token = lexer_next_token(parser->lexer);
    parser->consumed_tokens++;
    if (!lexer_token_stream_handle_equal(parser->token_stream,
                                         parser->current_token.stream)) {
        parser_error(parser, "parser token stream anchor changed during parse");
    }
    return parser->previous_token;
}

// 다음 토큰 미리보기 (non-destructive lookahead)
Token parser_peek_next(Parser* parser) {
    /* Save the full lexer state: lookahead must not publish errors. */
    Lexer saved_lexer = *parser->lexer;

    Token next = lexer_next_token(parser->lexer);

    /* Restore lexer state */
    *parser->lexer = saved_lexer;

    return next;
}

// 토큰 타입 확인
bool parser_check(Parser* parser, PgyTokenType type) {
    return parser->current_token.type == type;
}

// 토큰 매칭 및 진행
bool parser_match(Parser* parser, PgyTokenType type) {
    if (!parser_check(parser, type)) return false;
    parser_advance(parser);
    return true;
}

// 토큰 소비 (필수)
Token parser_consume(Parser* parser, PgyTokenType type, const char* message) {
    if (parser_check(parser, type)) {
        return parser_advance(parser);
    }

    parser_error(parser, message);
    return parser->current_token;
}

/* Consume a statement terminator. A ';' always terminates; otherwise, in the
 * newline-terminated style a statement may end where the next token begins on a
 * later line or closes the block / ends input. Only when none of those hold is
 * the missing ';' a real error. This avoids same-line ambiguity (no automatic
 * insertion mid-line) while accepting the common newline-separated form. */
void parser_consume_statement_terminator(Parser* parser, const char* message) {
    if (parser_match(parser, TOKEN_SEMICOLON))
        return;
    if (parser_is_at_end(parser)
        || parser_check(parser, TOKEN_RBRACE)
        || parser->current_token.line > parser->previous_token.line)
        return;
    parser_consume(parser, TOKEN_SEMICOLON, message);
}

/*
 * Error reporting and recovery (docs/189 C10). has_error is sticky and
 * only says the file failed. panic_mode says the CURRENT statement failed:
 * statement loops synchronize, and declaration parsers stop, on panic_mode
 * alone, so a valid statement or declaration after a recovered error parses
 * normally instead of being skipped. Reporting is not first-error-only:
 *
 * - panic_mode suppresses the cascade INSIDE the failing statement
 *   (set here, cleared when parser_synchronize reaches a boundary), so
 *   one defect prints one diagnostic;
 * - the FIRST error lands in parser->error_msg (rendered text) and in
 *   parser->first_error (typed code and token position), which the module
 *   loader and LSP read as data;
 * - errors found in later statements after recovery print immediately to
 *   stderr in the same rendered format, capped at
 *   PARSER_MAX_REPORTED_ERRORS so hostile input cannot spam.
 */
#define PARSER_MAX_REPORTED_ERRORS 20

static void parser_verror_at(Parser *parser, const Token *at,
                             const char *format, va_list args)
{
    char *message;
    char *rendered;
    bool first;
    bool lexical;

    if (parser->panic_mode)
        return;

    /* The statement fails and its enclosing loop recovers at the next
     * statement boundary (parser_synchronize) whether or not the report is
     * past the cap; only the report is suppressed there. */
    first = !parser->has_error;
    lexical = at->type == TOKEN_ERROR;
    parser->has_error = true;
    parser->panic_mode = true;
    if (first) {
        parser->first_error.kind = lexical ? PARSER_FAILURE_LEXICAL
                                           : PARSER_FAILURE_SYNTAX;
        parser->first_error.code = lexical ? PGY_CODE_LEX_INVALID_TOKEN
                                           : PGY_CODE_PARSE_SYNTAX;
        parser->first_error.cause_ir = lexical ? PGY_CAUSE_LEX_INVALID_TOKEN
                                               : PGY_CAUSE_PARSE_UNEXPECTED_TOKEN;
        parser->first_error.fix_source = lexical
            ? PGY_FIX_REMOVE_OR_ESCAPE_CHARACTER : PGY_FIX_CHECK_SYNTAX;
        parser->first_error.line = at->line;
        parser->first_error.column = at->column;
    }
    parser->error_consumed_tokens = parser->consumed_tokens;
    if (parser->error_count >= PARSER_MAX_REPORTED_ERRORS)
        return;
    parser->error_count++;

    /* Heap-exact throughout: the rendered text is what the user reads, so
     * no stage of it may be clipped without saying so. The byte layout
     * below is the same one the old fixed-buffer path produced. */
    message = pergyra_strdup_vprintf(format, args);

    if (lexical) {
        const char *lex_error = parser->lexer != NULL
            ? lexer_get_error(parser->lexer) : NULL;
        rendered = pergyra_strdup_printf(
            "%s at line %d, column %d",
            lex_error != NULL ? lex_error : "Lexer error",
            at->line, at->column);
    } else {
        rendered = pergyra_strdup_printf(
            "%s\nCode: %s\nReason: %s\nFix: %s at line %d, column %d",
            message != NULL ? message : "parse error",
            PGY_CODE_PARSE_SYNTAX,
            PGY_CAUSE_PARSE_UNEXPECTED_TOKEN,
            PGY_FIX_CHECK_SYNTAX,
            at->line, at->column);
    }
    free(message);

    if (first) {
        free(parser->error_msg);
        parser->error_msg = rendered;
    } else if (parser->emit_recovered_errors) {
        fprintf(stderr, "pgy: parse error: %s\n",
                rendered != NULL ? rendered : "parse error");
        free(rendered);
        if (parser->error_count == PARSER_MAX_REPORTED_ERRORS)
            fprintf(stderr,
                    "pgy: parse error: further parse errors suppressed "
                    "(limit %d)\n", PARSER_MAX_REPORTED_ERRORS);
    } else {
        free(rendered);
    }
}

void parser_error(Parser* parser, const char* format, ...) {
    va_list args;

    if (parser == NULL)
        return;
    va_start(args, format);
    parser_verror_at(parser, &parser->current_token, format, args);
    va_end(args);
}

/* Report at a token already consumed, for a defect that is known only after
 * the parser has read past that token (an empty match arm is known at the
 * next arm, but it belongs to its own `case`). */
void parser_error_at(Parser *parser, const Token *at, const char *format, ...) {
    va_list args;

    if (parser == NULL || at == NULL)
        return;
    va_start(args, format);
    parser_verror_at(parser, at, format, args);
    va_end(args);
}

bool parser_current_is_language_word(const Parser *parser, PgyLanguageWordId word) {
    return parser != NULL && parser->current_token.text != NULL
        && lexer_lookup_language_word(parser->current_token.text,
            strlen(parser->current_token.text)) == word;
}

// 에러 복구 - 다음 문장까지 건너뛰기
static void parser_synchronize_scan(Parser* parser) {
    /* The failed statement went on past the error to its own `;` or closing
     * brace: the current token already begins the next statement or closes
     * the block, and skipping it would desync the block structure. With no
     * token consumed since the error, advance as before so recovery always
     * makes progress. */
    if (parser->consumed_tokens > parser->error_consumed_tokens
        && (parser->previous_token.type == TOKEN_SEMICOLON
            || parser->previous_token.type == TOKEN_RBRACE))
        return;
    parser_advance(parser);

    while (!parser_is_at_end(parser)) {
        if (parser->previous_token.type == TOKEN_SEMICOLON) return;
        if (parser_check(parser, TOKEN_OBJECT)
            || parser_check(parser, TOKEN_VESSEL)
            || parser_check(parser, TOKEN_INTENT)
            || parser_check(parser, TOKEN_TOBJECT)
            || parser_check(parser, TOKEN_WORLD)
            || parser_check(parser, TOKEN_ROSTER)
            || parser_check(parser, TOKEN_RELATION)
            || parser_check(parser, TOKEN_EFFECT)
            || parser_check(parser, TOKEN_ZONE)
            || parser_check(parser, TOKEN_EVENT)) {
            return;
        }

        switch (parser->current_token.type) {
            case TOKEN_SUBJECT:
            case TOKEN_CLASS:
            case TOKEN_STRUCT:
            case TOKEN_OBJECT:
            case TOKEN_TOBJECT:
            case TOKEN_VESSEL:
            case TOKEN_INTENT:
            case TOKEN_WORLD:
            case TOKEN_ROSTER:
            case TOKEN_RELATION:
            case TOKEN_EFFECT:
            case TOKEN_ZONE:
            case TOKEN_EVENT:
            case TOKEN_EXTERN:
            case TOKEN_FUNC:
            case PGY_TOKEN_TYPE:
            case TOKEN_LET:
            case TOKEN_VAR:
            case TOKEN_INNATE:
            case TOKEN_ABILITY:
            case TOKEN_ROLE:
            case TOKEN_PARTY:
            case TOKEN_NAMESPACE:
            case TOKEN_EXPORT:
            case TOKEN_WITH:
            case TOKEN_FOR:
            case TOKEN_IF:
            case TOKEN_WHILE:
            case TOKEN_RETURN:
            case TOKEN_BREAK:
            case TOKEN_CONTINUE:
                return;
            default:
                break;
        }

        parser_advance(parser);
    }
}

void parser_synchronize(Parser* parser) {
    parser_synchronize_scan(parser);
    /* Reaching a statement boundary ends the cascade-suppression window:
     * the next defect is a distinct error and reports again (docs/189
     * C10; capped in parser_error). */
    if (parser != NULL)
        parser->panic_mode = false;
}

// 파싱 종료 확인
bool parser_is_at_end(const Parser* parser) {
    return parser->current_token.type == TOKEN_EOF;
}

// 에러 확인
bool parser_has_error(const Parser* parser) {
    return parser->has_error;
}

ParserFailureSite parser_get_error_site(const Parser *parser) {
    ParserFailureSite none = {PARSER_FAILURE_NONE, NULL, NULL, NULL, 0, 0};
    return parser != NULL && parser->has_error ? parser->first_error : none;
}

// 에러 메시지 가져오기
const char* parser_get_error(const Parser* parser) {
    if (parser == NULL)
        return "";
    if (parser->error_msg != NULL)
        return parser->error_msg;
    /* has_error with no text can only mean the diagnostic allocation itself
     * failed. Say that, rather than handing back NULL to callers that %s it
     * -- an OOM must stay a distinguishable message, not a crash. */
    return parser->has_error
        ? "parse error (diagnostic allocation failed)"
        : "";
}

ASTNode *
parser_finalize_statement(Parser *parser, ASTNode *node)
{
    if (node != NULL && parser->next_decl_exported) {
        if (parser_is_exportable_decl(node)) {
            node->is_exported = true;
            node->has_explicit_export = true;
        } else {
            parser_error(parser, "'export' can only apply to declarations");
        }
    }
    if (node != NULL && node->origin_path == NULL && parser->source_path != NULL)
        node->origin_path = pergyra_strdup(parser->source_path);
    parser_register_decl_hint(parser, node);
    if (!parser_attach_pending_doc_comment(parser, node))
        parser_discard_pending_doc_comment(parser);
    parser->next_decl_exported = false;
    parser->last_func_decl_async = false;
    return node;
}

void
parser_reject_reserved_cast_after_expression(Parser *parser)
{
    if (parser == NULL)
        return;

    if (parser_match(parser, TOKEN_AS)) {
        parser_error(parser,
            "Cast syntax 'expr as Type' is reserved but not implemented.\n"
            "Reason: implicit cast/type-test lowering is not frozen across semantic, ABI, and backend diagnostics.\n"
            "Fix: use an explicit conversion helper.");
        (void)parse_type(parser);
        return;
    }

    if (parser_check(parser, TOKEN_LBRACE)) {
        parser_error(parser,
            "Object initializer syntax 'Type { ... }' is reserved but not implemented.\n"
            "Reason: initializer sugar must not bypass constructor, projection, or ownership contracts.\n"
            "Fix: use a constructor or factory function.");
    }
}

static ASTNode *parse_binding_declaration(Parser *parser, bool is_mutable);

// 문장 파싱
// let 선언 파싱: `let` has been consumed.
ASTNode* parser_parse_let_declaration(Parser* parser) {
    return parse_binding_declaration(parser, false);
}

// var 선언 파싱: `var` has been consumed. Same grammar as `let`, mutable.
ASTNode* parser_parse_var_declaration(Parser* parser) {
    if (parser_check(parser, TOKEN_LPAREN) || parser_check(parser, TOKEN_LBRACE)) {
        parser_error(parser,
            "Destructuring is a `let` binding.\n"
            "Reason: destructured names are immutable; `var` declares one mutable name.\n"
            "Fix: destructure with `let`, then copy a name into a `var` if it must change.");
        parser_synchronize(parser);
        return NULL;
    }
    return parse_binding_declaration(parser, true);
}

static ASTNode *parse_binding_declaration(Parser *parser, bool is_mutable) {
    if (parser_check(parser, TOKEN_LBRACE)) {
        parser_error(parser,
            "Named field destructuring is reserved but not implemented.\n"
            "Reason: named destructuring must preserve field provenance and CFG ownership facts.\n"
            "Fix: use positional destructuring or explicit field reads.");
        parser_synchronize(parser);
        return NULL;
    }

    /* Destructuring: let (a, b, c) = expr; */
    if (parser_check(parser, TOKEN_LPAREN)) {
        parser_advance(parser);  /* consume '(' */
        ASTNode *node = ast_create_node(AST_LET_DESTRUCTURE);
        node->line = parser->previous_token.line;
        node->column = parser->previous_token.column;
        node->data.let_destructure.names = NULL;
        node->data.let_destructure.name_count = 0;
        node->data.let_destructure.name_capacity = 0;
        node->data.let_destructure.field_bindings = NULL;
        node->data.let_destructure.initializer = NULL;

        while (!parser_check(parser, TOKEN_RPAREN) && !parser_is_at_end(parser)) {
            Token var = consume_binding_name_token(parser, "Expected variable name in destructuring");
            if (!parser_append_destructure_name(parser, node, var.text))
                break;
            if (!parser_match(parser, TOKEN_COMMA))
                break;
        }
        parser_consume(parser, TOKEN_RPAREN, "Expected ')' after destructuring names");
        parser_consume(parser, TOKEN_ASSIGN, "Expected '=' in let destructuring");
        node->data.let_destructure.initializer = parser_parse_expression(parser);
        parser_reject_reserved_cast_after_expression(parser);
        parser_consume_statement_terminator(parser, "Expected ';' after let destructuring");
        return node;
    }

    /* Both spellings produce the same declaration fact. `mut` remains a
     * contextual marker, so `let mut = value` still names a binding. */
    bool let_is_mutable = is_mutable;
    if (!is_mutable
        && parser_current_is_language_word(parser, PGY_LANGUAGE_WORD_MUT)
        && parser_peek_next(parser).type == TOKEN_IDENTIFIER) {
        parser_advance(parser);  /* consume 'mut' */
        let_is_mutable = true;
    }

    // 변수 이름
    Token name = consume_binding_name_token(parser, "Expected variable name");

    ASTNode* let_decl = ast_create_let_declaration(name.text);
    let_decl->line = name.line;
    let_decl->column = name.column;
    let_decl->data.let_decl.is_mutable = let_is_mutable;

    // 타입 어노테이션 (선택적)
    if (parser_match(parser, TOKEN_COLON)) {
        let_decl->data.let_decl.type = parse_type(parser);
    }

    // 초기화 표현식
    parser_consume(parser, TOKEN_ASSIGN, "Expected '=' in let declaration");
    let_decl->data.let_decl.initializer = parser_parse_expression(parser);
    parser_reject_reserved_cast_after_expression(parser);

    parser_consume_statement_terminator(parser, "Expected ';' after let declaration");

    return let_decl;
}

// with 문 파싱
ASTNode* parser_parse_with_statement(Parser* parser) {
    ASTNode* with_stmt = ast_create_with_statement();

    // 슬롯 타입
    if (parser_match(parser, TOKEN_SLOT)) {
        with_stmt->data.with_stmt.is_secure = false;
    } else {
        Token slot_kind = parser_consume(
            parser,
            TOKEN_IDENTIFIER,
            "Expected 'slot' or 'SecureSlot' after 'with'"
        );

        if (slot_kind.text == NULL) {
            parser_error(parser, "Expected 'slot' or 'SecureSlot' after 'with'");
        } else if (strcmp(slot_kind.text, "SecureSlot") == 0) {
            with_stmt->data.with_stmt.is_secure = true;
        } else if (strcmp(slot_kind.text, "slot") != 0) {
            parser_error(parser, "Expected 'slot' or 'SecureSlot' after 'with'");
        }
    }

    // 제네릭 타입
    parser_consume(parser, TOKEN_LESS, "Expected '<' after slot type");
    with_stmt->data.with_stmt.slot_type = parse_type(parser);
    parser_consume(parser, TOKEN_GREATER, "Expected '>' after slot type");

    // 보안 레벨 (선택적)
    if (parser_match(parser, TOKEN_LPAREN)) {
        Token level = parser_consume(parser, TOKEN_IDENTIFIER, "Expected security level");
        with_stmt->data.with_stmt.security_level = pergyra_strdup(level.text);
        parser_consume(parser, TOKEN_RPAREN, "Expected ')' after security level");
    }

    // as 변수명
    parser_consume(parser, TOKEN_AS, "Expected 'as' in with statement");
    Token alias = consume_binding_name_token(parser, "Expected variable name after 'as'");
    with_stmt->data.with_stmt.alias = pergyra_strdup(alias.text);

    // 블록
    parser_consume(parser, TOKEN_LBRACE, "Expected '{' after with statement");
    parser->in_with_statement = true;
    with_stmt->data.with_stmt.body = parser_parse_block(parser);
    parser->in_with_statement = false;

    return with_stmt;
}

/* parallel 블록 파싱은 parser_parallel.c 소유 (docs/181; 550-line
 * responsibility rule). */

// 블록 파싱
ASTNode* parser_parse_block(Parser* parser) {
    ASTNode* block = ast_create_block();

    if (!parser_enter_recursion(parser)) {
        return block;
    }

    parser->scope_depth++;

    while (!parser_check(parser, TOKEN_RBRACE) && !parser_is_at_end(parser)) {
        ASTNode* stmt = parser_parse_statement(parser);
        if (stmt) {
            ast_add_statement(block, stmt);
        }
        if (parser->panic_mode) {
            parser_synchronize(parser);
        }
    }

    parser->scope_depth--;

    parser_consume(parser, TOKEN_RBRACE, "Expected '}' after block");

    parser_leave_recursion(parser);
    return block;
}

// 표현식 문장
ASTNode* parser_parse_expression_statement(Parser* parser) {
    ASTNode* expr = parser_parse_expression(parser);
    parser_reject_reserved_cast_after_expression(parser);
    parser_consume_statement_terminator(parser, "Expected ';' after expression");
    return expr;
}
