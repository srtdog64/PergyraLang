/* Declarations shared by indexed_string_definition_recipe.c, indexed_string_definition_source.c. */

#ifndef PGY_INDEXED_STRING_DEFINITION_RECIPE_SHARED_H
#define PGY_INDEXED_STRING_DEFINITION_RECIPE_SHARED_H

/* An exact local String's independent definitions, carried by the existing
 * indexed-source owner. The recipe never changes its raw source or cleanup. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "indexed_string_definition_recipe.h"
#include "indexed_string_borrow_owner.h"
#include "formal_string_store_landing_owner.h"
#include "function_param_flow/function_param_flow_summary_internal.h"
#include "function_param_flow/function_param_flow_loan_order.h"
#include "function_param_flow/function_param_publication_internal.h"
#include "function_param_flow/function_param_publication_owner.h"
#include "loan_copy_landing_owner.h"
#include "diag_codes.h"
#include "type_checker/type_checker_internal.h"
#include "../common/string_compat.h"

bool definition_id(const ASTNode *node, uint32_t id);
IndexedStringDefinitionRecipe *definition_for_binding(
    SemanticContext *ctx, uint32_t binding);
bool definition_birth_syntax(const IndexedStringDefinitionRecipe *recipe);
bool definition_birth_current(SemanticContext *ctx,
    const IndexedStringDefinitionRecipe *recipe);
bool definition_select(SemanticContext *ctx,
    IndexedStringDefinitionRecipe *recipe);
bool definition_source_syntax(const IndexedStringDefinitionSource *source);
bool definition_source_current(SemanticContext *ctx,
    const IndexedStringDefinitionRecipe *recipe,
    const IndexedStringDefinitionSource *source);
bool definition_prepare(SemanticContext *ctx,
    IndexedStringDefinitionRecipe *recipe);
bool semantic_indexed_string_definition_syntax_current(
    const IndexedStringDefinitionRecipe *recipe);
void semantic_indexed_string_definition_destroy(IndexedStringDefinitionRecipe *recipe);

#endif
