#ifndef PGY_MIR_VALUE_RELEASE_H
#define PGY_MIR_VALUE_RELEASE_H

#include "../mir.h"

/* Plan, for every local value that owns Array storage, where that storage
 * is released, and record each release as a cleanup edge both backends
 * read. Run once, after dead code is gone. */
bool mir_plan_value_releases(MIRProgram *mir, char **error);

/* Derive the plan again from the finished routine and compare. */
bool mir_validate_value_releases(const MIRRoutine *routine, char **error);

/* Whether this release belongs to this plan, by the release it carries. */
bool mir_value_release_planned(const MIRInstruction *inst);

void mir_value_copies_begin(MIRValueCopies *copies, const MIRInstruction *inst);

/* The type of the value the emission of `node` has to copy, or NULL. The
 * emission of the value itself then asks for the same node again. */
const char *mir_value_copies_take(MIRValueCopies *copies, const ASTNode *node);

/* The slot the value of `node` has to wait in, or NULL. */
const MIRValueTemp *mir_value_temp_take(MIRValueCopies *copies, const ASTNode *node);

/* The row of a value that waits in a slot, or NULL. */
const MIRValueTemp *mir_value_temp_of(const MIRValueCopies *copies, const ASTNode *node);

/* The next row that empties a place after `node`, or NULL. `at` starts at 0. */
const MIRValueGive *mir_value_give_take(MIRValueCopies *copies, const ASTNode *node, size_t *at);

/* What `node` hands on without the copy it asks for, or else `node`. */
ASTNode *mir_value_spared(MIRValueCopies *copies, ASTNode *node);

/* The argument is evaluated after the others of its call. */
bool mir_value_give_is_late(const MIRValueCopies *copies, const ASTNode *argument);

bool mir_value_copies_done(const MIRValueCopies *copies);

/* The type of what `call` takes out of an Array and the instruction then
 * releases, or NULL when it is no such change. */
const char *mir_value_change_released(const MIRInstruction *inst, const ASTNode *call);

#endif
