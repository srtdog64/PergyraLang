#ifndef PERGYRA_TRANSPILER_RELEASE_VALUE_EMIT_H
#define PERGYRA_TRANSPILER_RELEASE_VALUE_EMIT_H

#include "../transpiler.h"

/* The C function that releases all storage of a value of this type, given
 * its address. A record gets one of its own at first use. NULL: the type has
 * no release, and the backend error says so. */
const char *transpiler_release_value_fn(TranspilerCtx *ctx, const char *type_name);

/* The slots of the routine for values no name takes. */
bool transpiler_declare_value_slots(TranspilerCtx *ctx, const MIRRoutine *routine);

/* Release what waited for the end of this instruction. */
bool transpiler_release_value_temps(TranspilerCtx *ctx, CodeBuf *out, const MIRInstruction *inst);

#endif
