#ifndef PGY_MIR_INTENT_EVENTS_H
#define PGY_MIR_INTENT_EVENTS_H
#include "../mir.h"

/* Also checked when AIR binds/rechecks a source-backed MIR graph. */
bool mir_intent_events_current(const MIRProgram *);
#endif
