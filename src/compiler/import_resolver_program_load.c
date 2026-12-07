#include "import_resolver_shared.h"

static ASTNode *
import_resolver_load_internal(const char *source_path,
                              ImportStack *stack,
                              ImportStack *loaded,
                              ImportStack *loaded_stdlib_modules,
                              size_t *import_module_counter,
                              bool imported,
                              bool is_stdlib_module,
                              const char *stdlib_module_name,
                              const char *private_prefix,
                              ImportSourceSnapshot *snapshot,
                              const ImportSourceSnapshot *frozen_inputs,
                              bool *frozen_used,
                              PgySourceLoadFailure *failure)
{
    ASTNode *ast = NULL;
    char *base_dir = NULL;
    char *canonical_source = frozen_inputs != NULL
        ? import_resolver_snapshot_path_dup(frozen_inputs, source_path)
        : import_resolver_canonicalize_path_dup(source_path);

    if (canonical_source == NULL) {
        import_resolver_set_error(failure, "out of memory while canonicalizing path '%s'",
                  source_path != NULL ? source_path : "(null)");
        return NULL;
    }

    if (imported
        && (import_stack_contains(loaded, canonical_source)
            || (is_stdlib_module
                && loaded_stdlib_modules != NULL
                && stdlib_module_name != NULL
                && import_stack_contains(loaded_stdlib_modules, stdlib_module_name)))) {
        free(canonical_source);
        return ast_create_program();
    }

    if (import_stack_contains(stack, canonical_source)) {
        import_resolver_set_error(failure, "circular import detected at '%s'", source_path);
        free(canonical_source);
        return NULL;
    }
    if (!import_stack_push(stack, canonical_source)) {
        import_resolver_set_error(failure, "out of memory while tracking imports");
        free(canonical_source);
        return NULL;
    }

    ast = import_resolver_parse_program_file(canonical_source, failure, snapshot,
        frozen_inputs, frozen_used);
    if (ast == NULL)
        goto fail;

    if (!module_normalize_ast(ast, imported, private_prefix)) {
        import_resolver_set_error(failure, "failed to normalize module '%s'", source_path);
        goto fail;
    }

    if (imported) {
        if (!import_stack_push(loaded, canonical_source)) {
            import_resolver_set_error(failure, "out of memory while tracking loaded modules");
            goto fail;
        }
        if (is_stdlib_module
            && loaded_stdlib_modules != NULL
            && stdlib_module_name != NULL
            && !import_stack_contains(loaded_stdlib_modules, stdlib_module_name)
            && !import_stack_push(loaded_stdlib_modules, stdlib_module_name)) {
            import_resolver_set_error(failure, "out of memory while tracking loaded stdlib modules");
            goto fail;
        }
    }

    base_dir = path_dirname_dup(canonical_source);
    if (base_dir == NULL) {
        import_resolver_set_error(failure, "out of memory while resolving imports");
        goto fail;
    }

    for (size_t i = 0; i < ast_program_statement_count(ast); i++) {
        ASTNode *stmt = ast_program_statement(ast, i);
        if (stmt == NULL || (stmt->type != AST_IMPORT_DECL && stmt->type != AST_USE_DECL))
            continue;

        const char *import_path = NULL;
        char *full_path = NULL;
        ASTNode *imp_ast = NULL;

        if (stmt->type == AST_IMPORT_DECL) {
            import_path = ast_import_path(stmt);
            full_path = path_join_dup(base_dir, import_path);
            if (full_path == NULL) {
                import_resolver_set_error(failure, "out of memory while resolving import '%s'", import_path);
                goto fail;
            }
        } else {
            import_path = ast_use_module_name(stmt);
            full_path = frozen_inputs != NULL
                ? import_resolver_snapshot_stdlib_path_dup(
                    frozen_inputs, canonical_source, import_path)
                : import_resolver_resolve_stdlib_module_path(canonical_source,
                    import_path);
            if (full_path == NULL) {
                import_resolver_set_error(failure, "cannot resolve stdlib module '%s'", import_path);
                goto fail;
            }
        }

        {
            char *canonical_full_path = frozen_inputs != NULL
                ? import_resolver_snapshot_path_dup(frozen_inputs, full_path)
                : import_resolver_canonicalize_path_dup(full_path);
            if (canonical_full_path == NULL) {
                free(full_path);
                import_resolver_set_error(failure, "out of memory while canonicalizing import '%s'", import_path);
                goto fail;
            }
            free(full_path);
            full_path = canonical_full_path;
        }

        if (import_stack_contains(stack, full_path)) {
            import_resolver_set_error(failure, "circular import detected at '%s'", full_path);
            free(full_path);
            goto fail;
        }

        {
            char nested_prefix[64];
            snprintf(nested_prefix, sizeof(nested_prefix),
                     "__imp%zu_", (*import_module_counter)++);
            imp_ast = import_resolver_load_internal(full_path,
                                                    stack,
                                                    loaded,
                                                    loaded_stdlib_modules,
                                                    import_module_counter,
                                                    true,
                                                    stmt->type == AST_USE_DECL,
                                                    stmt->type == AST_USE_DECL ? import_path : NULL,
                                                    nested_prefix,
                                                    snapshot,
                                                    frozen_inputs,
                                                    frozen_used,
                                                    failure);
        }
        free(full_path);

        if (imp_ast == NULL)
            goto fail;

        size_t imp_count = ast_program_statement_count(imp_ast);
        if (!ast_program_splice_take(ast, i, imp_ast)) {
            ast_destroy(imp_ast);
            import_resolver_set_error(failure, "failed to splice imported statements");
            goto fail;
        }
        if (imp_count > 0)
            i += imp_count - 1;
        else
            i--;

        ast_destroy(imp_ast);
    }

    free(base_dir);
    free(canonical_source);
    import_stack_pop(stack);
    return ast;

fail:
    free(base_dir);
    free(canonical_source);
    ast_destroy(ast);
    import_stack_pop(stack);
    return NULL;
}

static bool
import_resolver_is_try_file_builtin(const char *name, void *userdata)
{
    (void)userdata;
    return name != NULL
        && (strcmp(name, "TryReadFile") == 0
            || strcmp(name, "TryWriteFile") == 0);
}

/* A program that calls TryReadFile or TryWriteFile gets the builtin IoError
 * enum (src/runtime/pgy_runtime_io_error.def) as one more root declaration,
 * appended after the composed statements so no source line moves. The
 * self-host parser composes the same declaration
 * (src/self_hosted/parser/io_error_builtin_enum_composition_owner.pgy). */
static bool
import_resolver_compose_io_error_enum(ASTNode *program,
                                      const char *source_path,
                                      PgySourceLoadFailure *failure)
{
    static const char *const variants[] = {
#define PGY_IO_ERROR_VARIANT(variant_name, runtime_status) #variant_name,
#include "../runtime/pgy_runtime_io_error.def"
#undef PGY_IO_ERROR_VARIANT
    };
    char source[512];
    size_t used;
    Lexer *lexer;
    Parser *parser;
    ASTNode *decls;
    bool ok = false;

    if (!ast_contains_identifier_call(program,
            import_resolver_is_try_file_builtin, NULL))
        return true;
    for (size_t i = 0; i < ast_program_statement_count(program); i++) {
        const ASTNode *statement = ast_program_statement(program, i);
        const char *declared = ast_declaration_name(statement);
        if (declared != NULL && strcmp(declared, "IoError") == 0) {
            import_resolver_set_error(failure,
                "%s:%u: this program declares IoError, which is the builtin "
                "error enum of TryReadFile and TryWriteFile; rename the "
                "declaration",
                statement->origin_path != NULL ? statement->origin_path
                                               : source_path,
                (unsigned)statement->line);
            return false;
        }
    }
    source[0] = '\0';
    used = pergyra_str_append(source, sizeof(source), "enum IoError {");
    for (size_t i = 0; i < sizeof(variants) / sizeof(variants[0]); i++)
        used = pergyra_str_appendf(source, sizeof(source), "%s %s",
                                   i == 0 ? "" : ",", variants[i]);
    used = pergyra_str_append(source, sizeof(source), " }\n");
    /* The bounded appends stop at the last byte, so a full buffer means the
     * declaration was cut short. */
    if (used >= sizeof(source) - 1) {
        import_resolver_set_error(failure, "builtin IoError declaration exceeds its buffer");
        return false;
    }
    lexer = lexer_create(source);
    parser = lexer != NULL ? parser_create(lexer) : NULL;
    if (parser == NULL) {
        import_resolver_set_error(failure, "out of memory while composing IoError");
        lexer_destroy(lexer);
        return false;
    }
    parser->source_path = source_path;
    decls = parser_parse_program_for_module_composition(parser);
    if (decls == NULL || parser_has_error(parser)) {
        import_resolver_set_error(failure, "builtin IoError declaration did not parse: %s",
                  parser_get_error(parser));
    } else {
        /* detach leaves a NULL slot behind, so walk the indices. */
        ok = true;
        for (size_t i = 0; ok && i < ast_program_statement_count(decls); i++) {
            ASTNode *statement = ast_program_detach_statement(decls, i);
            ok = statement != NULL
                && ast_program_append_statement(program, statement);
            if (!ok)
                ast_destroy(statement);
        }
        if (!ok)
            import_resolver_set_error(failure, "could not append the builtin IoError declaration");
    }
    ast_destroy(decls);
    parser_destroy(parser);
    lexer_destroy(lexer);
    return ok;
}

static ASTNode *
import_resolver_load_program_sources(const char *source_path,
                                     PgySourceLoadFailure *failure,
                                     ImportSourceSnapshot *snapshot,
                                     const ImportSourceSnapshot *frozen_inputs)
{
    ImportStack stack = {0};
    ImportStack loaded = {0};
    ImportStack loaded_stdlib_modules = {0};
    size_t import_module_counter = 0;
    ASTNode *program = NULL;
    bool *frozen_used = NULL;

    if (failure != NULL)
        memset(failure, 0, sizeof(*failure));
    if (snapshot != NULL && frozen_inputs != NULL) {
        import_resolver_set_error(failure,
            "source input capture and replay cannot share one load");
        return NULL;
    }
    if (snapshot != NULL && (snapshot->rows != NULL || snapshot->count != 0
                            || snapshot->capacity != 0)) {
        import_resolver_set_error(failure, "source input snapshot must be empty before loading");
        return NULL;
    }
    if (frozen_inputs != NULL) {
        if (frozen_inputs->rows == NULL || frozen_inputs->count == 0
            || frozen_inputs->capacity < frozen_inputs->count) {
            import_resolver_set_error(failure,
                "source input snapshot is missing its retained generation");
            return NULL;
        }
        frozen_used = calloc(frozen_inputs->count, sizeof(*frozen_used));
        if (frozen_used == NULL) {
            import_resolver_set_error(failure,
                "out of memory tracking source input snapshot replay");
            return NULL;
        }
    }

    program = import_resolver_load_internal(source_path,
                                            &stack,
                                            &loaded,
                                            &loaded_stdlib_modules,
                                            &import_module_counter,
                                            false,
                                            false,
                                            NULL,
                                            "",
                                            snapshot,
                                            frozen_inputs,
                                            frozen_used,
                                            failure);
    if (program != NULL && frozen_inputs != NULL) {
        for (size_t i = 0; i < frozen_inputs->count; i++) {
            if (frozen_used[i])
                continue;
            import_resolver_set_error(failure,
                "source input snapshot entry '%s' was not consumed",
                frozen_inputs->rows[i].canonical_path != NULL
                    ? frozen_inputs->rows[i].canonical_path : "(null)");
            ast_destroy(program);
            program = NULL;
            break;
        }
    }
    if (program != NULL
        && !import_resolver_compose_io_error_enum(program, source_path,
                                                  failure)) {
        ast_destroy(program);
        program = NULL;
    }
    if (program != NULL) {
        char *composition_error = NULL;
        ParserFailureSite composition_site = {PARSER_FAILURE_NONE, NULL, NULL, NULL, 0, 0};
        if (!parser_finalize_composed_intent_parameter_roles(
                program, &composition_error, &composition_site)) {
            import_resolver_set_parser_failure(failure, composition_site,
                "declaration composition failed: %s",
                composition_error != NULL ? composition_error
                                          : "intent parameter owner unavailable");
            free(composition_error);
            ast_destroy(program);
            program = NULL;
        }
    }
    if (program != NULL && !ast_assign_stable_ids(program)) {
        import_resolver_set_error(failure,
                  "syntax node identity space exhausted after import merge");
        ast_destroy(program);
        program = NULL;
    }
    import_stack_destroy(&stack);
    import_stack_destroy(&loaded);
    import_stack_destroy(&loaded_stdlib_modules);
    free(frozen_used);
    if (program == NULL)
        import_resolver_destroy_source_snapshot(snapshot);
    return program;
}

ASTNode *
import_resolver_load_program(const char *source_path, char **error_message)
{
    PgySourceLoadFailure failure = {0};
    ASTNode *program = import_resolver_load_program_sources(
        source_path, &failure, NULL, NULL);

    if (error_message != NULL) {
        *error_message = failure.message;
        failure.message = NULL;
    }
    pgy_source_load_failure_dispose(&failure);
    return program;
}

ASTNode *
import_resolver_load_program_with_snapshot(const char *source_path,
                                           PgySourceLoadFailure *failure,
                                           ImportSourceSnapshot *snapshot)
{
    return import_resolver_load_program_sources(
        source_path, failure, snapshot, NULL);
}

ASTNode *
import_resolver_load_program_from_snapshot(
    const char *source_path, const ImportSourceSnapshot *snapshot,
    PgySourceLoadFailure *failure)
{
    return import_resolver_load_program_sources(
        source_path, failure, NULL, snapshot);
}
