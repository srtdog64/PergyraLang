/* Declarations shared by function_param_publication_owner.c, function_param_publication_calls.c. */

#ifndef PGY_FUNCTION_PARAM_PUBLICATION_OWNER_SHARED_H
#define PGY_FUNCTION_PARAM_PUBLICATION_OWNER_SHARED_H

/* One all-typed publication boundary. Pending rows own diagnostic strings,
 * borrow compilation-owned AST/Type identity, and never retain scope Symbols. */
#include "function_param_publication_internal.h"
#include "../typed_map_query_fact_owner.h"
#include "../type_checker/type_checker_internal.h"
#include "../type_checker/type_checker_resolution_metadata_internal.h"
#include "../type_checker/type_checker_call_constructor_internal.h"
#include "../type_checker/type_checker_resolution_internal.h"
#include "../type_checker/type_checker_ownership_internal.h"
#include "../slot_analyzer_internal.h"
#include "function_param_flow_summary_internal.h"
#include "../callable_capability_inference.h"
#include "../region_retention_summary.h"
#include "../indexed_string_borrow_owner.h"
#include "../array_storage_element_lifetime_owner.h"
#include "../array_storage_release_owner.h"
#include "../diag_codes.h"
#include "../../common/string_compat.h"
#include <stdlib.h>
#include <string.h>

PublishedNode *publication_node(FunctionParamPublicationStore *store,
    const ASTNode *node, bool insert);
bool semantic_param_publication_record_checked_call(SemanticContext *ctx, ASTNode *call);
bool publication_call_ready(const SemanticContext *ctx,
    const PublishedNode *row);

#endif
