#include "import_resolver_shared.h"

const char *
pgy_source_load_stage_name(PgySourceLoadStage stage)
{
    switch (stage) {
    case PGY_SOURCE_LOAD_STAGE_LEX:
        return "lex";
    case PGY_SOURCE_LOAD_STAGE_PARSE:
        return "parse";
    case PGY_SOURCE_LOAD_STAGE_MODULE_LOAD:
        return "module_load";
    }
    return "module_load";
}

void
pgy_source_load_failure_dispose(PgySourceLoadFailure *failure)
{
    if (failure == NULL)
        return;
    free(failure->message);
    memset(failure, 0, sizeof(*failure));
}

static void
import_resolver_set_failure_v(PgySourceLoadFailure *failure, ParserFailureSite site,
              const char *fmt, va_list args)
{
    /* Heap-exact: these messages nest a full parser diagnostic inside a
     * module path, so a fixed buffer would silently drop the tail of the
     * very thing the reader needs. NULL only on OOM, which every caller
     * already renders as its own generic fallback. */
    char *formatted = pergyra_strdup_vprintf(fmt, args);

    free(failure->message);
    failure->message = formatted;
    failure->stage = site.kind == PARSER_FAILURE_LEXICAL
        ? PGY_SOURCE_LOAD_STAGE_LEX
        : (site.kind == PARSER_FAILURE_SYNTAX ? PGY_SOURCE_LOAD_STAGE_PARSE
                                              : PGY_SOURCE_LOAD_STAGE_MODULE_LOAD);
    failure->code = site.code;
    failure->line = site.line;
    failure->column = site.column;
}

/* A refusal owned by the module loader itself: no catalog code and no
 * source position. */
void
import_resolver_set_error(PgySourceLoadFailure *failure, const char *fmt, ...)
{
    ParserFailureSite loader = {PARSER_FAILURE_NONE, NULL, NULL, NULL, 0, 0};
    va_list args;

    if (failure == NULL)
        return;
    va_start(args, fmt);
    import_resolver_set_failure_v(failure, loader, fmt, args);
    va_end(args);
}

/* A refusal owned by the lexer or parser: its typed first error. */
void
import_resolver_set_parser_failure(PgySourceLoadFailure *failure, ParserFailureSite site,
                   const char *fmt, ...)
{
    va_list args;

    if (failure == NULL)
        return;
    va_start(args, fmt);
    import_resolver_set_failure_v(failure, site, fmt, args);
    va_end(args);
}

void
import_resolver_destroy_source_snapshot(ImportSourceSnapshot *snapshot)
{
    if (snapshot == NULL)
        return;
    for (size_t i = 0; i < snapshot->count; i++) {
        free(snapshot->rows[i].canonical_path);
        free(snapshot->rows[i].text);
    }
    free(snapshot->rows);
    *snapshot = (ImportSourceSnapshot){0};
}

static bool
import_resolver_retain_source(ImportSourceSnapshot *snapshot,
                             const char *path, char *source)
{
    if (snapshot->count == snapshot->capacity) {
        size_t capacity = snapshot->capacity == 0 ? 4 : snapshot->capacity;
        if (snapshot->capacity != 0 && capacity > SIZE_MAX / 2)
            return false;
        if (snapshot->capacity != 0)
            capacity *= 2;
        if (capacity > SIZE_MAX / sizeof(*snapshot->rows))
            return false;
        ImportSourceInput *rows = realloc(snapshot->rows, capacity * sizeof(*rows));
        if (rows == NULL)
            return false;
        snapshot->rows = rows;
        snapshot->capacity = capacity;
    }
    char *canonical_path = pergyra_strdup(path);
    if (canonical_path == NULL)
        return false;
    snapshot->rows[snapshot->count++] = (ImportSourceInput){canonical_path, source};
    return true;
}

static bool
import_resolver_path_separator(char c)
{
    return c == '/' || c == '\\';
}

/* Frozen-input replay must not consult the live filesystem merely to
 * canonicalize a path it already owns. Collapse only lexical separators and
 * dot segments, then resolve to the exact retained canonical spelling. */
static char *
import_resolver_lexical_path_dup(const char *path)
{
    size_t length;
    size_t input = 0;
    size_t output = 0;
    size_t segment_count = 0;
    size_t *segment_starts = NULL;
    char *normalized = NULL;
    bool absolute = false;

    if (path == NULL)
        return NULL;
    length = strlen(path);
    if (length > SIZE_MAX - 2
        || length + 1 > SIZE_MAX / sizeof(*segment_starts))
        return NULL;
    normalized = malloc(length + 2);
    segment_starts = malloc((length + 1) * sizeof(*segment_starts));
    if (normalized == NULL || segment_starts == NULL)
        goto fail;

    if (length >= 2 && isalpha((unsigned char)path[0]) && path[1] == ':') {
        normalized[output++] = path[0];
        normalized[output++] = ':';
        input = 2;
        if (input < length && import_resolver_path_separator(path[input])) {
            normalized[output++] = '/';
            absolute = true;
            while (input < length
                && import_resolver_path_separator(path[input])) input++;
        }
    } else if (length >= 2 && import_resolver_path_separator(path[0])
        && import_resolver_path_separator(path[1])) {
        normalized[output++] = '/';
        normalized[output++] = '/';
        absolute = true;
        input = 2;
        while (input < length
            && import_resolver_path_separator(path[input])) input++;
    } else if (length != 0 && import_resolver_path_separator(path[0])) {
        normalized[output++] = '/';
        absolute = true;
        while (input < length
            && import_resolver_path_separator(path[input])) input++;
    }
    while (input < length) {
        size_t start = input;
        size_t rollback;
        while (input < length
            && !import_resolver_path_separator(path[input])) input++;
        size_t part_length = input - start;
        while (input < length
            && import_resolver_path_separator(path[input])) input++;
        if (part_length == 0
            || (part_length == 1 && path[start] == '.'))
            continue;
        if (part_length == 2 && path[start] == '.' && path[start + 1] == '.') {
            if (segment_count != 0) {
                output = segment_starts[--segment_count];
                continue;
            }
            if (absolute)
                continue;
        }
        rollback = output;
        if (output != 0 && normalized[output - 1] != '/'
            && !(output == 2 && normalized[1] == ':'))
            normalized[output++] = '/';
        segment_starts[segment_count++] = rollback;
        memcpy(normalized + output, path + start, part_length);
        output += part_length;
    }
    if (output == 0) normalized[output++] = '.';
    normalized[output] = '\0';
#ifndef _WIN32
    if (output >= 7 && strncmp(normalized, "/mnt/", 5) == 0
        && isalpha((unsigned char)normalized[5]) && normalized[6] == '/') {
        for (size_t i = 0; i < output; i++)
            normalized[i] = (char)tolower((unsigned char)normalized[i]);
    }
#endif
    free(segment_starts);
    return normalized;

fail:
    free(segment_starts);
    free(normalized);
    return NULL;
}

static bool
import_resolver_snapshot_path_equal(const char *left, const char *right)
{
    if (left == NULL || right == NULL)
        return false;
#ifdef _WIN32
    while (*left != '\0' && *right != '\0') {
        if (tolower((unsigned char)*left)
            != tolower((unsigned char)*right)) return false;
        left++;
        right++;
    }
    return *left == *right;
#else
    return strcmp(left, right) == 0;
#endif
}

char *
import_resolver_snapshot_path_dup(const ImportSourceSnapshot *snapshot,
                                  const char *path)
{
    char *normalized = import_resolver_lexical_path_dup(path);
    const char *match = NULL;

    if (normalized == NULL || snapshot == NULL || snapshot->rows == NULL
        || snapshot->count == 0 || snapshot->capacity < snapshot->count)
        goto done;
    for (size_t i = 0; i < snapshot->count; i++) {
        const char *candidate = snapshot->rows[i].canonical_path;
        if (!import_resolver_snapshot_path_equal(normalized, candidate))
            continue;
        if (match != NULL) {
            match = NULL;
            goto done;
        }
        match = candidate;
    }

done:
    free(normalized);
    return match != NULL ? pergyra_strdup(match) : NULL;
}

char *
import_resolver_snapshot_stdlib_path_dup(
    const ImportSourceSnapshot *snapshot, const char *source_path,
    const char *module_name)
{
    char *search_dir = NULL;
    char *module_file = NULL;
    char *resolved = NULL;

    if (snapshot == NULL || source_path == NULL || module_name == NULL)
        return NULL;
    search_dir = path_dirname_dup(source_path);
    if (strlen(module_name) > SIZE_MAX - 5)
        goto done;
    module_file = malloc(strlen(module_name) + 5);
    if (search_dir == NULL || module_file == NULL)
        goto done;
    snprintf(module_file, strlen(module_name) + 5, "%s.pgy", module_name);

    while (search_dir != NULL) {
        char *stdlib_dir = path_join_dup(search_dir, "stdlib");
        char *candidate = stdlib_dir != NULL
            ? path_join_dup(stdlib_dir, module_file) : NULL;
        char *parent = NULL;
        free(stdlib_dir);
        if (candidate != NULL)
            resolved = import_resolver_snapshot_path_dup(snapshot, candidate);
        free(candidate);
        if (resolved != NULL)
            break;
        parent = path_dirname_dup(search_dir);
        if (parent == NULL || strcmp(parent, search_dir) == 0) {
            free(parent);
            break;
        }
        free(search_dir);
        search_dir = parent;
    }

done:
    free(search_dir);
    free(module_file);
    return resolved;
}

static bool
import_resolver_snapshot_source(const ImportSourceSnapshot *snapshot,
                                const char *path,
                                bool *used,
                                const char **source)
{
    size_t match = SIZE_MAX;

    if (source == NULL)
        return false;
    *source = NULL;
    if (snapshot == NULL || snapshot->rows == NULL || snapshot->count == 0
        || snapshot->capacity < snapshot->count || path == NULL)
        return false;
    for (size_t i = 0; i < snapshot->count; i++) {
        const ImportSourceInput *row = &snapshot->rows[i];
        if (row->canonical_path == NULL || row->text == NULL)
            return false;
        if (strcmp(row->canonical_path, path) != 0)
            continue;
        if (match != SIZE_MAX)
            return false;
        match = i;
    }
    if (match == SIZE_MAX || used == NULL || used[match])
        return false;
    used[match] = true;
    *source = snapshot->rows[match].text;
    return true;
}

ASTNode *
import_resolver_parse_program_file(const char *path, PgySourceLoadFailure *failure,
                   ImportSourceSnapshot *snapshot,
                   const ImportSourceSnapshot *frozen_inputs,
                   bool *frozen_used)
{
    char *owned_source = NULL;
    const char *source = NULL;
    if (frozen_inputs != NULL) {
        if (!import_resolver_snapshot_source(
                frozen_inputs, path, frozen_used, &source)) {
            import_resolver_set_error(failure,
                "source input snapshot has no unique unused entry for '%s'",
                path);
            return NULL;
        }
    } else {
        owned_source = read_file_text(path);
        source = owned_source;
    }
    if (source == NULL) {
        import_resolver_set_error(failure, "cannot open '%s'", path);
        return NULL;
    }

    Lexer *lexer = lexer_create(source);
    Parser *parser = lexer != NULL ? parser_create(lexer) : NULL;
    ASTNode *ast = NULL;

    if (lexer == NULL || parser == NULL) {
        import_resolver_set_error(failure, "out of memory while loading '%s'", path);
        goto cleanup;
    }
    parser->source_path = path;

    ast = parser_parse_program_for_module_composition(parser);
    if (parser_has_error(parser)) {
        import_resolver_set_parser_failure(failure, parser_get_error_site(parser),
                           "parse error in '%s': %s",
                           path, parser_get_error(parser));
        ast_destroy(ast);
        ast = NULL;
    }
    if (ast != NULL && snapshot != NULL) {
        if (owned_source != NULL
            && import_resolver_retain_source(snapshot, path, owned_source)) {
            owned_source = NULL;
        } else {
            import_resolver_set_error(failure, "out of memory retaining source input '%s'", path);
            ast_destroy(ast);
            ast = NULL;
        }
    }

cleanup:
    parser_destroy(parser);
    lexer_destroy(lexer);
    free(owned_source);
    return ast;
}
