/* Declarations shared by type_checker_program.c, type_checker_program_predeclare.c. */

#ifndef PGY_TYPE_CHECKER_PROGRAM_SHARED_H
#define PGY_TYPE_CHECKER_PROGRAM_SHARED_H

#include "../array_storage_deferred_preservation_owner.h"
#include <stdlib.h>
#include "../function_param_flow/function_param_publication_owner.h"
#include "../indexed_string_borrow_owner.h"
#include <string.h>
#include <stdio.h>
#include <time.h>

#include "../../common/string_compat.h"
#include "type_checker_internal.h"
#include "../capability_analyze.h"
#include "../callable_capability_inference.h"
#include "../collection_owned_element_requirement_owner.h"
#include "../collection_ownership_fact.h"
#include "../owned_string_transfer_owner.h"
#include "../call_argument_move_order_owner.h"
#include "../default_aggregate_move_owner.h"
#include "../allocator_lane_loan_owner.h"
#include "../string_window_extent.h"
#include "../indexed_string_named_call_owner.h"
#include "../diag_codes.h"

/* PGY_DEBUG_SEMANTIC_TIMING sub-slots for type_check_program: which of the
 * prepass/worklist/full-check regions holds the semantic wallclock. */
void type_check_expr_debug_visit_report(void);
void type_check_stmt_debug_visit_report(void);

Type *
program_lookup_dag_type_ref_or_unknown(ASTNode *type_node,
                                       SemanticContext *ctx);
Type *
program_lookup_dag_func_return_type_or_void(ASTNode *func_decl,
                                            SemanticContext *ctx);
Type *
program_lookup_dag_intent_binding_type_or_unknown(ASTNode *binding,
                                                  SemanticContext *ctx);
bool
program_report_resolution_oom(SemanticContext *ctx,
                              ASTNode *site,
                              const char *what);
bool
program_predeclare_type_alias(ASTNode *stmt, SemanticContext *ctx);
bool
program_predeclare_class(ASTNode *stmt, SemanticContext *ctx);
bool
program_predeclare_ability(ASTNode *stmt, SemanticContext *ctx);
bool
program_predeclare_function(ASTNode *stmt, SemanticContext *ctx);
bool
program_predeclare_event(ASTNode *stmt, SemanticContext *ctx);
bool
program_predeclare_enum_type(ASTNode *stmt, SemanticContext *ctx);
bool
program_predeclare_enum_variants(ASTNode *stmt, SemanticContext *ctx);
bool
program_predeclare_extern_block(ASTNode *stmt, SemanticContext *ctx);
bool
program_predeclare_intent(ASTNode *stmt, SemanticContext *ctx);
bool
program_predeclare_domain(ASTNode *stmt, SemanticContext *ctx);

#endif
