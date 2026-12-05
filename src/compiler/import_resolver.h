/*
 * Copyright (c) 2025 Pergyra Language Project
 * All rights reserved.
 */

#ifndef PGY_IMPORT_RESOLVER_H
#define PGY_IMPORT_RESOLVER_H

#include <stdint.h>

#include "../parser/ast.h"

typedef struct {
    char *canonical_path;
    char *text;
} ImportSourceInput;

typedef struct {
    ImportSourceInput *rows;
    size_t count;
    size_t capacity;
} ImportSourceSnapshot;

/* Typed refusal of one program load. stage names the owner that refused:
 * the lexer or parser of a source file (its first error), or the module
 * loader itself (open, resolve, cycle, snapshot, composition). code is the
 * catalog code of a lex/parse refusal and NULL for module_load; line and
 * column are the failing token's coordinates, 0 when the owner has none.
 * Consumers route on these fields, never on the message text. */
typedef enum {
    PGY_SOURCE_LOAD_STAGE_MODULE_LOAD = 0,
    PGY_SOURCE_LOAD_STAGE_LEX,
    PGY_SOURCE_LOAD_STAGE_PARSE
} PgySourceLoadStage;

typedef struct {
    PgySourceLoadStage stage;
    const char *code;      /* static catalog code or NULL */
    uint32_t line;
    uint32_t column;
    char *message;         /* owned human text */
} PgySourceLoadFailure;

const char *pgy_source_load_stage_name(PgySourceLoadStage stage);
void pgy_source_load_failure_dispose(PgySourceLoadFailure *failure);

/* Message-only load for callers that report the text alone. */
ASTNode *import_resolver_load_program(const char *source_path, char **error_message);
/* Retain the actual parsed buffers, including modules with no declarations.
 * A successful load transfers them to the initially empty snapshot; failure
 * destroys the partial snapshot. NULL keeps the ordinary load's lifetime. */
ASTNode *import_resolver_load_program_with_snapshot(const char *source_path,
    PgySourceLoadFailure *failure, ImportSourceSnapshot *snapshot);
/* Recompose one program from the exact buffers retained by the initial load.
 * Every retained input must be consumed exactly once; no filesystem fallback
 * is permitted for a missing path. */
ASTNode *import_resolver_load_program_from_snapshot(const char *source_path,
    const ImportSourceSnapshot *snapshot, PgySourceLoadFailure *failure);
void import_resolver_destroy_source_snapshot(ImportSourceSnapshot *snapshot);

#endif /* PGY_IMPORT_RESOLVER_H */
