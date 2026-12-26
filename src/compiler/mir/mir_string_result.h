#ifndef PGY_MIR_STRING_RESULT_H
#define PGY_MIR_STRING_RESULT_H

#include "mir_program.h"

/* An internal implementation has a trailing release-receipt output. The
 * ordinary ABI and every escaping call keep the original result contract. */
#define PGY_STRING_RECEIPT_IMPL "__pgy_string_result_%u"
uint32_t mir_string_return_map_binding(const MIRRoutine *r, const MIRInstruction *ret);
bool mir_plan_stored_array(MIRRoutine *r, MIRInstruction *inst, const ASTNode *root, const char *type);
const MIRInstruction *mir_immediate_return_binding(const MIRRoutine *r, const MIRInstruction *ret);
const MIRStringCall *mir_string_call_at(const MIRInstruction *inst, const ASTNode *node);
bool mir_layout_string_returns(MIRProgram *program);
bool mir_layout_local_calls(MIRRoutine *r, MIRInstruction *inst, size_t *first);
bool mir_string_single_call(MIRRoutine *r, MIRInstruction *inst, MIRStringDestination dest);
size_t mir_forward_stored_leaves(MIRRoutine *r, MIRBasicBlock *block, size_t pos);
bool mir_scalar_loop_join(const MIRRoutine *r, const MIRInstruction *join);
bool mir_string_local_carrier(const MIRRoutine *r, uint32_t binding);
bool mir_local_value_reader(const MIRRoutine *r);
bool mir_string_partial_roots_closed(const MIRRoutine *r, uint32_t binding);
bool mir_string_clone_leaves(const MIRProgram *program, const char *type, size_t depth, size_t *count);
size_t mir_string_leaf_slot(const MIRInstruction *inst, const ASTNode *node);
size_t mir_string_plan_leaves(MIRRoutine *r, MIRInstruction *inst, const ASTNode *root);
bool mir_plan_string_result_releases(MIRProgram *program);

#endif
