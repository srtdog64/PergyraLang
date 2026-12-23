#ifndef PGY_AST_TRY_LET_LOWERING_H
#define PGY_AST_TRY_LET_LOWERING_H

#include "ast.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* How a `?` leaves its function when the operand holds no value. */
typedef enum {
    AST_TRY_EXIT_PANIC,        /* no matching wrapper to return */
    AST_TRY_EXIT_NONE,         /* return None */
    AST_TRY_EXIT_SAME_RESULT,  /* return the operand itself */
    AST_TRY_EXIT_REBUILT_ERROR /* return Err(UnwrapErr(operand)) */
} AstTryExit;

typedef struct {
    uint32_t node_id; /* the `?` expression */
    bool is_option;   /* the operand is an Option, else a Result */
    AstTryExit exit;
} AstTryRow;

/*
 * Rewrites every `let x: T = operand?;` whose `?` a row names into
 *
 *     let __pgy_try_N = operand;
 *     if !IsSome(__pgy_try_N) { return None; }   // or IsErr / return Err(..)
 *     let x: T = UnwrapOption(__pgy_try_N);      // or Unwrap
 *
 * so the early exit is an ordinary return. N counts the lowered lets in
 * source order. A `?` elsewhere in an expression stays as it is. Returns false
 * when an allocation failed; the tree may then be partly rewritten.
 */
bool ast_lower_try_lets(ASTNode *root, const AstTryRow *rows, size_t count);

/* True when a row names every `?` of the program. */
bool ast_try_rows_cover(ASTNode *root, const AstTryRow *rows, size_t count);

#endif
