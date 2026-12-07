/* Declarations shared by mir_source_local_types.c, mir_source_local_types_capture.c. */

#ifndef PGY_MIR_SOURCE_LOCAL_TYPES_SHARED_H
#define PGY_MIR_SOURCE_LOCAL_TYPES_SHARED_H

#include "mir_source_local_types.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../common/string_compat.h"
#include "mir_decl_headers.h"
#include "mir_source_local_expr_types.h"
#include "mir_source_local_type_shape.h"
#include "mir_destructure_type_facts.h"
#include "../../parser/ast_api.h"
#include "mir_type_helpers.h"
#include "../../semantic/builtin_kind.h"

bool
mir_source_local_type_append_name(const MIRProgram *program,
                                  MIRRoutine *routine,
                                  const char *name,
                                  const char *type_name,
                                  uint32_t binding_syntax_id);
bool
mir_source_local_type_append_callable(const MIRProgram *program,
                                      MIRRoutine *routine,
                                      const char *name,
                                      ASTNode *type_node,
                                      uint32_t binding_syntax_id);
bool
mir_source_local_type_append(const MIRProgram *program,
                             MIRRoutine *routine,
                             const char *name,
                             ASTNode *type_node,
                             uint32_t binding_syntax_id);
ASTNode *
mir_source_local_top_level_callable_return_type(const MIRProgram *program,
                                                const char *callee_name);

#endif
