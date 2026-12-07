/* Declarations shared by import_resolver.c, import_resolver_program_load.c. */

#ifndef PGY_IMPORT_RESOLVER_SHARED_H
#define PGY_IMPORT_RESOLVER_SHARED_H

/*
 * Copyright (c) 2025 Pergyra Language Project
 * All rights reserved.
 */

#include "import_resolver.h"
#include "import_resolver_internal.h"

#include <ctype.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../common/string_compat.h"
#include "../lexer/lexer.h"
#include "../parser/ast_analysis.h"
#include "../parser/parser.h"
#include "module_normalizer.h"
#include "path_utils.h"

/* read_file_text, path_dirname_dup, path_join_dup are now in path_utils.h */
#define read_file_text path_read_file

void
pgy_source_load_failure_dispose(PgySourceLoadFailure *failure);
void
import_resolver_set_error(PgySourceLoadFailure *failure, const char *fmt, ...);
void
import_resolver_set_parser_failure(PgySourceLoadFailure *failure, ParserFailureSite site,
                   const char *fmt, ...);
void
import_resolver_destroy_source_snapshot(ImportSourceSnapshot *snapshot);
char *
import_resolver_snapshot_path_dup(const ImportSourceSnapshot *snapshot,
                                  const char *path);
char *
import_resolver_snapshot_stdlib_path_dup(
    const ImportSourceSnapshot *snapshot, const char *source_path,
    const char *module_name);
ASTNode *
import_resolver_parse_program_file(const char *path, PgySourceLoadFailure *failure,
                   ImportSourceSnapshot *snapshot,
                   const ImportSourceSnapshot *frozen_inputs,
                   bool *frozen_used);

#endif
