#ifndef PGY_TRANSPILER_ORDERED_OPERAND_H
#define PGY_TRANSPILER_ORDERED_OPERAND_H

#include <stddef.h>

#include "../../parser/ast.h"
#include "transpiler_context.h"

/* One bound operand: the temporary that holds it, and the text that reads
 * it, which goes through that temporary's address for a growing Array. */
typedef struct {
    const ASTNode *node;
    size_t index;
    char storage[44];
    char name[48];
    unsigned uses;
} TranspilerOrderedArgument;

/* The operands a call or a store has already evaluated. `emit_expression`
 * answers their nodes with the temporaries, innermost frame first. */
struct TranspilerOrderedCall {
    struct TranspilerOrderedCall *outer;
    TranspilerOrderedArgument *arguments;
    size_t count;
};

/* Binds each index of `place`, outermost first, checking the arrays above the
 * named element as they are reached. */
bool transpiler_bind_place_indexes(TranspilerCtx *ctx,
                                   struct TranspilerOrderedCall *frame,
                                   CodeBuf *steps, ASTNode *place);

#endif /* PGY_TRANSPILER_ORDERED_OPERAND_H */
