/* Declarations shared by mir_json_dump.c, mir_json_dump_collection_facts.c. */

#ifndef PGY_MIR_JSON_DUMP_SHARED_H
#define PGY_MIR_JSON_DUMP_SHARED_H

#include "../mir.h"
#include "mir_abi_layout.h"
#include "mir_decl_headers.h"
#include "mir_json_dump_flow.h"
#include "mir_json_dump_decl.h"
#include "mir_json_dump_domain_topology.h"
#include "mir_json_dump_domain_runtime.h"
#include "mir_json_expression_graph.h"
#include "mir_json_local_ref.h"
#include "mir_json_generic_method_specialization.h"
#include "../../common/match_variant_policy.h"
#include "mir_json_dump_internal.h"
#include "mir_json_dump_runtime_abi.h"
#include "mir_json_dump_intent_execution.h"
#include "mir_parallel_capture_facts.h"
#include "../../semantic/call_handoff_ledger.h"
#include "../../semantic/call_handoff_rule.h"

#include <stdio.h>
#include <inttypes.h>
#include <stdlib.h>
#include <string.h>

#include "../../parser/ast_api.h"


void
mir_json_emit_abi_layout_value(FILE *out, const MIRTypeLayout *layout);

void
mir_json_emit_str(FILE *out, const char *s);
void
mir_json_emit_str_or_null(FILE *out, const char *s);
void
mir_json_emit_routine_signature(FILE *out, const MIRRoutine *routine);
void
mir_json_emit_instruction(FILE *out, const MIRRoutine *routine,
                          const MIRInstruction *inst, bool emit_local_refs);

/* What the native backends release, copy and keep for the end of an
 * instruction. */
void
mir_json_emit_value_releases(FILE *out, const MIRRoutine *routine);

#endif
