#ifndef PGY_TYPE_CHECKER_REFERENCE_ARGUMENT_H
#define PGY_TYPE_CHECKER_REFERENCE_ARGUMENT_H

#include "type_checker_internal.h"

void semantic_check_inout_argument_place(ASTNode *call, ASTNode *callee,
    size_t index, size_t formal, SemanticContext *ctx);
void semantic_check_reference_argument(ASTNode *call, ASTNode *callee,
    size_t index, size_t formal, Type *type, SemanticContext *ctx);

#endif
