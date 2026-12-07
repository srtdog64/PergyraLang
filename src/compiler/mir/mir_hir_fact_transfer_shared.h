/* Declarations shared by mir_hir_fact_transfer.c, mir_hir_flow_fact_copy.c. */

#ifndef PGY_MIR_HIR_FACT_TRANSFER_SHARED_H
#define PGY_MIR_HIR_FACT_TRANSFER_SHARED_H

#include "mir_hir_fact_transfer.h"

#include "../mir.h"
#include "mir_call_fact.h"
#include "mir_branch_source_facts.h"
#include "mir_inout_member_copyout_owner.h"
#include "../hir/hir_collection_owned_local_transition_adapter.h"
#include "../hir/hir_cfg.h"

#include "../../common/string_compat.h"
#include "../../semantic/semantic.h"
#include "../../parser/ast_api.h"

#include <stdlib.h>
#include <string.h>

bool mir_collection_evidence_error(char **error);
bool mir_collection_body_borrow_current(const MIRRoutine *view, const MIRRoutine *source);
bool mir_validate_collection_effect_evidence(const MIRProgram *mir,
    const MIRRoutine *only, char **error);
bool
mir_collection_effect_evidence_receipt_current(
    const MIRCollectionEffectEvidenceReceipt *receipt,
    const MIRProgram *mir);

#endif
