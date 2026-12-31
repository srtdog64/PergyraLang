#include "parser_internal.h"
#include "ast_constructors_internal.h"
#include <string.h>

static bool
parser_append_func_param(Parser *parser, ASTNode *func, FuncParam *param)
{
    FuncParam **grown;

    if (parser == NULL || func == NULL || param == NULL)
        return false;

    if (func->data.func_decl.param_count == func->data.func_decl.param_capacity) {
        size_t next_capacity = func->data.func_decl.param_capacity == 0
            ? 4
            : func->data.func_decl.param_capacity * 2;
        if (next_capacity < func->data.func_decl.param_capacity
            || next_capacity > SIZE_MAX / sizeof(FuncParam *)) {
            parser_error(parser, "Out of memory while parsing function parameters");
            return false;
        }
        grown = realloc(func->data.func_decl.params, next_capacity * sizeof(FuncParam *));
        if (grown == NULL) {
            parser_error(parser, "Out of memory while parsing function parameters");
            return false;
        }
        func->data.func_decl.params = grown;
        func->data.func_decl.param_capacity = next_capacity;
    }

    func->data.func_decl.params[func->data.func_decl.param_count++] = param;
    return true;
}

#include <stdint.h>

/* A class/struct field may be terminated by ';' or ',', or simply end where the
 * next member begins (newline-separated style). Treat a new-member-start token
 * or the closing '}' as a valid implicit terminator. */
static bool
parser_at_member_boundary(Parser *parser)
{
    return parser_check(parser, TOKEN_RBRACE)
        || parser_check(parser, TOKEN_PUBLIC)
        || parser_check(parser, TOKEN_PRIVATE)
        || parser_check(parser, TOKEN_LET)
        || parser_check(parser, TOKEN_VAR)
        || parser_check(parser, TOKEN_VESSEL)
        || parser_check(parser, TOKEN_FUNC)
        || parser->current_token.line > parser->previous_token.line;
}

static bool
parser_append_class_field(Parser *parser, ASTNode *class_decl, ClassField *field)
{
    ClassField **grown;

    if (parser == NULL || class_decl == NULL || field == NULL)
        return false;

    if (class_decl->data.class_decl.field_count == class_decl->data.class_decl.field_capacity) {
        size_t next_capacity = class_decl->data.class_decl.field_capacity == 0
            ? 4
            : class_decl->data.class_decl.field_capacity * 2;
        if (next_capacity < class_decl->data.class_decl.field_capacity
            || next_capacity > SIZE_MAX / sizeof(ClassField *)) {
            parser_error(parser, "Out of memory while parsing nominal fields");
            return false;
        }
        grown = realloc(class_decl->data.class_decl.fields, next_capacity * sizeof(ClassField *));
        if (grown == NULL) {
            parser_error(parser, "Out of memory while parsing nominal fields");
            return false;
        }
        class_decl->data.class_decl.fields = grown;
        class_decl->data.class_decl.field_capacity = next_capacity;
    }

    class_decl->data.class_decl.fields[class_decl->data.class_decl.field_count++] = field;
    return true;
}

static bool
parser_append_class_method(Parser *parser, ASTNode *class_decl, ASTNode *method)
{
    ASTNode **grown;

    if (parser == NULL || class_decl == NULL || method == NULL)
        return false;

    if (class_decl->data.class_decl.method_count == class_decl->data.class_decl.method_capacity) {
        size_t next_capacity = class_decl->data.class_decl.method_capacity == 0
            ? 4
            : class_decl->data.class_decl.method_capacity * 2;
        if (next_capacity < class_decl->data.class_decl.method_capacity
            || next_capacity > SIZE_MAX / sizeof(ASTNode *)) {
            parser_error(parser, "Out of memory while parsing nominal methods");
            return false;
        }
        grown = realloc(class_decl->data.class_decl.methods, next_capacity * sizeof(ASTNode *));
        if (grown == NULL) {
            parser_error(parser, "Out of memory while parsing nominal methods");
            return false;
        }
        class_decl->data.class_decl.methods = grown;
        class_decl->data.class_decl.method_capacity = next_capacity;
    }

    class_decl->data.class_decl.methods[class_decl->data.class_decl.method_count++] = method;
    return true;
}

// 함수 선언 파싱
static ASTNode* parse_function_like_declaration(Parser* parser, bool is_action) {
    // 함수 이름
    Token name = parser_consume(parser, TOKEN_IDENTIFIER, "Expected function name");

    ASTNode* func = ast_create_function(name.text);
    /* A function sits at its name token like every other named declaration;
     * without this its diagnostics (a redeclaration, for one) said 0:0. */
    func->line = name.line;
    func->column = name.column;
    parser->last_func_decl_async = false;
    func->data.func_decl.doc_comment = parser_take_pending_doc_comment(parser);
    func->data.func_decl.is_action = is_action;

    // 제네릭 파라미터
    func->data.func_decl.generic_params = parse_generic_params(parser);

    // 함수 파라미터
    parser_consume(parser, TOKEN_LPAREN, "Expected '(' after function name");

    while (!parser_check(parser, TOKEN_RPAREN) && !parser_is_at_end(parser)) {
        // 소유권 수식자: own / ref
        ParamMode mode = PARAM_MODE_DEFAULT;
        if (parser_match(parser, TOKEN_OWN))
            mode = PARAM_MODE_OWN;
        else if (parser_match(parser, TOKEN_REF))
            mode = PARAM_MODE_REF;
        else if (parser_match(parser, TOKEN_AMP)) {
            /* '&' / '&self' -- immutable borrow receiver. Caller-visible
             * mutation is spelled 'inout', never '&mut': the mutation is
             * value-result (copy-in/copy-out), not a live Rust-style borrow,
             * so the '&mut' sigil would mislabel it. */
            mode = PARAM_MODE_REF;
            if (parser_current_is_language_word(parser, PGY_LANGUAGE_WORD_MUT)) {
                parser_error(parser,
                    "'&mut' is not a binding mode in this language.\n"
                    "Reason: the mutation is value-result (copy-in/copy-out), "
                    "not a live borrow, so the '&mut' sigil is misleading.\n"
                    "Fix: use 'inout' (for example 'inout self' or 'inout xs').");
                parser_advance(parser); /* consume 'mut' to resync at name */
            }
        }
        else if (parser_check(parser, TOKEN_IDENTIFIER)
                 && parser->current_token.text != NULL
                 && strcmp(parser->current_token.text, "inout") == 0) {
            /* 'inout' -- the sole spelling for a value-result binding
             * (Swift-style copy-in/copy-out). Used for parameters
             * ('inout xs') and the mutable receiver ('inout self'). */
            mode = PARAM_MODE_MUT_REF;
            parser_advance(parser);
        }

        // 파라미터 이름
        Token param_name = consume_binding_name_token(parser, "Expected parameter name");

        FuncParam* param = calloc(1, sizeof(FuncParam));
        param->name = pergyra_strdup(param_name.text);
        param->mode = mode;

        // self 파라미터: no type annotation needed
        if (strcmp(param_name.text, "self") == 0
            && !parser_check(parser, TOKEN_COLON)) {
            param->type = NULL; // self type resolved by codegen
        } else {
            parser_consume(parser, TOKEN_COLON, "Expected ':' after parameter name");
            ASTNode* param_type = parse_type(parser);
            param->type = param_type;
        }
        if (parser_match(parser, TOKEN_ASSIGN)) {
            parser_error(parser,
                "Default value arguments are reserved but not implemented.\n"
                "Reason: value defaults need call ABI, overload/dispatch, and named-argument interaction policy.\n"
                "Fix: use an overload or wrapper function.");
            ast_destroy(parser_parse_expression(parser));
        }

        parser_append_func_param(parser, func, param);

        if (!parser_match(parser, TOKEN_COMMA)) break;
    }

    parser_consume(parser, TOKEN_RPAREN, "Expected ')' after parameters");

    // 반환 타입
    if (parser_match(parser, TOKEN_ARROW)) {
        func->data.func_decl.return_type = parse_type(parser);
    }

    while (!parser_is_at_end(parser)) {
        bool matched = false;

        if (!parser_decl_parse_next_function_clause(parser, func, is_action,
                                                    &matched)
            || parser->panic_mode) {
            return func;
        }
        if (!matched) {
            break;
        }
    }

    if (parser->in_extern_block) {
        parser_consume(parser, TOKEN_SEMICOLON,
            "Expected ';' after extern function declaration");
        return func;
    }

    // Abstract/declaration-only method (ends with ';' instead of '{')
    if (parser_match(parser, TOKEN_SEMICOLON)) {
        func->data.func_decl.body = NULL;
        return func;
    }

    // In abstract contexts (ability signatures), a missing body without a
    // trailing ';' is also a declaration-only signature.
    if (parser->in_abstract_method_context
        && !parser_check(parser, TOKEN_LBRACE)) {
        func->data.func_decl.body = NULL;
        return func;
    }

    // 함수 본문
    parser_consume(parser, TOKEN_LBRACE, "Expected '{' before function body");
    func->data.func_decl.body = parser_parse_block(parser);

    return func;
}

ASTNode* parse_function_declaration(Parser* parser) {
    return parse_function_like_declaration(parser, false);
}

ASTNode* parse_action_declaration(Parser* parser) {
    return parse_function_like_declaration(parser, true);
}

// 클래스 선언 파싱
ASTNode* parse_class_declaration(Parser* parser) {
    return parse_type_declaration(parser, NOMINAL_DECL_CLASS);
}

ASTNode* parse_subject_declaration(Parser* parser) {
    return parse_type_declaration(parser, NOMINAL_DECL_SUBJECT);
}

/*
 * Domain-lifecycle declaration (docs/semantics/12). Surface:
 *   lifecycle <Subject> { <Op>: <FromState> -> <ToState>; ... }
 * Parser owns syntax only. The semantic lifecycle pass consumes this AST node
 * and populates the lifecycle registry.
 */
static char *
parser_lifecycle_token_name_owned(Token t)
{
    if (t.text == NULL)
        return pergyra_strdup("");
    return pergyra_strndup(t.text, t.length);
}

ASTNode *parse_lifecycle_declaration(Parser* parser) {
    ASTNode *decl;
    char *subject;
    Token name;

    parser_advance(parser); /* consume the contextual 'lifecycle' keyword */
    name = consume_name_token(parser, "Expected subject name after 'lifecycle'");
    subject = parser_lifecycle_token_name_owned(name);
    decl = ast_create_lifecycle_declaration(subject);
    free(subject);
    if (decl == NULL) {
        parser_error(parser, "Out of memory while parsing lifecycle declaration");
        return NULL;
    }

    if (!parser_match(parser, TOKEN_LBRACE)) {
        parser_error(parser, "Expected '{' to open lifecycle '%s'",
                     ast_lifecycle_subject(decl) != NULL
                         ? ast_lifecycle_subject(decl)
                         : "<unknown>");
        return decl;
    }
    while (!parser_check(parser, TOKEN_RBRACE) && !parser_is_at_end(parser)) {
        char *op;
        char *from;
        char *to;
        Token t;

        t = consume_name_token(parser, "Expected operation name in lifecycle");
        op = parser_lifecycle_token_name_owned(t);
        if (!parser_match(parser, TOKEN_COLON)) {
            parser_error(parser, "Expected ':' after lifecycle operation '%s'",
                         op != NULL ? op : "<unknown>");
            free(op);
            break;
        }
        t = consume_name_token(parser, "Expected from-state in lifecycle transition");
        from = parser_lifecycle_token_name_owned(t);
        if (!parser_match(parser, TOKEN_ARROW)) {
            parser_error(parser, "Expected '->' in lifecycle transition for '%s'",
                         op != NULL ? op : "<unknown>");
            free(op);
            free(from);
            break;
        }
        t = consume_name_token(parser, "Expected to-state in lifecycle transition");
        to = parser_lifecycle_token_name_owned(t);
        parser_match(parser, TOKEN_SEMICOLON); /* terminator, tolerated optional */

        if (!ast_lifecycle_add_transition(decl, op, from, to))
            parser_error(parser, "Out of memory while parsing lifecycle transition");
        free(op);
        free(from);
        free(to);
    }
    parser_match(parser, TOKEN_RBRACE);
    return decl;
}

ASTNode* parse_vessel_declaration(Parser* parser) {
    return parse_type_declaration(parser, NOMINAL_DECL_VESSEL);
}

// 구조체 선언 파싱
ASTNode* parse_struct_declaration(Parser* parser) {
    return parse_type_declaration(parser, NOMINAL_DECL_STRUCT);
}

ASTNode* parse_object_declaration(Parser* parser) {
    return parse_type_declaration(parser, NOMINAL_DECL_OBJECT);
}

ASTNode* parse_tobject_declaration(Parser* parser) {
    return parse_type_declaration(parser, NOMINAL_DECL_TOBJECT);
}

/* type X = { field: Type, ... } -- anonymous record type alias desugars to
 * a struct named X so it flows through the existing nominal struct path. */
ASTNode* parse_record_type_alias_struct(Parser* parser, Token name) {
    ASTNode* st = ast_create_struct(name.text);
    if (st != NULL) {
        st->line = name.line;
        st->column = name.column;
    }

    parser_consume(parser, TOKEN_LBRACE, "Expected '{' for record type body");

    while (!parser_check(parser, TOKEN_RBRACE) && !parser_is_at_end(parser)) {
        uint32_t prev_line = parser->current_token.line;
        uint32_t prev_column = parser->current_token.column;
        Token field_name = parser_consume(parser, TOKEN_IDENTIFIER,
            "Expected field name in record type");
        parser_consume(parser, TOKEN_COLON,
            "Expected ':' after record field name");
        ASTNode* field_type = parse_type(parser);

        ClassField* field = calloc(1, sizeof(ClassField));
        if (field == NULL) {
            parser_error(parser, "Out of memory while parsing record field");
            break;
        }
        field->name = pergyra_strdup(field_name.text);
        field->type = field_type;
        field->access = ACCESS_PUBLIC;
        field->has_explicit_access = false;
        field->is_vessel_field = false;
        parser_append_class_field(parser, st, field);

        if (!parser_match(parser, TOKEN_SEMICOLON)
            && !parser_match(parser, TOKEN_COMMA)
            && !parser_check(parser, TOKEN_RBRACE)) {
            parser_consume(parser, TOKEN_SEMICOLON,
                "Expected ',' or ';' after record field");
        }

        if (parser->current_token.line == prev_line
            && parser->current_token.column == prev_column) {
            parser_advance(parser);
        }
    }

    parser_consume(parser, TOKEN_RBRACE, "Expected '}' after record type body");
    return st;
}

// 클래스/구조체 선언 공통 파싱
ASTNode* parse_type_declaration(Parser* parser, NominalDeclKind decl_kind) {
    bool is_struct = (decl_kind == NOMINAL_DECL_STRUCT
        || decl_kind == NOMINAL_DECL_VESSEL
        || decl_kind == NOMINAL_DECL_OBJECT
        || decl_kind == NOMINAL_DECL_TOBJECT);
    const char *kind_name = "class";
    ASTNode *class_decl = NULL;

    if (decl_kind == NOMINAL_DECL_SUBJECT)
        kind_name = "subject";
    else if (decl_kind == NOMINAL_DECL_VESSEL)
        kind_name = "vessel";
    else if (decl_kind == NOMINAL_DECL_STRUCT)
        kind_name = "struct";
    else if (decl_kind == NOMINAL_DECL_OBJECT)
        kind_name = "object";
    else if (decl_kind == NOMINAL_DECL_TOBJECT)
        kind_name = "tobject";

    // 클래스 이름
    Token name = parser_consume(parser, TOKEN_IDENTIFIER,
        is_struct ? "Expected value/projection type name" : "Expected nominal type name");

    switch (decl_kind) {
    case NOMINAL_DECL_SUBJECT:
        class_decl = ast_create_subject(name.text);
        break;
    case NOMINAL_DECL_VESSEL:
        class_decl = ast_create_vessel(name.text);
        break;
    case NOMINAL_DECL_STRUCT:
        class_decl = ast_create_struct(name.text);
        break;
    case NOMINAL_DECL_OBJECT:
        class_decl = ast_create_object(name.text);
        break;
    case NOMINAL_DECL_TOBJECT:
        class_decl = ast_create_tobject(name.text);
        break;
    case NOMINAL_DECL_CLASS:
    default:
        class_decl = ast_create_class(name.text);
        break;
    }
    /* A nominal declaration sits at its name token, like every other named
     * declaration the parser builds; without this the node kept line 0 and
     * each diagnostic about it lost its position. */
    class_decl->line = name.line;
    class_decl->column = name.column;
    class_decl->data.class_decl.doc_comment = parser_take_pending_doc_comment(parser);

    // 제네릭 파라미터
    class_decl->data.class_decl.generic_params = parse_generic_params(parser);

    // where 절
    class_decl->data.class_decl.where_clause = parse_where_clause(parser);

    {
        char brace_msg[96];
        snprintf(brace_msg, sizeof(brace_msg), "Expected '{' after %s name", kind_name);
        parser_consume(parser, TOKEN_LBRACE, brace_msg);
    }

    // 클래스 멤버들
    uint32_t member_prev_line = 0;
    uint32_t member_prev_column = 0;
    bool member_first = true;
    while (!parser_check(parser, TOKEN_RBRACE) && !parser_is_at_end(parser)) {
        uint32_t member_cur_line = parser->current_token.line;
        uint32_t member_cur_column = parser->current_token.column;
        if (!member_first
            && member_cur_line == member_prev_line
            && member_cur_column == member_prev_column) {
            parser_error(parser, "Unexpected token in type body");
            parser_advance(parser);
            continue;
        }
        member_first = false;
        member_prev_line = member_cur_line;
        member_prev_column = member_cur_column;
        parser_collect_doc_comments(parser);

        // 접근 제어자
        AccessModifier access = is_struct ? ACCESS_PUBLIC : ACCESS_PRIVATE;
        bool explicit_access = false;
        if (parser_match(parser, TOKEN_PUBLIC)) {
            access = ACCESS_PUBLIC;
            explicit_access = true;
        } else if (parser_match(parser, TOKEN_PRIVATE)) {
            access = ACCESS_PRIVATE;
            explicit_access = true;
        }

        // 클래스 필드 또는 구조체 bare field / let field / var field
        if (parser_check(parser, TOKEN_LET) || parser_check(parser, TOKEN_VAR) ||
            (decl_kind == NOMINAL_DECL_SUBJECT
             && parser_check(parser, TOKEN_VESSEL)) ||
            (is_struct && parser_check_field_name_ahead(parser))) {
            bool has_let = parser_match(parser, TOKEN_LET);
            bool has_var = !has_let && parser_match(parser, TOKEN_VAR);
            bool is_vessel_field = false;
            if (!has_let && !has_var && decl_kind == NOMINAL_DECL_SUBJECT) {
                is_vessel_field = parser_match(parser, TOKEN_VESSEL);
            }
            if (!has_let && !has_var && !is_struct) {
                if (is_vessel_field) {
                    /* handled below */
                } else {
                    parser_error(parser, "Expected field or method declaration");
                    return class_decl;
                }
            }

            if (!has_let && !has_var && !is_struct && !is_vessel_field) {
                parser_error(parser, "Expected field or method declaration");
                return class_decl;
            }

            /* Class-body destructuring: `[access] let (a, b) = <expr>`.
             * Build an AST_LET_DESTRUCTURE node (names + initializer), register
             * a placeholder field for each name (type resolved in semantic from
             * the initializer's tuple), and record the group on the class so the
             * constructor evaluates the initializer once and assigns each
             * element. */
            if (has_let && parser_check(parser, TOKEN_LPAREN)) {
                ASTNode *destructure;

                parser_advance(parser); /* consume '(' */
                destructure = ast_create_node(AST_LET_DESTRUCTURE);
                if (destructure == NULL) {
                    parser_error(parser,
                        "Out of memory parsing class destructuring");
                    return class_decl;
                }
                destructure->line = parser->previous_token.line;
                destructure->column = parser->previous_token.column;
                destructure->data.let_destructure.names = NULL;
                destructure->data.let_destructure.name_count = 0;
                destructure->data.let_destructure.name_capacity = 0;
                destructure->data.let_destructure.field_bindings = NULL;
                destructure->data.let_destructure.initializer = NULL;

                while (!parser_check(parser, TOKEN_RPAREN)
                       && !parser_is_at_end(parser)) {
                    Token var = consume_binding_name_token(parser,
                        "Expected field name in class destructuring");
                    if (!parser_append_destructure_name(parser, destructure,
                            var.text))
                        break;
                    if (!parser_match(parser, TOKEN_COMMA))
                        break;
                }
                parser_consume(parser, TOKEN_RPAREN,
                    "Expected ')' after class destructuring names");
                if (destructure->data.let_destructure.name_count != 0) {
                    destructure->data.let_destructure.field_bindings = calloc(
                        destructure->data.let_destructure.name_count,
                        sizeof(ClassField *));
                    if (destructure->data.let_destructure.field_bindings
                            == NULL) {
                        parser_error(parser,
                            "Out of memory linking class destructuring fields");
                        ast_destroy(destructure);
                        return class_decl;
                    }
                }
                parser_consume(parser, TOKEN_ASSIGN,
                    "Expected '=' in class destructuring field");
                destructure->data.let_destructure.initializer =
                    parser_parse_expression(parser);

                for (size_t di = 0;
                     di < destructure->data.let_destructure.name_count; di++) {
                    ClassField *df = calloc(1, sizeof(ClassField));
                    if (df == NULL) {
                        parser_error(parser,
                            "Out of memory parsing class destructuring fields");
                        ast_destroy(destructure);
                        return class_decl;
                    }
                    df->name = pergyra_strdup(
                        destructure->data.let_destructure.names[di]);
                    df->type = NULL;
                    df->access = access;
                    df->has_explicit_access = explicit_access;
                    if (!parser_append_class_field(
                            parser, class_decl, df)) {
                        free(df->name);
                        free(df);
                        ast_destroy(destructure);
                        return class_decl;
                    }
                    destructure->data.let_destructure.field_bindings[di] = df;
                }
                ast_class_append_field_destructure(class_decl, destructure);

                if (!parser_match(parser, TOKEN_SEMICOLON)
                    && !parser_match(parser, TOKEN_COMMA)
                    && !parser_at_member_boundary(parser)) {
                    parser_consume(parser, TOKEN_SEMICOLON,
                        "Expected ';' or ',' after class destructuring field");
                }
                parser_discard_pending_doc_comment(parser);
                continue;
            }

            // 필드
            /* A `let name` field is immutable after construction; a
             * `var name` field, a bare struct field and a vessel field are
             * mutable. `let mut name` is an alias of `var name`. */
            bool field_is_mutable = !has_let;
            if (has_let
                && parser_current_is_language_word(parser, PGY_LANGUAGE_WORD_MUT)
                && parser_peek_next(parser).type == TOKEN_IDENTIFIER) {
                parser_advance(parser); /* consume 'mut' */
                field_is_mutable = true;
            }
            Token field_name = consume_field_name_token(parser, "Expected field name");
            parser_consume(parser, TOKEN_COLON, "Expected ':' after field name");
            ASTNode* field_type = parse_type(parser);

            ClassField* field = calloc(1, sizeof(ClassField));
            field->name = pergyra_strdup(field_name.text);
            field->type = field_type;
            field->access = access;
            field->has_explicit_access = explicit_access;
            field->is_mutable = field_is_mutable;
            field->is_vessel_field = is_vessel_field;

            /* Optional field default: `name: Type = expr`. */
            if (parser_match(parser, TOKEN_ASSIGN))
                field->default_value = parser_parse_expression(parser);

            parser_append_class_field(parser, class_decl, field);

            /* Field terminator: ';' or ',' separator, or a trailing field
             * directly before the closing '}'. */
            if (!parser_match(parser, TOKEN_SEMICOLON)
                && !parser_match(parser, TOKEN_COMMA)
                && !parser_at_member_boundary(parser)) {
                parser_consume(parser, TOKEN_SEMICOLON,
                    "Expected ';' or ',' after field declaration");
            }
            parser_discard_pending_doc_comment(parser);
        } else if (parser_match(parser, TOKEN_FUNC)) {
            // 메서드
            ASTNode* method = parser_finalize_statement(parser, parse_function_declaration(parser));
            method->data.func_decl.access = access;
            method->data.func_decl.has_explicit_access = explicit_access;

            /* A class is a value, so a method that changes the caller's one
             * takes it as a value-result parameter of the class's type. */
            FuncParam *self = decl_kind == NOMINAL_DECL_CLASS
                ? ast_func_param(method, 0) : NULL;
            if (self != NULL && self->mode == PARAM_MODE_MUT_REF
                && self->type == NULL && strcmp(self->name, "self") == 0) {
                if (class_decl->data.class_decl.generic_params != NULL)
                    parser_error(parser,
                        "'inout self' in a generic class is not supported yet.\n"
                        "Fix: write a function that takes 'inout value: %s<...>'.",
                        name.text);
                self->type = ast_create_type(name.text);
                self->type->line = method->line;
                self->type->column = method->column;
            }

            parser_append_class_method(parser, class_decl, method);
        } else if (decl_kind == NOMINAL_DECL_SUBJECT
            && parser_decl_match_contextual_keyword(parser, "action")) {
            ASTNode* method = parser_finalize_statement(parser, parse_action_declaration(parser));
            method->data.func_decl.access = access;
            method->data.func_decl.has_explicit_access = explicit_access;

            parser_append_class_method(parser, class_decl, method);
        } else {
            parser_discard_pending_doc_comment(parser);
            parser_error(parser, "Expected %s member declaration",
                kind_name);
            return class_decl;
        }
    }

    parser_consume(parser, TOKEN_RBRACE, "Expected '}' after class body");

    return class_decl;
}

ASTNode* parse_extern_block(Parser* parser) {
    Token abi = parser_consume(parser, TOKEN_STRING,
        "Expected ABI string after extern");
    if (abi.length < 2) {
        parser_error(parser, "Invalid ABI string");
        return NULL;
    }

    char* abi_name = pergyra_strndup(abi.text + 1, abi.length - 2);
    ASTNode* block = ast_create_extern_block(abi_name);
    free(abi_name);
    if (!block) return NULL;

    parser_consume(parser, TOKEN_LBRACE, "Expected '{' after extern ABI");

    bool prev_extern = parser->in_extern_block;
    parser->in_extern_block = true;

    while (!parser_check(parser, TOKEN_RBRACE) && !parser_is_at_end(parser)) {
        uint32_t prev_line = parser->current_token.line;
        uint32_t prev_column = parser->current_token.column;
        parser_collect_doc_comments(parser);
        parser_consume(parser, TOKEN_FUNC,
            "Expected 'func' declaration inside extern block");
        ASTNode* decl = parser_finalize_statement(parser, parse_function_declaration(parser));
        if (decl) {
            ast_add_statement(block, decl);
        }
        if (parser->current_token.line == prev_line
            && parser->current_token.column == prev_column) {
            parser_advance(parser);
        }
    }

    parser->in_extern_block = prev_extern;
    parser_consume(parser, TOKEN_RBRACE, "Expected '}' after extern block");
    return block;
}
