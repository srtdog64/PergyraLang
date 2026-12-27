#ifndef PGY_CALLABLE_OCCURRENCE_RECEIPT_H
#define PGY_CALLABLE_OCCURRENCE_RECEIPT_H

#include "type_system.h"

typedef struct SemanticContext SemanticContext;
typedef struct SemanticResult SemanticResult;
typedef struct PgyCallableOccurrenceSnapshot PgyCallableOccurrenceSnapshot;

typedef enum {
    PGY_CALLABLE_RECEIPT_ABSENT,
    PGY_CALLABLE_RECEIPT_CURRENT,
    PGY_CALLABLE_RECEIPT_UNSUPPORTED,
    PGY_CALLABLE_RECEIPT_INVALID
} PgyCallableReceiptStatus;

/* Scoped slice: plain builtin scalar/function-valued identifier and checked
 * identifier-call occurrences. Unsupported typed shapes remain outside it. */
bool semantic_callable_occurrence_snapshot_take(
    SemanticContext *ctx, const TypeRegistry *registry,
    PgyCallableOccurrenceSnapshot **out);
void semantic_callable_occurrence_snapshot_destroy(PgyCallableOccurrenceSnapshot *snapshot);
bool semantic_callable_occurrence_snapshot_current(const SemanticResult *sem);
PgyCallableReceiptStatus semantic_callable_occurrence_query(
    const SemanticResult *sem, const ASTNode *caller, const ASTNode *value,
    const Type **type);

/* Render only the already-validated typed builtin/function tree. This is an
 * ABI/display projection, not an admission from type spelling. */
char *semantic_callable_receipt_type_name(const Type *type);
#endif
