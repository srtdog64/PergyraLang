/* Declarations shared by semantic.c, semantic_result.c. */

#ifndef PGY_SEMANTIC_SHARED_H
#define PGY_SEMANTIC_SHARED_H

/*
 * Copyright (c) 2025 Pergyra Language Project
 * All rights reserved.
 *
 * Semantic Analyzer — unified entry point
 */

#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <stdint.h>
#include <time.h>
#include "../common/string_compat.h"
#include "semantic.h"
#include "diag_codes.h"
#include "diag_payload.h"
#include "type_checker.h"
#include "slot_analyzer.h"
#include "slot_analyzer_internal.h"
#include "function_param_flow/function_param_publication_owner.h"
#include "formal_string_store_landing_owner.h"
#include "lifecycle_analyze.h"
#include "../compiler/import_resolver.h"

void
semantic_preload_stdlib_uses(ASTNode *ast, SemanticContext *ctx);
void
semantic_run_legacy_slot_resource_analysis(ASTNode *ast, SemanticContext *ctx);
bool
semantic_snapshot_lifecycle_state_spaces(SemanticResult *result);
double
semantic_timing_now(void);
SemanticResult *
semantic_analyze_landed(ASTNode *ast, bool emit_advisories,
    const uint32_t *landings, const PgyStringStoreLandingKind *landing_kinds,
    size_t landing_count, const uint32_t *copies, size_t copy_count);

#endif
