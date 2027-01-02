/* The order a user call evaluates its arguments in, and what it releases
 * once it has read them. */
#include "transpiler_expr_call_argument_order.h"

#include <stdio.h>
#include <stdlib.h>

#include "../../common/string_compat.h"
#include "../../compiler/mir/mir_value_release.h"
#include "../../semantic/string_lifetime.h"
#include "transpiler_expr_core_emit.h"

/* An argument whose value cannot change while its siblings evaluate: a
 * binding, a literal, or a field of a binding. */
static bool
transpiler_user_call_arg_is_simple(const ASTNode *arg)
{
    if (arg == NULL || arg->type == AST_IDENTIFIER || arg->type == AST_NUMBER
        || arg->type == AST_STRING || arg->type == AST_BOOLEAN)
        return true;
    return arg->type == AST_MEMBER_ACCESS
        && ast_member_object(arg) != NULL
        && ast_member_object(arg)->type == AST_IDENTIFIER;
}

/* C leaves argument evaluation order unspecified and GCC evaluates right to
 * left, while the language and LLVM evaluate left to right. When any of two
 * or more arguments could change or observe another, bind each argument text
 * in `args` (pieces [starts[i], ends[i])) to a temporary in order, as binary
 * operands already are, and rewrite `args` to the temporaries. A slot
 * argument (`inline_piece`) has no effects and stays in place. Returns the
 * temporaries' declarations, "" when no ordering is needed, and NULL on
 * OOM or when the pieces are not separated by exactly ", ". */
char *
transpiler_user_call_order_args(ASTNode *call, CodeBuf *args,
                                const size_t *starts, const size_t *ends,
                                const bool *inline_piece, bool ordered,
                                const MIRValueCopies *copies)
{
    size_t count = ast_call_arg_count(call);
    for (size_t i = 0; count >= 2 && i < count; i++)
        ordered = ordered || !transpiler_user_call_arg_is_simple(
            ast_call_argument(call, i))
            || mir_value_give_is_late(copies, ast_call_argument(call, i));
    if (!ordered || args->data == NULL)
        return pergyra_strdup("");
    for (size_t i = 0; i < count; i++) {
        if (starts[i] > ends[i] || ends[i] > args->len
            || (i > 0 && (ends[i - 1] + 2 != starts[i]
                || args->data[ends[i - 1]] != ','
                || args->data[ends[i - 1] + 1] != ' ')))
            return NULL;
    }
    CodeBuf *prefix = codebuf_create();
    CodeBuf *rewritten = codebuf_create();
    char *result = NULL;
    if (prefix == NULL || rewritten == NULL)
        goto done;
    if (starts[0] > 0)
        codebuf_write(rewritten, "%.*s", (int)starts[0], args->data);
    for (size_t i = 0; i < count; i++) {
        int length = (int)(ends[i] - starts[i]);
        if (i > 0)
            codebuf_write(rewritten, ", ");
        if (inline_piece[i]) {
            codebuf_write(rewritten, "%.*s", length, args->data + starts[i]);
            continue;
        }
        codebuf_write(rewritten, "__pgy_arg_%u_%zu",
            (unsigned)ast_node_stable_id(call), i);
    }
    for (size_t k = 0; k < count * 2; k++) {
        size_t i = k % count;
        if (inline_piece[i]
            || mir_value_give_is_late(copies, ast_call_argument(call, i)) != (k >= count))
            continue;
        codebuf_write(prefix, "__auto_type __pgy_arg_%u_%zu = (%.*s); ",
            (unsigned)ast_node_stable_id(call), i,
            (int)(ends[i] - starts[i]), args->data + starts[i]);
    }
    args->len = 0;
    args->data[0] = '\0';
    codebuf_write(args, "%s", rewritten->data != NULL ? rewritten->data : "");
    result = pergyra_strdup(prefix->data != NULL ? prefix->data : "");
done:
    codebuf_destroy(prefix);
    codebuf_destroy(rewritten);
    return result;
}

char *
transpiler_user_call_release_args(const ASTNode *call, unsigned releases,
                                  char *result, const bool *inline_piece)
{
    char names[PGY_STRING_OPERANDS][48];
    const char *operands[PGY_STRING_OPERANDS] = {0};
    if (result == NULL || !(releases & PGY_STRING_RELEASE_MASK)) return result;
    for (size_t i = 0; i < PGY_STRING_OPERANDS && i < ast_call_arg_count(call); i++) {
        snprintf(names[i], sizeof(names[i]), "__pgy_arg_%u_%zu",
            (unsigned)ast_node_stable_id(call), i);
        if (!inline_piece[i]) operands[i] = names[i];
    }
    char *consumed = transpiler_consume_string_operands(call, releases, result, operands);
    free(result);
    return consumed;
}
