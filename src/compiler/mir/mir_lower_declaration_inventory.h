#ifndef PGY_MIR_LOWER_DECLARATION_INVENTORY_H
#define PGY_MIR_LOWER_DECLARATION_INVENTORY_H
#include "../mir.h"
/* Caller owns destruction of a partially populated MIR program on failure. */
bool mir_lower_declaration_inventory(MIRProgram *mir, const HIRProgram *hir,
    const DIRProgram *dir, char **error_message);
#endif
