/* Declarations shared by function_param_publication_routines.c, function_param_publication_body_calls.c, function_param_publication_checked_calls.c. */

#ifndef PGY_FUNCTION_PARAM_PUBLICATION_ROUTINES_SHARED_H
#define PGY_FUNCTION_PARAM_PUBLICATION_ROUTINES_SHARED_H

/* One all-typed publication boundary. Pending rows own diagnostic strings,
 * borrow compilation-owned AST/Type identity, and never retain scope Symbols. */
#include "function_param_publication_internal.h"
#include "../typed_map_query_fact_owner.h"
#include "../type_checker/type_checker_internal.h"
#include "../type_checker/type_checker_resolution_internal.h"
#include "../type_checker/type_checker_ownership_internal.h"
#include "../slot_analyzer_internal.h"
#include "function_param_flow_summary_internal.h"
#include "../callable_capability_inference.h"
#include "../region_retention_summary.h"
#include "../indexed_string_borrow_owner.h"
#include "../collection_ownership_fact.h"
#include "../../common/string_compat.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define PUBLICATION_GENERIC_BINDING_LIMIT 8u
typedef struct {
    const char *name;
    const Type *type;
} PublicationGenericBinding;

bool semantic_param_publication_routine_inputs_current(const SemanticContext *ctx,
    const ASTNode *decl, bool require_body);
bool semantic_param_publication_routine_relation_header_ready(const SemanticContext *ctx, const ASTNode *decl);
bool semantic_param_publication_default_borrow_call_current(
    const SemanticContext *ctx, const PendingBorrowedDefaultCall *row,
    size_t *formal_out);
PendingRoutine *publication_routine(FunctionParamPublicationStore *store, uint32_t id);
PublishedNode *publication_checked_intrinsic(const SemanticContext *ctx,
    const ASTNode *call, uint32_t kind, const Type *type, size_t count);
PublishedNode *publication_allocator_binding(const SemanticContext *ctx, uint32_t id);
bool semantic_param_publication_pending(const SemanticContext *ctx);
bool semantic_param_publication_inputs_ready(const SemanticContext *ctx);
bool semantic_param_publication_checked_argument(const SemanticContext *ctx, const ASTNode *call, size_t ordinal);

#endif
