#ifndef PGY_MIR_STRING_RESULT_H
#define PGY_MIR_STRING_RESULT_H

#include "mir_program.h"

/* An internal implementation has a trailing release-receipt output. The
 * ordinary ABI and every escaping call keep the original result contract. */
#define PGY_STRING_RECEIPT_IMPL "__pgy_string_result_%u"
uint32_t mir_string_return_map_binding(const MIRRoutine *r, const MIRInstruction *ret);
void mir_plan_string_result_releases(MIRProgram *program);

#endif
