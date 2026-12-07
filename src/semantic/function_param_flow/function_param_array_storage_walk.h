/*
 * Copyright (c) 2026 Pergyra Language Project
 * Program-point walk proving that an Array formal's buffer and payload
 * survive the routine, and the settled preservation facts it publishes.
 */

#ifndef PERGYRA_SEMANTIC_FUNCTION_PARAM_ARRAY_STORAGE_WALK_H
#define PERGYRA_SEMANTIC_FUNCTION_PARAM_ARRAY_STORAGE_WALK_H

#include "function_param_flow_summary_internal.h"

/* `summary` is what the formal's summary says so far; its RETURN bit lets a
 * returned value carry an alias of the formal. `*buffer_unkept` is set when
 * an Array formal's buffer may be reallocated or freed through it. */
unsigned function_param_array_storage_unproved_in_program_points(
    ASTNode *const *statements, size_t statement_count, ASTNode *const *roots, size_t count,
    const SlotSummaryOrigin *origin, const SlotFunctionLookup *lookup, unsigned summary, bool *payload_read,
    bool *buffer_unkept);
/* No push or other reallocation or release reaches the buffer of the Array
 * formal through it, as the storage walk last settled; false when that is
 * not known. */
bool function_param_flow_array_buffer_kept(SemanticContext *ctx, ASTNode *function_decl, size_t param_index);
/* The same walk proving only the paths through one top-level `field` of a
 * struct formal; false when the formal is not proved through paths. */
bool function_param_array_storage_field_unproved_in_program_points(
    ASTNode *const *statements, size_t statement_count, ASTNode *const *roots, size_t count,
    const SlotSummaryOrigin *origin, const SlotFunctionLookup *lookup, unsigned summary, const char *field,
    bool writes_only, unsigned *failures, bool *payload_read);
/* One entry's settled Array preservation failures, for the published snapshot. */
unsigned function_param_flow_array_preservation_settled(FunctionParamFlowSummaryStore *store, size_t index);

#endif
