/* Declarations shared by function_param_flow_input_claims.c, function_param_flow_claims_snapshot.c. */

#ifndef PGY_FUNCTION_PARAM_FLOW_INPUT_CLAIMS_SHARED_H
#define PGY_FUNCTION_PARAM_FLOW_INPUT_CLAIMS_SHARED_H

#include "function_param_flow_summary_internal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "function_param_publication_owner.h"
#include "function_param_publication_internal.h"
#include "../type_checker/type_checker_internal.h"
#include "../type_checker/type_checker_resolution_metadata_internal.h"
#include "../array_storage_deferred_preservation_owner.h"
#include "../collection_ownership_fact.h"
#include "../type_checker/type_checker_builtins_stdlib_collections_internal.h"
#include "../../common/string_compat.h"
#include "../typed_map_query_fact_owner.h"
#include "../../common/match_variant_policy.h"

typedef struct {
    FunctionParamFlowSummaryStore *store;
    ASTNode *decl;
    FunctionParamFlowProgramPointIndex *index;
} StringResultFlowView;


#endif
