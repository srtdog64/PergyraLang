#ifndef PERGYRA_MIR_LOOP_BINDINGS_H
#define PERGYRA_MIR_LOOP_BINDINGS_H

#include "mir_types.h"

/* A structured for body is the dominator subtree rooted at its true
 * successor. The header and exit inherit only the surrounding bindings.
 * Share the enclosing chain between siblings, independent of emission order. */
typedef struct MIRLoopBindings {
    const MIRInstruction *branch; /* Only set on a body entry. */
    const struct MIRLoopBindings *innermost;
    const struct MIRLoopBindings *outer;
    size_t work; /* Traversal queue, then scratch for outer-first queries. */
} MIRLoopBindings;

MIRLoopBindings *mir_loop_bindings_build(const MIRRoutine *routine);
/* Pop map[--depth].work to visit enclosing body entries outermost first. */
size_t mir_loop_bindings_collect(MIRLoopBindings *map, size_t id);

#endif
