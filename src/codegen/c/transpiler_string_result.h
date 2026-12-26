#ifndef PGY_TRANSPILER_STRING_RESULT_H
#define PGY_TRANSPILER_STRING_RESULT_H

#include "../../compiler/mir.h"
#include "../transpiler.h"

bool transpiler_local_release_storage(TranspilerCtx *ctx, const MIRRoutine *routine);
void transpiler_string_result_signature(CodeBuf *out, const MIRRoutine *routine,
    const char *result_type, const char *params, bool definition);
char *transpiler_string_result_call(TranspilerCtx *ctx,
    const MIRRoutine *callee, const MIRStringCall *call, const char *args);

#endif
