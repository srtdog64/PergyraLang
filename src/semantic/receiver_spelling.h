#ifndef PGY_RECEIVER_SPELLING_H
#define PGY_RECEIVER_SPELLING_H

#include "../parser/ast.h"

/*
 * In a method of a class, subject, struct or object, a bare field name and a
 * bare call of a sibling method mean `self.field` and `self.Method(..)`. This
 * spells them that way before the check, so one place has one spelling: an
 * `inout self` receiver is written back from it, and a parameter, local, loop
 * variable or match payload of the same name stays what it is. False when out
 * of memory.
 */
bool semantic_spell_receivers(ASTNode *program);

#endif
