#ifndef PGY_MIR_STRING_RESULT_INTERNAL_H
#define PGY_MIR_STRING_RESULT_INTERNAL_H

#include "mir_string_result.h"

/* Shared implementation predicates; these do not extend the public MIR API. */
unsigned mir_string_result_site(const MIRRoutine *r, const ASTNode *node);
bool mir_string_result_reads_only(const MIRRoutine *r, const ASTNode *node);
bool mir_string_result_plain_function(const MIRRoutine *r);
bool mir_string_result_is_read_statement(const MIRRoutine *r, const MIRInstruction *inst);
bool mir_string_result_scalar_read(const MIRRoutine *r, const ASTNode *expr);
bool mir_string_result_intrinsic(const ASTNode *n, uint32_t expected);
bool mir_string_result_transfer_summary(const MIRRoutine *fn, size_t p, unsigned allowed);
bool mir_string_result_local_reader(const MIRRoutine *r, bool *retains, uint32_t returned_map);
bool mir_string_result_local_results(MIRRoutine *r);

#endif
