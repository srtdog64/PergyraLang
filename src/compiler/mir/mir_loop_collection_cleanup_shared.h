/* Declarations shared by mir_loop_collection_cleanup.c, mir_loop_collection_cleanup_synthesis.c. */

#ifndef PGY_MIR_LOOP_COLLECTION_CLEANUP_SHARED_H
#define PGY_MIR_LOOP_COLLECTION_CLEANUP_SHARED_H

#include "mir_loop_collection_cleanup.h"

#include "../hir/hir_cfg.h"
#include "mir_base_helpers.h"
#include "mir_abi_layout.h"
#include "mir_branch_source_facts.h"
#include "mir_call_fact.h"
#include "mir_json_expression_graph_materialize.h"
#include "mir_source_emit_predicates.h"
#include "mir_program_fact_validate.h"
#include "../../semantic/slot_summary.h"
#include "../../common/string_compat.h"
#include "../../parser/ast_api.h"

#include <stdlib.h>
#include <string.h>

#define LOOP_RETIRE "local-collection-retire"

typedef struct { const char *name; size_t argument, arity; } BorrowRow;
#define PGY_RETENTION_ARGUMENT_ANY SIZE_MAX
#define PGY_BUILTIN_ARGUMENT_RETENTION(identity, name, argument, retention) { name, argument, SIZE_MAX },
#define PGY_STDLIB_ARGUMENT_RETENTION(identity, name, argument, retention, arity) { name, argument, arity },

typedef struct { uint32_t binding; const char *value; } ScalarView;
typedef enum { COLLECTION_BORROW, MAP_SCALAR, MAP_STRING, MAP_STRING_VIEW } MIRLocalUse;

bool mir_loop_cleanup_borrowed_argument(const MIRRoutine *r,
    const MIRJsonExpressionGraph *g, size_t value, MIRLocalUse use,
    const MIRInstruction *definition, const bool *region);
bool mir_loop_cleanup_dominates(const HIRRoutine *hir, size_t dom, size_t block);
bool mir_loop_cleanup_private_uses(const MIRRoutine *r, uint32_t binding, const char *value, const bool *region,
    bool owned_elements, uint32_t *kind);

#endif
