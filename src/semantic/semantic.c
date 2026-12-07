#include "semantic_shared.h"

static bool
semantic_loaded_modules_append(char ***module_names,
                               size_t *count,
                               size_t *capacity,
                               const char *module_name)
{
    char **grown;
    size_t new_capacity;
    char *copy;

    if (module_names == NULL || count == NULL || capacity == NULL
        || module_name == NULL) {
        return false;
    }

    if (*count >= *capacity) {
        if (*capacity == 0) {
            new_capacity = 8;
        } else {
            if (*capacity > SIZE_MAX / 2)
                return false;
            new_capacity = *capacity * 2;
        }
        if (new_capacity > SIZE_MAX / sizeof(char *)) {
            return false;
        }
        grown = realloc(*module_names, sizeof(char *) * new_capacity);
        if (grown == NULL)
            return false;
        *module_names = grown;
        *capacity = new_capacity;
    }

    copy = pergyra_strdup(module_name);
    if (copy == NULL)
        return false;
    (*module_names)[(*count)++] = copy;
    return true;
}

static bool
semantic_program_has_module_name(char **module_names, size_t module_count,
                                 const char *module_name)
{
    for (size_t i = 0; i < module_count; i++) {
        if (module_names[i] != NULL && module_name != NULL
            && strcmp(module_names[i], module_name) == 0) {
            return true;
        }
    }

    return false;
}

/* Loads the stdlib modules named by `use` in an AST that did not pass
 * through the module loader (the driver's loader splices every `use` before
 * semantic analysis). An unknown name is the type checker's refusal; a known
 * module that cannot be loaded or appended is a module_load refusal at its
 * `use`, never a silent drop. */
void
semantic_preload_stdlib_uses(ASTNode *ast, SemanticContext *ctx)
{
    char  **loaded_modules = NULL;
    size_t  loaded_count = 0;
    size_t  loaded_capacity = 0;
    PgyArena path_arena;

    if (ast == NULL || ast->type != AST_PROGRAM)
        return;

    /* Per-pass scratch arena for module path assembly.  Each iteration's
     * path string is short-lived and never escapes: it is consumed by
     * import_resolver_load_program and then unused.  Using a function-local
     * arena batches the allocations and removes N malloc/free pairs. */
    pgy_arena_init_named(&path_arena, 0, "semantic-path-scratch");

    for (size_t i = 0; i < ast_program_statement_count(ast); i++) {
        ASTNode *stmt = ast_program_statement(ast, i);
        char *module_path = NULL;
        ASTNode *loaded = NULL;
        char *error_message = NULL;

        if (stmt == NULL || stmt->type != AST_USE_DECL
            || ast_use_module_name(stmt) == NULL) {
            continue;
        }

        if (!semantic_is_known_stdlib_use_module(ast_use_module_name(stmt))
            || semantic_program_has_module_name(loaded_modules, loaded_count,
                ast_use_module_name(stmt))) {
            continue;
        }

        module_path = pgy_arena_fmt(&path_arena, "%s/stdlib/%s.pgy",
            PGY_PROJECT_ROOT, ast_use_module_name(stmt));
        /* module_path is arena-owned: no free here. */
        loaded = module_path != NULL
            ? import_resolver_load_program(module_path, &error_message) : NULL;
        if (loaded == NULL || loaded->type != AST_PROGRAM) {
            semantic_error_with_hints(ctx, NULL,
                PGY_CAUSE_MODULE_LOAD_STDLIB_USE_UNRESOLVED, NULL, stmt,
                "cannot load stdlib module '%s': %s",
                ast_use_module_name(stmt),
                error_message != NULL ? error_message : "out of memory");
            free(error_message);
            ast_destroy(loaded);
            continue;
        }
        free(error_message);

        (void)semantic_loaded_modules_append(&loaded_modules,
                                             &loaded_count,
                                             &loaded_capacity,
                                             ast_use_module_name(stmt));

        for (size_t j = 0; j < ast_program_statement_count(loaded); j++) {
            ASTNode *imported_stmt = ast_program_statement(loaded, j);
            bool explicit_private = false;

            if (imported_stmt == NULL
                || imported_stmt->type == AST_IMPORT_DECL
                || imported_stmt->type == AST_USE_DECL) {
                continue;
            }

            explicit_private = imported_stmt->has_explicit_access
                && (imported_stmt->access == ACCESS_PRIVATE
                    || imported_stmt->access == ACCESS_PROTECTED);
            imported_stmt->is_exported = !explicit_private;

            if (!ast_program_append_statement(ast, imported_stmt)) {
                semantic_error_with_hints(ctx, NULL,
                    PGY_CAUSE_MODULE_LOAD_STDLIB_USE_UNRESOLVED, NULL, stmt,
                    "cannot append stdlib module '%s'",
                    ast_use_module_name(stmt));
                break;
            }
            (void)ast_program_detach_statement(loaded, j);
        }

        ast_destroy(loaded);
    }

    for (size_t i = 0; i < loaded_count; i++)
        free(loaded_modules[i]);
    free(loaded_modules);
    pgy_arena_set_last_consumer(&path_arena, "semantic-import-resolution");
    pgy_arena_set_release_point(&path_arena, "semantic-import-resolution-end");
    pgy_arena_destroy(&path_arena);
}

void
semantic_run_legacy_slot_resource_analysis(ASTNode *ast, SemanticContext *ctx)
{
    SlotAnalyzer *sa;

    if (ctx == NULL || ctx->has_error)
        return;

    /*
     * Domain-lifecycle analysis (N-state engine). Consumes parser-owned
     * AST_LIFECYCLE_DECL nodes; lifecycle-free programs remain a no-op.
     */
    if (!lifecycle_analyze_program(ast, ctx))
        return;

    /*
     * Compatibility seam: CFG/MIR owns beta body-safety truth. The legacy
     * slot analyzer remains here only for conservative slot escape/leak
     * provenance until those warnings are fully backed by CFG/MIR facts.
     */
    sa = slot_analyzer_create(ctx);
    if (sa != NULL) {
        if (!slot_analyze_program(ast, sa) && !ctx->has_error) {
            semantic_error(ctx, ast,
                "Slot resource-boundary analysis failed before it could "
                "produce a specific diagnostic");
        }
        slot_analyzer_destroy(sa);
        return;
    }

    semantic_error(ctx, ast,
        "Slot resource-boundary analysis could not allocate state");
}

bool
semantic_snapshot_lifecycle_state_spaces(SemanticResult *result)
{
    int count;

    if (result == NULL)
        return false;

    count = lc_registry_count();
    if (count <= 0)
        return true;

    result->lifecycle_state_spaces =
        (LcSpec *)calloc((size_t)count, sizeof(LcSpec));
    if (result->lifecycle_state_spaces == NULL)
        return false;

    result->lifecycle_state_space_count = (size_t)count;
    for (int i = 0; i < count; i++) {
        const LcSpec *src = lc_registry_at(i);
        LcSpec *dst = &result->lifecycle_state_spaces[i];
        if (src == NULL)
            return false;

        *dst = *src;
        for (int s = 0; s < dst->state_count && s < LC_MAX_STATES; s++)
            dst->state_names[s] = dst->state_buf[s];
        for (int o = 0; o < dst->op_count && o < LC_MAX_OPS; o++)
            dst->op_names[o] = dst->op_buf[o];
    }
    return true;
}

SemanticResult *
semantic_analyze(ASTNode *ast)
{
    /* Default: no advisories. Batch/CI compiles pay zero cost (docs/140). */
    return semantic_analyze_ex(ast, false);
}

/* PGY_DEBUG_SEMANTIC_TIMING: the one-level-down sibling of
 * PGY_DEBUG_PIPELINE_TIMING (which itself sits above PGY_DEBUG_MIR_TIMING).
 * The semantic stage must answer "which pass did the time go to" without a
 * debugger. clock() is wallclock on Windows MSVCRT, matching mir.c. */
double
semantic_timing_now(void)
{
    return (double)clock() / (double)CLOCKS_PER_SEC;
}

SemanticResult *
semantic_analyze_ex(ASTNode *ast, bool emit_advisories)
{
    return semantic_analyze_landed(ast, emit_advisories, NULL, NULL, 0,
        NULL, 0);
}

SemanticResult *
semantic_analyze_with_landings(ASTNode *ast, const uint32_t *landings,
    const PgyStringStoreLandingKind *landing_kinds, size_t landing_count,
    const uint32_t *copies, size_t copy_count)
{
    return semantic_analyze_landed(ast, false, landings, landing_kinds,
        landing_count, copies, copy_count);
}
