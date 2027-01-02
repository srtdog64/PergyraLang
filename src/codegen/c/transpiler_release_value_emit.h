#ifndef PERGYRA_TRANSPILER_RELEASE_VALUE_EMIT_H
#define PERGYRA_TRANSPILER_RELEASE_VALUE_EMIT_H

#include "../transpiler.h"

/* The C function that releases all storage of a value of this type, given
 * its address. A record gets one of its own at first use. NULL: the type has
 * no release, and the backend error says so. */
const char *transpiler_release_value_fn(TranspilerCtx *ctx, const char *type_name);

/* Take something out of the Array at the place `array`, and give it to
 * `release` once the change is done. `change` is the runtime call without its
 * arguments, and `at` and `element` are NULL for a pop. */
char *transpiler_release_array_part(const char *release, const char *change, const char *array,
                                    const char *at, const char *element);

/* Method bodies are written before the other late declarations, so the
 * releases they call are written first: those of the methods of `owner`, or
 * of every method. Until all types are laid out, zones and worlds wait. */
bool transpiler_define_method_releases(TranspilerCtx *ctx, const char *owner, bool all);

/* The slots of the routine for values no name takes. */
bool transpiler_declare_value_slots(TranspilerCtx *ctx, const MIRRoutine *routine);

/* The copies the top of this block makes of what a loop or a case names. */
char *transpiler_value_element_name(const MIRValueElement *element);
bool transpiler_copy_value_elements(TranspilerCtx *ctx, CodeBuf *out, const MIRRoutine *routine, size_t block);

/* Release what waited for the end of this instruction. */
bool transpiler_release_value_temps(TranspilerCtx *ctx, CodeBuf *out, const MIRInstruction *inst);

#endif
