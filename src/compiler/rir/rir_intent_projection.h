#ifndef PGY_RIR_INTENT_PROJECTION_H
#define PGY_RIR_INTENT_PROJECTION_H
#include "../rir.h"

/* Join checked ordinary READ events to the actual DIR graph at both consumers. */
bool rir_intent_projection_current(const RIRProgram *, const HIRProgram *,
                                   const DIRProgram *, const struct SemanticResult *);

/* Per-participant obligations are not per-step reads. */
typedef struct {
    uint32_t intent_id, participant_id, zone_id;
    size_t participant_index;
    const ASTNode *participant;
} RIRIntentCleanup;

typedef struct RIRIntentReceipt RIRIntentReceipt;
RIRIntentReceipt *rir_intent_receipt_create(const RIRProgram *, const HIRProgram *,
                                             const DIRProgram *);
void rir_intent_receipt_destroy(RIRIntentReceipt *);
const PgyUsingSnapshot *rir_intent_snapshot(const RIRIntentReceipt *);
const RIRIntentCleanup *rir_intent_cleanups(const RIRIntentReceipt *, size_t *);
bool rir_intent_receipts_match(const RIRIntentReceipt *, const RIRIntentReceipt *,
                                const ASTNode *);
#endif
