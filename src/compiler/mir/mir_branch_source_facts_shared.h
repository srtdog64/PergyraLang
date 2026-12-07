/* Declarations shared by mir_branch_source_facts.c, mir_branch_case_facts.c. */

#ifndef PGY_MIR_BRANCH_SOURCE_FACTS_SHARED_H
#define PGY_MIR_BRANCH_SOURCE_FACTS_SHARED_H

#include "mir_branch_source_facts.h"
#include "mir_branch_source_facts_internal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../common/string_compat.h"
#include "../../parser/ast_api.h"
#include "mir_decl_headers.h"
#include "../collection_owned_local_transition_owner.h"
#include "../../semantic/builtin_kind.h"
#include "mir_json_expression_graph_materialize.h"

const MIRMatchBindingTypeFact *
mir_routine_match_binding_type_fact(const MIRRoutine *routine,
                                    uint32_t match_case_syntax_id,
                                    size_t binding_index);
const char *
mir_collection_binding_type_name(const MIRRoutine *routine,
                                 uint32_t binding_syntax_id);
bool
mir_collection_member_source_matches(const MIRRoutine *routine,
                                     uint32_t destination_binding_syntax_id,
                                     uint32_t source_binding_syntax_id,
                                     uint32_t field_syntax_id);
void
mir_free_collection_ownership_facts(MIRRoutine *routine);

#endif
