#ifndef PGY_HIR_NOMINAL_LAYER_CAPACITY_H
#define PGY_HIR_NOMINAL_LAYER_CAPACITY_H
#include "../hir.h"
struct SemanticResult;
bool hir_nominal_layer_capacity_attach(HIRProgram *hir,
    const struct SemanticResult *semantic, char **error_message);
bool hir_nominal_layer_capacity_current(const HIRProgram *hir,
    const struct SemanticResult *semantic, char **error_message);
#endif
