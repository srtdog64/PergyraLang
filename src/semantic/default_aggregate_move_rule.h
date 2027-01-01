#ifndef PGY_DEFAULT_AGGREGATE_MOVE_RULE_H
#define PGY_DEFAULT_AGGREGATE_MOVE_RULE_H

#include <stdbool.h>
#include <stddef.h>

typedef struct ASTNode ASTNode;
typedef struct SemanticContext SemanticContext;
typedef struct Type Type;

/* A value of `type` is an aggregate: copying it copies a struct, tuple,
 * collection or payload enum by value and shares the storage it holds. */
bool semantic_default_aggregate_value(SemanticContext *ctx, const Type *type);
/* The call hand-off effect class (call_handoff_rule.def members) of a
 * default-mode formal with a body, from its final flow summary. False, with
 * no class, for any other formal. */
bool semantic_default_aggregate_formal_class(SemanticContext *ctx,
    ASTNode *callee, size_t formal, unsigned *members);
/* The same class read only from a final, current summary; false when the
 * summary was never demanded. It starts no analysis. */
bool semantic_default_aggregate_formal_class_settled(SemanticContext *ctx,
    ASTNode *callee, size_t formal, unsigned *members);
/* An own formal consumes its aggregate; a default formal moves when its
 * final flow summary changes, keeps, returns or releases shared storage. */
bool semantic_default_aggregate_formal_moves(SemanticContext *ctx, ASTNode *callee, size_t formal);
/* The same without starting an analysis; an unsettled class counts as moving. */
bool semantic_default_aggregate_formal_moves_settled(SemanticContext *ctx,
    ASTNode *callee, size_t formal, bool *settled);
/* A borrowed caller may hand storage through this default formal, but the
 * parameter-flow owner must carry the escape to the caller; this is not a
 * mutation/return/release that the move owner may repair with a copy. */
bool semantic_default_aggregate_formal_borrow_handoff(
    SemanticContext *ctx, ASTNode *callee, size_t formal);
/* The callee only reads that formal and returns it or a part of it. */
bool semantic_default_aggregate_formal_lends(SemanticContext *ctx, ASTNode *callee, size_t formal);
/* The callee's result may hold this default-mode argument or a part of it. */
bool semantic_default_aggregate_formal_returns(SemanticContext *ctx, ASTNode *callee, size_t formal);

#endif
