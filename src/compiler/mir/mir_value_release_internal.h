/* Shared by mir_value_release.c and mir_value_release_uses.c. */

#ifndef PGY_MIR_VALUE_RELEASE_INTERNAL_H
#define PGY_MIR_VALUE_RELEASE_INTERNAL_H

#include "mir_value_release.h"

#include "../../parser/ast_api.h"

/* What one occurrence of a value does to the storage the value holds.
 * READ leaves the storage and its address alone, HOLD may change either in
 * place and leaves the storage with the value, KEPT says a local map holds
 * the storage until the routine returns. */
typedef enum
{
    MIR_VALUE_USE_UNKNOWN,
    MIR_VALUE_USE_READ,
    MIR_VALUE_USE_HOLD,
    MIR_VALUE_USE_KEPT
} MIRValueUse;

/* The release of a type whose storage one local value can own. */
const MIRResourceRuntimeRow *mir_value_release_row(const char *type_name);

/* The argument `ordinal` of `call`, passed as a plain name. */
MIRValueUse mir_value_call_use(const MIRRoutine *r, const MIRInstruction *inst,
                               const ASTNode *call, size_t ordinal);

/* Whether the expression makes storage nothing else holds. */
bool mir_value_is_born(const MIRRoutine *r, const ASTNode *expr, const char *type_name);

/* The Array a `xs.Slice(from, to)` call looks into, or NULL. */
const ASTNode *mir_value_slice_source(const ASTNode *expr);

/* Whether the walk of an instruction knows what this node does with the
 * names below it. A body that can outlive the statement is not known. */
bool mir_value_node_is_plain(const ASTNode *node);

#endif
