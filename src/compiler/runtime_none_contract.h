/*
 * Copyright (c) 2025 Pergyra Language Project
 * All rights reserved.
 */

#ifndef PGY_RUNTIME_NONE_CONTRACT_H
#define PGY_RUNTIME_NONE_CONTRACT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "parser/ast.h"

/* A false return is always PGY_DRIVER_RUNTIME_NONE_UNSUPPORTED. line_out and
 * column_out (may be NULL) receive the rejected surface's position, 0 when
 * the scan has none; message receives the human text. */
bool runtime_none_validate_ast(const ASTNode *ast, char *message, size_t message_size,
                               uint32_t *line_out, uint32_t *column_out);

#endif /* PGY_RUNTIME_NONE_CONTRACT_H */
