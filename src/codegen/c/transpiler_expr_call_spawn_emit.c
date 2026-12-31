#include "transpiler_expr_call_spawn_emit.h"

#include <string.h>

#include "../../compiler/mir/mir_decl_headers.h"
#include "../../parser/ast_api.h"
#include "../../semantic/builtin_kind.h"
#include "../../semantic/diag_codes.h"

#include "../codegen_match_variant_policy.h"
#include "transpiler_call_constructor_result_emit.h"
#include "transpiler_call_result_option_builtin_emit.h"
#include "transpiler_context.h"
#include "transpiler_expr_core_emit.h"
#include "transpiler_decl_lookup.h"
#include "transpiler_event_builtin_emit.h"
#include "transpiler_expr_builtin_dispatch.h"
#include "transpiler_expr_call_member_emit.h"
#include "transpiler_expr_call_user_emit.h"
#include "transpiler_expr_stdlib_builtin.h"
#include "transpiler_expr_stdlib_builtin_policy.h"
#include "transpiler_expr_stdlib_collection_support.h"
#include "transpiler_expr_type_infer.h"
#include "transpiler_format.h"

#include <stdlib.h>

static char *
emit_call_resolved(ASTNode *call, TranspilerCtx *ctx)
{
    ASTNode    *callee = ast_call_callee(call);
    BuiltinKind bk     = BUILTIN_NOT_BUILTIN;

    if (callee->type == AST_IDENTIFIER) {
        const char *callee_name = ast_identifier_name(callee);
        /* Only this call site's admitted binding can select a local; C also
         * pre-registers locals that are not yet in source scope. */
        if (ast_call_semantic_callee_value_binding_id(call) != 0)
            return emit_call_user_function(call, callee, ctx);
        /* Event invocation is a declared call, but it has a different ABI
         * from a function or intent. Its selected declaration, not its name,
         * must choose that ABI before the ordinary declared-call route. */
        uint32_t selected_id = ast_call_semantic_callee_decl_id(call);
        if (ast_call_semantic_callee_declared_callable(call)) {
            TranspilerSelectedCall selected =
                transpiler_selected_source_callable(ctx, call, callee_name);
            if (selected.kind == TRANSPILER_SELECTED_CALL_INVALID) {
                transpiler_set_backend_error_with_hints(ctx,
                    PGY_CODE_C_TYPE_UNSUPPORTED, PGY_CAUSE_C_TYPE_UNSUPPORTED,
                    PGY_FIX_USE_LLVM_BACKEND_OR_EXTEND_TRANSPILER,
                    "C backend: declared call '%s' has conflicting target identity",
                    callee_name);
                return NULL;
            }
            if (selected.kind == TRANSPILER_SELECTED_CALL_EVENT) {
                char *invocation = emit_call_event_builtin(call, callee, ctx);
                if (invocation == NULL)
                    transpiler_set_backend_error_with_hints(ctx,
                        PGY_CODE_C_TYPE_UNSUPPORTED,
                        PGY_CAUSE_C_TYPE_UNSUPPORTED,
                        PGY_FIX_USE_LLVM_BACKEND_OR_EXTEND_TRANSPILER,
                        "C backend: selected event '%s' could not be emitted",
                        callee_name);
                return invocation;
            }
            return emit_call_user_function(call, callee, ctx);
        }
        if (selected_id != 0) {
            char *constructor = emit_call_domain_constructor(call, callee, ctx);
            if (constructor != NULL || ctx->backend_error != NULL)
                return constructor;
            transpiler_set_backend_error_with_hints(ctx,
                PGY_CODE_C_TYPE_UNSUPPORTED, PGY_CAUSE_C_TYPE_UNSUPPORTED,
                PGY_FIX_USE_LLVM_BACKEND_OR_EXTEND_TRANSPILER,
                "C backend: selected source call '%s' is not an admitted constructor",
                callee_name);
            return NULL;
        }
        bk = builtin_resolve(callee_name);
        if ((bk == BUILTIN_BOX || bk == BUILTIN_RC_NEW)
            && transpiler_projection_nominal_decl_exists_local(
                ctx, callee_name)) {
            bk = BUILTIN_NOT_BUILTIN;
        }
    }

    bool handled = false;
    char *result = emit_call_builtin_dispatch(call, bk, ctx, &handled);
    if (handled || ctx->backend_error != NULL)
        return result;

    result = emit_call_domain_constructor(call, callee, ctx);
    if (result != NULL || ctx->backend_error != NULL)
        return result;
    result = emit_call_result_option_builtin(call, callee, ctx, &handled);
    if (handled || ctx->backend_error != NULL)
        return result;
    result = emit_call_stdlib_builtin(call, callee, ctx);
    if (result != NULL || ctx->backend_error != NULL)
        return result;
    result = emit_call_member_style(call, callee, ctx);
    if (result != NULL || ctx->backend_error != NULL)
        return result;
    return emit_call_user_function(call, callee, ctx);
}

/* Pergyra evaluates call arguments left to right. C leaves the order
 * unspecified and GCC evaluates right to left, so a builtin or stdlib call
 * with two or more arguments, one of them more than a literal or a local
 * read, binds every argument that can cause or observe an effect to a
 * temporary in source order, as ordered user calls and binary operands
 * already do (docs/205 §11). The builtin emitter reads each temporary through
 * emit_expression. Literals stay in place; so do a builtin's non-scalar
 * reads, whose storage the emitter may take the address of. A constructor
 * copies the value into its field, so a later argument that may change it
 * finds it read. An empty collection literal
 * and None have no operand to order and lower only against their parameter or
 * field type, so they stay in place too. */
static bool
emit_call_arg_is_none(const ASTNode *arg)
{
    if (arg != NULL && arg->type == AST_CALL && ast_call_arg_count(arg) == 0)
        arg = ast_call_callee(arg);
    return arg != NULL && arg->type == AST_IDENTIFIER
        && strcmp(ast_identifier_name(arg), "None") == 0;
}

/* What an argument evaluates. Ok, Err and Some only wrap their operand, and
 * lower against their parameter or field type, so the wrapper stays in place
 * and its operand is the one to order. */
static ASTNode *
emit_call_arg_evaluated(ASTNode *arg)
{
    while (arg != NULL && arg->type == AST_CALL && ast_call_arg_count(arg) == 1
           && ast_call_semantic_callee_decl_id(arg) == 0
           && ast_call_semantic_callee_value_binding_id(arg) == 0
           && ast_call_callee(arg) != NULL
           && ast_call_callee(arg)->type == AST_IDENTIFIER
           && pgy_codegen_match_variant_is_builtin(
                  pgy_codegen_match_variant_lookup(
                      ast_identifier_name(ast_call_callee(arg)))))
        arg = ast_call_argument(arg, 0);
    return arg;
}

static bool
emit_call_arg_is_literal(const ASTNode *arg)
{
    return arg != NULL && (arg->type == AST_NUMBER || arg->type == AST_STRING
        || arg->type == AST_BOOLEAN
        || (arg->type == AST_ARRAY_LITERAL && ast_array_literal_count(arg) == 0)
        || (arg->type == AST_SET_LITERAL && ast_set_literal_count(arg) == 0)
        || (arg->type == AST_MAP_LITERAL && ast_map_literal_count(arg) == 0)
        || emit_call_arg_is_none(arg));
}

static bool
emit_call_arg_is_read(const ASTNode *arg)
{
    return arg != NULL && (arg->type == AST_IDENTIFIER
        || (arg->type == AST_MEMBER_ACCESS && ast_member_object(arg) != NULL
            && ast_member_object(arg)->type == AST_IDENTIFIER));
}

static bool
emit_call_arg_is_scalar(TranspilerCtx *ctx, ASTNode *arg)
{
    static const char *const scalars[] = {
        "Int", "Long", "Float", "Double", "Bool", "String",
    };
    const char *type = transpiler_expr_infer_type_name(ctx, arg);
    for (size_t i = 0; type != NULL && i < sizeof(scalars) / sizeof(scalars[0]); i++) {
        if (strcmp(type, scalars[i]) == 0)
            return true;
    }
    return false;
}

/* ArrayPush and ArraySet mutate the exact receiver storage. When another
 * argument is effectful, ordered-call lowering must preserve that lvalue as an
 * address, not snapshot the Array<T> descriptor into a value temporary. */
static bool
emit_call_arg_requires_array_storage_address(ASTNode *call, size_t index,
                                             ASTNode *arg)
{
    ASTNode *callee;
    TranspilerArrayStdlibOp op;

    if (call == NULL || index != 0
        || !transpiler_expr_is_c_addressable_storage(arg))
        return false;
    callee = ast_call_callee(call);
    if (callee == NULL || callee->type != AST_IDENTIFIER
        || ast_call_semantic_callee_value_binding_id(call) != 0
        || ast_call_semantic_callee_declared_callable(call))
        return false;
    op = transpiler_array_lookup(ast_identifier_name(callee),
                                 ast_call_arg_count(call));
    return op == TRANSPILER_ARRAY_OP_PUSH
        || op == TRANSPILER_ARRAY_OP_PUSH_OWNED_STRING
        || op == TRANSPILER_ARRAY_OP_SET;
}

/* A constructor's argument `index` is read before a later one runs a call. */
static bool
emit_constructor_arg_read_before_effect(ASTNode *call, size_t index)
{
    if (ast_call_semantic_callee_decl_id(call) == 0)
        return false;
    for (size_t i = index + 1; i < ast_call_arg_count(call); i++) {
        ASTNode *arg = emit_call_arg_evaluated(ast_call_argument(call, i));
        if (!emit_call_arg_is_literal(arg) && !emit_call_arg_is_read(arg))
            return true;
    }
    return false;
}

static bool
emit_call_args_need_order(ASTNode *call)
{
    size_t non_literal = 0;
    bool effectful = false;
    for (size_t i = 0; i < ast_call_arg_count(call); i++) {
        ASTNode *arg = emit_call_arg_evaluated(ast_call_argument(call, i));
        if (!emit_call_arg_is_literal(arg))
            non_literal++;
        if (!emit_call_arg_is_literal(arg) && !emit_call_arg_is_read(arg))
            effectful = true;
    }
    return non_literal >= 2 && effectful;
}

/* One bound argument: the temporary that holds it, and the text that reads
 * it, which goes through that temporary's address for a growing Array. */
typedef struct {
    const ASTNode *node;
    size_t index;
    char storage[44];
    char name[48];
    unsigned uses;
} TranspilerOrderedArgument;

struct TranspilerOrderedCall {
    struct TranspilerOrderedCall *outer;
    TranspilerOrderedArgument *arguments;
    size_t count;
};

const char *
transpiler_ordered_argument_name(TranspilerCtx *ctx, const ASTNode *node)
{
    for (struct TranspilerOrderedCall *call = ctx != NULL ? ctx->ordered_call : NULL;
         call != NULL; call = call->outer) {
        for (size_t i = call->count; i > 0; i--) {
            if (call->arguments[i - 1].node == node) {
                call->arguments[i - 1].uses++;
                return call->arguments[i - 1].name;
            }
        }
    }
    return NULL;
}

static char *
emit_call_ordered(ASTNode *call, TranspilerCtx *ctx)
{
    size_t count = ast_call_arg_count(call);
    struct TranspilerOrderedCall frame = { ctx->ordered_call, NULL, 0 };
    CodeBuf *prefix = codebuf_create();
    char *inner = NULL;
    char *result = NULL;

    frame.arguments = calloc(count > 0 ? count : 1, sizeof(*frame.arguments));
    if (prefix == NULL || frame.arguments == NULL)
        goto done;
    for (size_t i = 0; i < count; i++) {
        ASTNode *written = ast_call_argument(call, i);
        ASTNode *arg = emit_call_arg_evaluated(written);
        bool bind_storage_address = arg == written &&
            emit_call_arg_requires_array_storage_address(call, i, arg);
        TranspilerOrderedArgument *bound = &frame.arguments[frame.count];
        char *text;
        if (emit_call_arg_is_literal(arg)
            || (!bind_storage_address && emit_call_arg_is_read(arg)
                && !emit_call_arg_is_scalar(ctx, arg)
                && !emit_constructor_arg_read_before_effect(call, i)))
            continue;
        text = emit_expression(arg, ctx);
        if (text == NULL)
            goto done;
        snprintf(bound->storage, sizeof(bound->storage),
            "__pgy_seq_%u_%zu", (unsigned)ast_node_stable_id(call), i);
        if (bind_storage_address) {
            snprintf(bound->name, sizeof(bound->name), "(*%s)", bound->storage);
            codebuf_write(prefix, "__auto_type %s = &(%s); ",
                bound->storage, text);
        } else {
            memcpy(bound->name, bound->storage, sizeof(bound->storage));
            codebuf_write(prefix, "__auto_type %s = (%s); ",
                bound->storage, text);
        }
        free(text);
        bound->node = arg;
        bound->index = i;
        frame.count++;
    }
    ctx->ordered_call = &frame;
    inner = emit_call_resolved(call, ctx);
    ctx->ordered_call = frame.outer;
    for (size_t b = 0; inner != NULL && b < frame.count; b++) {
        if (frame.arguments[b].uses == 0) {
            /* The emitter reached this argument some other way, so its text
             * would run twice; refuse instead of reordering silently. */
            transpiler_set_backend_error_with_hints(ctx,
                PGY_CODE_C_TYPE_UNSUPPORTED, PGY_CAUSE_C_TYPE_UNSUPPORTED,
                PGY_FIX_USE_LLVM_BACKEND_OR_EXTEND_TRANSPILER,
                "C backend: call '%s' did not read argument %zu through its ordered temporary",
                ast_call_callee(call)->type == AST_IDENTIFIER
                    ? ast_identifier_name(ast_call_callee(call)) : "<call>",
                frame.arguments[b].index + 1);
            free(inner);
            inner = NULL;
        }
    }
    if (inner == NULL)
        goto done;
    unsigned plan = transpiler_string_releases(ctx, call);
    if (plan & PGY_STRING_RELEASE_MASK) {
        const char *operands[PGY_STRING_OPERANDS] = {0};
        for (size_t b = 0; b < frame.count; b++)
            if (frame.arguments[b].index < PGY_STRING_OPERANDS
                && frame.arguments[b].node
                    == ast_call_argument(call, frame.arguments[b].index))
                operands[frame.arguments[b].index] = frame.arguments[b].storage;
        char *consumed = transpiler_consume_string_operands(call, plan, inner, operands);
        free(inner);
        inner = consumed;
        if (!inner) goto done;
    }
    result = frame.count == 0 ? inner
        : strdup_fmt("({ %s%s; })", prefix->data != NULL ? prefix->data : "", inner);
    if (result != inner)
        free(inner);
done:
    free(frame.arguments);
    codebuf_destroy(prefix);
    return result;
}

char *
emit_call(ASTNode *call, TranspilerCtx *ctx)
{
    ASTNode *callee = ast_call_callee(call);

    if (callee != NULL && callee->type == AST_IDENTIFIER
        && ast_call_semantic_callee_value_binding_id(call) == 0
        && !ast_call_semantic_callee_declared_callable(call)
        && (emit_call_args_need_order(call) ||
            (transpiler_string_releases(ctx, call) & PGY_STRING_RELEASE_MASK)))
        return emit_call_ordered(call, ctx);
    return emit_call_resolved(call, ctx);
}
