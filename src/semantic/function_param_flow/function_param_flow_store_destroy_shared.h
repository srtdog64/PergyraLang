/* Declarations shared by function_param_flow_store_destroy.c, function_param_flow_pending_relations.c. */

#ifndef PGY_FUNCTION_PARAM_FLOW_STORE_DESTROY_SHARED_H
#define PGY_FUNCTION_PARAM_FLOW_STORE_DESTROY_SHARED_H

#include "function_param_flow_summary_internal.h"

#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include "function_param_publication_owner.h"
#include "../../parser/ast_analysis.h"
#include "../../common/string_compat.h"
#include "../typed_map_query_fact_owner.h"
#include "../../common/match_variant_policy.h"
#include "../indexed_string_borrow_owner.h"

bool function_param_flow_unsupported_relation_current(FunctionParamFlowSummaryStore *store,
    const FunctionParamFlowPendingRelation *edge);
bool function_param_flow_callee_relation_pending(const SlotFunctionLookup *lookup, ASTNode *call, size_t ordinal);

#endif
