/* Declarations shared by type_checker_resolution_graph_core.c, type_checker_resolution_graph_intern.c. */

#ifndef PGY_TYPE_CHECKER_RESOLUTION_GRAPH_CORE_SHARED_H
#define PGY_TYPE_CHECKER_RESOLUTION_GRAPH_CORE_SHARED_H

#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../common/string_compat.h"
#include "../diag_codes.h"
#include "type_checker_internal.h"

char *
type_resolution_strdup_fmt(const char *fmt, ...);
bool
type_name_is_builtin_provider(const char *name);
Type *
type_resolution_builtin_singleton(const char *name);
bool
type_resolution_labels_equal(const char *lhs, const char *rhs);
bool
type_resolution_node_identity_insert(TypeResolutionGraph *graph,
                                     size_t ordinal);
bool
type_resolution_node_identity_ensure(TypeResolutionGraph *graph,
                                     size_t expected_count);
size_t
type_resolution_node_identity_lookup(const TypeResolutionGraph *graph,
                                     TypeResolutionNodeKind kind,
                                     const ASTNode *site,
                                     const char *label);
void
type_resolution_edge_reason_projection_clear(TypeResolutionGraph *graph);

#endif
