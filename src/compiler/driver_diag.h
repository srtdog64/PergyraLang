#ifndef PGY_DRIVER_DIAG_H
#define PGY_DRIVER_DIAG_H

#include <stdbool.h>
#include <stdint.h>
#include "air.h"
#include "driver_app.h"

/* Report one stage failure. code (a static catalog code or NULL) and the
 * source position (line 0 = none) come from the failing owner as data; the
 * message text is never read back for identity. */
void driver_emit_stage_fail(const DriverFlags *flags,
                            const char *stage,
                            const char *code,
                            uint32_t line,
                            uint32_t column,
                            const char *description,
                            const char *detail);
void driver_emit_air_drift_fail(const DriverFlags *flags, const AIRProgram *air);
/* Routing hints are a lookup by catalog code only. */
const char *driver_diag_cause_from_code(const char *code);
const char *driver_diag_fix_from_code(const char *code);
int driver_emit_uninstalled_self_host_request_fail(const DriverFlags *flags);

#endif /* PGY_DRIVER_DIAG_H */
