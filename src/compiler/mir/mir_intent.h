#ifndef PERGYRA_MIR_INTENT_H
#define PERGYRA_MIR_INTENT_H

#include <stdbool.h>

#include "../mir.h"

#define PGY_MIR_INTENT_CHILD_VERDICT_PHASE "child-intent"

bool mir_append_intent_invalidation_markers(MIRRoutine *routine, MIRBasicBlock *block);
bool mir_intent_capture_signature(MIRRoutine *routine,
                                  const DIRProgram *dir,
                                  char **error_message);
bool mir_append_intent_step_instructions(MIRRoutine *routine,
                                         MIRBasicBlock *block,
                                         const DIRProgram *dir);

#endif
