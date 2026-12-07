/* Declarations shared by type_checker_ownership_call.c, type_checker_ownership_call_boundary.c. */

#ifndef PGY_TYPE_CHECKER_OWNERSHIP_CALL_SHARED_H
#define PGY_TYPE_CHECKER_OWNERSHIP_CALL_SHARED_H

/*
 * Copyright (c) 2025 Pergyra Language Project
 * All rights reserved.
 *
 * Call-argument ownership-boundary checks.
 */

#include "../diag_codes.h"
#include "type_checker_internal.h"
#include "type_checker_ownership_consumers_internal.h"
#include "type_checker_ownership_diag_internal.h"
#include "type_checker_ownership_internal.h"
#include "type_checker_ownership_support_internal.h"
#include "../default_aggregate_move_rule.h"
#include "../function_param_flow/function_param_publication_owner.h"

#include <string.h>

bool
semantic_call_is_direct_sync_self_ref_reborrow(SemanticContext *ctx,
                                                ASTNode *callee_decl,
                                                ASTNode *arg_expr,
                                                size_t arg_index,
                                                ParamMode pmode);
bool
semantic_check_movable_call_argument(ASTNode *arg_expr, ASTNode *call_expr,
                                     SemanticContext *ctx,
                                     ASTNode *callee_decl, ParamMode pmode,
                                     const char *display_name,
                                     size_t arg_index,
                                     size_t formal_index,
                                     Type *param_type,
                                     Type *arg_type);
bool
semantic_check_subject_call_argument(ASTNode *arg_expr, ASTNode *call_expr,
                                     SemanticContext *ctx,
                                     ASTNode *callee_decl, ParamMode pmode,
                                     const char *display_name,
                                     size_t arg_index,
                                     size_t formal_index,
                                     Type *arg_type);
bool
semantic_check_value_boundary_call_argument(ASTNode *arg_expr, ASTNode *call_expr,
                                            SemanticContext *ctx,
                                            ASTNode *callee_decl, ParamMode pmode,
                                            const char *display_name,
                                            size_t arg_index,
                                            size_t formal_index,
                                            Type *arg_type);
bool
semantic_check_anchored_call_argument(ASTNode *arg_expr, ASTNode *call_expr,
                                      SemanticContext *ctx,
                                      ASTNode *callee_decl, ParamMode pmode,
                                      const char *display_name,
                                      size_t arg_index,
                                      size_t formal_index,
                                      Type *arg_type);
bool
semantic_validate_borrowed_boundary_call_argument(ASTNode *arg_expr, ASTNode *call_expr,
                                                  SemanticContext *ctx,
                                                  ASTNode *callee_decl,
                                                  const char *display_name,
                                                  size_t arg_index,
                                                  size_t formal_index,
                                                  ParamMode pmode,
                                                  Type *arg_type,
                                                  const char *local_fix_label,
                                                  bool track_borrow_provenance);

#endif
