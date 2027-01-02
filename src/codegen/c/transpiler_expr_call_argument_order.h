#ifndef PGY_SRC_CODEGEN_TRANSPILER_EXPR_CALL_ARGUMENT_ORDER_H
#define PGY_SRC_CODEGEN_TRANSPILER_EXPR_CALL_ARGUMENT_ORDER_H

#include "../transpiler.h"

/* Bind argument pieces [starts[i], ends[i]) of `args` to temporaries in
 * source order when C would otherwise choose their order, or when `ordered`
 * says the caller needs their names. An argument whose parts the others
 * take (mir_value_give_is_late) comes last. Returns the
 * temporaries' declarations, "" when no order is needed, NULL on failure. */
char *transpiler_user_call_order_args(ASTNode *call, CodeBuf *args,
                                      const size_t *starts, const size_t *ends,
                                      const bool *inline_piece, bool ordered,
                                      const MIRValueCopies *copies);

/* Take `result`, the text of a call whose arguments have those names, and
 * return it followed by the releases `releases` names. */
char *transpiler_user_call_release_args(const ASTNode *call, unsigned releases,
                                        char *result, const bool *inline_piece);

#endif
