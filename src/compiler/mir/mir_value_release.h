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

#endif
