#ifndef PGY_CODEGEN_PLACE_ORDER_H
#define PGY_CODEGEN_PLACE_ORDER_H

#include <stdbool.h>
#include <stddef.h>

#include "../parser/ast.h"

/* An assignment evaluates the indexes of its target from the outside in, then
 * its value, and only then takes the address it stores to. An index above the
 * stored element is checked against its array as it is read. A container
 * builtin reaches its first argument through an address too and takes the same
 * steps with its other arguments. Both native backends ask here when these
 * steps have to be spelled out. */

/* The indexed parts of a target place, outermost first. Returns how many
 * there are and writes up to `capacity` of them; 0 for a target that does not
 * lead back to a name. */
size_t codegen_place_indexed_parts(ASTNode *target, ASTNode **parts,
                                   size_t capacity);

/* Whether an index or the value runs code whose effect the order can show. */
bool codegen_assignment_needs_order(ASTNode *target, ASTNode *value);

/* The first argument of a container builtin that has others, when it is a
 * place inside an array: its address may only be taken after they ran. */
ASTNode *codegen_storage_call_place(ASTNode *call);

/* What an argument evaluates. Ok, Err and Some only wrap their operand, and
 * lower against their parameter or field type, so the operand is ordered. */
ASTNode *codegen_call_operand(ASTNode *arg);

/* An argument with nothing to order. An empty collection literal and None
 * lower only against their parameter or field type. */
bool codegen_call_operand_is_literal(const ASTNode *arg);

#endif /* PGY_CODEGEN_PLACE_ORDER_H */
