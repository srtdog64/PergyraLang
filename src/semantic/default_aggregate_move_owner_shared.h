/* Declarations shared by default_aggregate_move_owner.c, default_aggregate_move_walk.c. */

#ifndef PGY_DEFAULT_AGGREGATE_MOVE_OWNER_SHARED_H
#define PGY_DEFAULT_AGGREGATE_MOVE_OWNER_SHARED_H

/* Default-mode aggregate move owner.
 *
 * A default-mode parameter of aggregate type is a shallow copy: the callee
 * and the caller share its Array storage. When the callee's parameter-flow
 * summary says it changes that storage in place or lets it out, the call
 * moves the argument (docs/truth/decisions/2026-10-18_default_aggregate_move.md).
 *
 * This owner runs once the summaries are final. It walks each routine body
 * in execution order, records the access path an argument names when the
 * call moves it, and refuses a later use of that path, of a part of it, or
 * of a value containing it, until an assignment re-initializes the path.
 * Branches merge by union; a loop body is walked twice so a use in the next
 * iteration sees a move made later in the body. */

#include "default_aggregate_move_owner.h"
#include "default_aggregate_move_internal.h"
#include "default_aggregate_move_rule.h"
#include "formal_string_store_landing_owner.h"
#include "loan_copy_landing_owner.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../common/string_compat.h"

#include "builtin_kind.h"
#include "diag_codes.h"
#include "function_param_flow/function_param_flow_summary_internal.h"
#include "function_param_flow/function_param_publication_owner.h"
#include "function_param_flow/function_param_read_path_owner.h"
#include "slot_summary.h"
#include "type_checker/type_checker_builtins_stdlib_collections_internal.h"
#include "type_checker/type_checker_internal.h"
#include "type_checker/type_checker_ownership_internal.h"

void state_free(MoveState *state);
bool state_copy(MoveWalk *walk, MoveState *out, const MoveState *in);
bool state_union(MoveWalk *walk, MoveState *into, const MoveState *from);
void state_remove_at(MoveState *state, size_t at);
bool move_walk_path_contains(const char *prefix, const char *fields);
bool move_walk_access_path(const ASTNode *node, uint32_t *binding, char *buf, size_t size);
bool move_walk_reported_once(MoveWalk *walk, const ASTNode *node);
bool refuse_use(MoveWalk *walk, const ASTNode *node, const MovedPath *moved);
void check_use(MoveWalk *walk, MoveState *state, const ASTNode *node);

#endif
