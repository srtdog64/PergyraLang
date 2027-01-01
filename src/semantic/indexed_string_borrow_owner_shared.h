/* Declarations shared by indexed_string_borrow_owner.c, indexed_string_borrow_argument.c, indexed_string_borrow_records.c. */

#ifndef PGY_INDEXED_STRING_BORROW_OWNER_SHARED_H
#define PGY_INDEXED_STRING_BORROW_OWNER_SHARED_H

/* Exact storage-source liveness for String values borrowed from Array<String>.
 * The semantic identity is a SyntaxNodeId carried by the current collection
 * definition. Symbol pointers are used only for transient scope lookup. */

#include <stdint.h>
#include <string.h>
#include "diag_codes.h"
#include "indexed_string_borrow_owner.h"
#include "function_param_flow/function_param_publication_internal.h"
#include "function_param_flow/function_param_flow_summary_internal.h"
#include "array_storage_deferred_preservation_owner.h"
#include "array_storage_element_lifetime_owner.h"
#include "collection_owned_element_requirement_owner.h"
#include "collection_ownership_fact.h"
#include "indexed_string_definition_recipe.h"
#include "indexed_string_named_call_owner.h"
#include "loan_copy_landing_owner.h"
#include "formal_string_store_landing_owner.h"
#include "type_checker/type_checker_internal.h"

/* A builtin store of a String no owner proves alive: `wanted` reports that
 * an owned copy could stand in for the String; `refuse` keeps the refusal
 * as well, where no owned-copy store operation exists. */
typedef struct {
    bool refuse;
    bool wanted;
} IndexedStringStoreCopy;

bool
symbol_is_string_array(const Symbol *symbol);
bool
symbol_is_string_list(const Symbol *symbol);
uint32_t
collection_storage_source_id(const Symbol *symbol);
Symbol *
identifier_symbol(ASTNode *node, SemanticContext *ctx);
bool
indexed_string_path_rooted_in_caller_parameter(ASTNode *expression,
    SemanticContext *ctx);
uint32_t
borrow_source_for_expression(ASTNode *expression, SemanticContext *ctx);
uint32_t
borrow_source_join(uint32_t current, uint32_t incoming);
bool
semantic_indexed_string_borrow_source_current(ASTNode *expression,
    SemanticContext *ctx, uint32_t *source_id);
bool
indexed_string_may_name_element(ASTNode *expression, const Symbol *array,
    SemanticContext *ctx, size_t depth);
bool
indexed_string_store_unproven(ASTNode *expression, ASTNode *call,
    ASTNode *callee, size_t ordinal, bool constructor, bool named,
    bool refusal_tail_current, PgyCollectionOwnershipFact *fact,
    SemanticContext *ctx, IndexedStringStoreCopy *copy);
void
indexed_string_borrow_argument(ASTNode *expression,
    ASTNode *call, ASTNode *callee, size_t ordinal, bool constructor,
    SemanticContext *ctx, IndexedStringStoreCopy *copy);

#endif
