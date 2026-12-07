/* Declarations shared by rir_flow.c, rir_flow_enrichment.c. */

#ifndef PGY_RIR_FLOW_SHARED_H
#define PGY_RIR_FLOW_SHARED_H

#include "../rir.h"
#include "rir_internal.h"

#include <stdlib.h>
#include <string.h>

#include "../../common/string_compat.h"
#include "../../parser/ast_api.h"
#include "../hir.h"
#include "../hir/hir_cfg.h"
#include "rir_flow_state.h"
#include "rir_resource_flow_symbols.h"

unsigned int
rir_refine_flow_semantics(unsigned int flags);
unsigned int
rir_flow_semantics_for_op(const RIRScope *scope, const RIROp *op);
const RIRScope *
rir_scope_for_hir_routine(const RIRProgram *rir,
                          const HIRRoutine *routine);
bool
rir_attach_resource_flow_identity(RIRScope *scope,
                                  char **error_message);

#endif
