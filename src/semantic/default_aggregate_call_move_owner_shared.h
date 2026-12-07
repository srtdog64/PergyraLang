/* Declarations shared by default_aggregate_call_move_owner.c, default_aggregate_call_move_apply.c. */

#ifndef PGY_DEFAULT_AGGREGATE_CALL_MOVE_OWNER_SHARED_H
#define PGY_DEFAULT_AGGREGATE_CALL_MOVE_OWNER_SHARED_H

/* Call-local effects for the default aggregate move walk: copied getter
 * results, indexed-assignment backing loans, callee moves and overlapping
 * moving actuals. Control-flow state joining remains in the walk owner. */
#include "default_aggregate_move_internal.h"
#include "default_aggregate_move_rule.h"
#include "call_handoff_rule.h"
#include "collection_ownership_fact.h"
#include "loan_copy_landing_owner.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "builtin_kind.h"
#include "diag_codes.h"
#include "function_param_flow/function_param_publication_internal.h"
#include "function_param_flow/function_param_publication_owner.h"
#include "function_param_flow/function_param_flow_summary_internal.h"
#include "slot_summary.h"
#include "type_checker/type_checker_builtins_stdlib_collections_internal.h"
#include "type_checker/type_checker_call_constructor_internal.h"
#include "type_checker/type_checker_internal.h"
#include "type_checker/type_checker_ownership_internal.h"

bool
call_copied(const MoveWalk *walk, const ASTNode *call);
ParamMode
routine_param_mode(const ASTNode *routine, uint32_t binding, bool *found);
const ASTNode *
local_ref_carrier_for_move_landing(MoveWalk *walk, const ASTNode *argument,
    bool parameter);
bool
record_default_struct_field_moves(MoveWalk *walk, MoveState *state,
    ASTNode *argument, ASTNode *callee, size_t formal,
    const char *callee_name, const char *param_name, ASTNode *call,
    bool lends, bool copy_on_reuse, bool outward_borrow_escape);

#endif
