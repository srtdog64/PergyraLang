#ifndef PERGYRA_AIR_EVIDENCE_CERTIFICATE_H
#define PERGYRA_AIR_EVIDENCE_CERTIFICATE_H

#include <stdbool.h>
#include <stdint.h>

#include "../air.h"
#include "air_verification_handle.h"

/*
 * AIR is the owner of evidence completeness and drift disposition.  The
 * projection planner may consume only this certificate, never reconstructing
 * evidence from AST/HIR/MIR strings in the backend.
 */
#define PGY_AIR_EVIDENCE_CERTIFICATE_SCHEMA "pgy.air.certificate.v1"

uint64_t pgy_air_evidence_certificate_fingerprint(const AIRProgram *air);

bool pgy_air_evidence_certificate_issue(AIRProgram *air,
                                         const char **error_out);

bool pgy_air_evidence_certificate_ready(const AIRProgram *air,
                                        const char **error_out);

/* Optional, exact native section. Caller owns the exported copy. Untrusted
 * input is diagnostic only without a live source and semantic authority. */
struct SemanticResult;
uint8_t *pgy_air_intent_export(const AIRProgram *, const MIRProgram *,
                               const struct SemanticResult *, size_t *);
bool pgy_air_intent_admit(const AIRProgram *, const MIRProgram *,
                          const struct SemanticResult *, const uint8_t *, size_t);

#endif /* PERGYRA_AIR_EVIDENCE_CERTIFICATE_H */
