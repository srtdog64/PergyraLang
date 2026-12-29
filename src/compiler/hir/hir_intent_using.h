#ifndef PGY_HIR_INTENT_USING_H
#define PGY_HIR_INTENT_USING_H
#include "../hir.h"

bool hir_intent_using_attach(HIRProgram *, const struct SemanticResult *);
bool hir_intent_using_current(const HIRProgram *, const ASTNode *);
#endif
