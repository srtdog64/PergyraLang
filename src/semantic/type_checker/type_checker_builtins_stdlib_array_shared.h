/* Declarations shared by type_checker_builtins_stdlib_array.c, type_checker_builtins_stdlib_array_operations.c. */

#ifndef PGY_TYPE_CHECKER_BUILTINS_STDLIB_ARRAY_SHARED_H
#define PGY_TYPE_CHECKER_BUILTINS_STDLIB_ARRAY_SHARED_H

/*
 * Copyright (c) 2025 Pergyra Language Project
 * All rights reserved.
 *
 * Array and Slice stdlib builtin type contracts.
 */

#include "../owned_string_transfer_owner.h"
#include "../member_element_borrow_carrier_owner.h"
#include "../formal_string_store_landing_owner.h"
#include "type_checker_internal.h"
#include "../collection_owned_element_requirement_owner.h"
#include "../array_storage_release_owner.h"
#include "../array_storage_defer_release_owner.h"
#include "../array_storage_deferred_preservation_owner.h"
#include "../indexed_string_borrow_owner.h"
#include "../call_argument_move_order_owner.h"
#include "../loan_copy_landing_owner.h"
#include "type_checker_builtins_internal.h"
#include "type_checker_builtins_stdlib_collections_internal.h"
#include "type_checker_collection_policy.h"
#include "type_checker_ownership_support_internal.h"
#include "../diag_codes.h"
#include "../../common/pgy_builtin_type_table.h"

#include <string.h>

bool
compiler_retire_array_storage_context_ready(SemanticContext *ctx);
bool
array_set_become_owned_string(ASTNode *expr);
Type *
stdlib_array_normalize_type(Type *type);
bool
reject_array_storage_invalidation_with_live_slice(ASTNode *receiver,
                                                  const char *operation,
                                                  SemanticContext *ctx);
Type *
type_check_stdlib_array_length(ASTNode *expr, const char *name, SemanticContext *ctx, ASTNode *arg0);
Type *
type_check_stdlib_array_push(ASTNode *expr, const char *name, StdlibCollectionBuiltinKind kind, SemanticContext *ctx, ASTNode *arg0, ASTNode *arg1);

#endif
