#ifndef PGY_INTENT_USING_FACT_H
#define PGY_INTENT_USING_FACT_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include "../parser/ast_types.h"

struct SemanticContext;
struct SemanticResult;
typedef struct PgyUsingSnapshot PgyUsingSnapshot;
/* Source-order dependencies of a checked ordinary intent snapshot. The
 * portable revision is their exact value sequence, never a pointer. */
typedef struct {
    uint32_t id;
    int kind;
    size_t value;
    const char *text;
} PgyUsingDependency;

bool pgy_using_explicit_scope(const PgyUsingSnapshot *);
bool pgy_using_same_epoch(const PgyUsingSnapshot *, const PgyUsingSnapshot *);
size_t pgy_using_dependency_count(const PgyUsingSnapshot *);
bool pgy_using_dependency(const PgyUsingSnapshot *, size_t, PgyUsingDependency *);


/* One row per ordinary intent step. Only EXPLICIT_ZONE_READ carries a
 * resource event (single using role, before transfer). No scope certificate. */
typedef enum {
    PGY_USING_NONE,
    PGY_USING_DERIVED_WHERE,
    PGY_USING_DERIVED_TRANSFER,
    PGY_USING_VALUE,
    PGY_USING_OTHER,
    PGY_USING_EXPLICIT_ZONE_READ
} PgyIntentUsingKind;

typedef struct {
    uint32_t intent_id, step_id;
    uint32_t program_id;
    size_t participant_count;
    size_t step_index, step_count;
    PgyIntentUsingKind kind;
    uint32_t expression_id, participant_decl_id, zone_decl_id;
    size_t participant_index; /* SIZE_MAX outside the read family */
} PgyIntentUsingFact;

/* Ordered, checked ordinary involves declarations. Values are a separate
 * binding family. A non-zone never contributes a zone retirement. */
typedef enum { PGY_INVOLVES_NONZONE = 1, PGY_INVOLVES_ZONE } PgyParticipantClass;
typedef struct {
    uint32_t program_id, intent_id, declaration_id, type_ref_id;
    size_t ordinal;
    PgyParticipantClass classification;
    uint32_t target_decl_id; /* required for a zone, zero for non-nominal */
    const ASTNode *target; /* borrowed source epoch, never serialized */
} PgyIntentParticipant;

const PgyIntentParticipant *pgy_using_participant(const PgyUsingSnapshot *,
                                                  uint32_t intent_id, size_t ordinal);
bool intent_record_using(struct SemanticContext *, ASTNode *, ASTNode *,
                         size_t, size_t, ASTNode *, ASTNode *);
PgyUsingSnapshot *pgy_using_seal(ASTNode *, const struct SemanticContext *);
void pgy_using_drop(PgyUsingSnapshot *);
bool pgy_using_current(const PgyUsingSnapshot *, const ASTNode *);
bool pgy_using_same(const PgyIntentUsingFact *, const PgyIntentUsingFact *);
const PgyIntentUsingFact *pgy_using_rows(const PgyUsingSnapshot *, size_t *);
PgyUsingSnapshot *pgy_using_clone_checked(const struct SemanticResult *);
PgyUsingSnapshot *pgy_using_clone_current(const PgyUsingSnapshot *, const ASTNode *);
bool pgy_using_semantic_current(const struct SemanticResult *);
bool pgy_using_snapshots_match(const PgyUsingSnapshot *, const PgyUsingSnapshot *,
                               const ASTNode *);

#endif
