#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#include "../../compiler/mir/mir_decl_headers.h"
#include "../../parser/ast_api.h"
#include "../../common/string_compat.h"
#include "../../compiler/mir/mir_string_result.h"
#include "../../semantic/diag_codes.h"
#include "../transpiler.h"
#include "transpiler_call_subject_arg_policy.h"
#include "transpiler_context.h"
#include "transpiler_decl_lookup.h"
#include "transpiler_expr_type_infer.h"
#include "transpiler_format.h"
#include "transpiler_generic_binding_query.h"
#include "transpiler_generic_specialization_emit.h"
#include "transpiler_host_self_policy.h"
#include "transpiler_inventory_view.h"
#include "transpiler_mir_signature.h"
#include "transpiler_mir_inventory_intent_collect.h"
#include "transpiler_slot_target.h"
#include "transpiler_symbols.h"
#include "transpiler_type_render.h"

static char *
transpiler_user_call_emit_part(TranspilerCtx *ctx,
                               ASTNode *expr,
                               const char *call_name,
                               const char *role)
{
    char *rendered = emit_expression(expr, ctx);

    if (rendered != NULL)
        return rendered;

    transpiler_set_backend_error_with_hints(
        ctx,
        PGY_CODE_C_TYPE_UNSUPPORTED,
        PGY_CAUSE_C_TYPE_UNSUPPORTED,
        PGY_FIX_USE_LLVM_BACKEND_OR_EXTEND_TRANSPILER,
        "C backend: user call %s could not lower %s expression",
        call_name != NULL ? call_name : "(anonymous-call)",
        role != NULL ? role : "operand");
    return NULL;
}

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
                                const bool *inline_piece)
{
    size_t count = ast_call_arg_count(call);
    bool ordered = false;
    for (size_t i = 0; count >= 2 && i < count; i++)
        ordered = ordered || !transpiler_user_call_arg_is_simple(
            ast_call_argument(call, i));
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
        codebuf_write(prefix, "__auto_type __pgy_arg_%u_%zu = (%.*s); ",
            (unsigned)ast_node_stable_id(call), i, length, args->data + starts[i]);
        codebuf_write(rewritten, "__pgy_arg_%u_%zu",
            (unsigned)ast_node_stable_id(call), i);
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
emit_call_user_function(ASTNode *call, ASTNode *callee, TranspilerCtx *ctx)
{
    const char *callee_name = ast_identifier_name(callee);
    bool local_callee = ast_call_semantic_callee_value_binding_id(call) != 0;
    TypedVarEntry *callee_binding = local_callee
        ? lookup_typed_entry(ctx, callee_name) : NULL;
    if (local_callee && callee_binding == NULL) {
        transpiler_set_mir_inventory_missing(ctx,
            "C backend admitted local call '%s' requires binding metadata",
            callee_name);
        return NULL;
    }
    const char *callee_var_type = callee_binding != NULL
        ? callee_binding->type_name : NULL;
    const MIRCallableSig *callee_signature = callee_binding != NULL
        ? callee_binding->callable_sig : NULL;
    bool callee_is_closure = callee_var_type != NULL
        && strncmp(callee_var_type, "pgy_lambda_clo_", 15) == 0;
    if (local_callee && !callee_is_closure
        && callee_signature == NULL
        && strncmp(callee_var_type, "func(", 5) != 0) {
        transpiler_set_mir_inventory_missing(ctx,
            "C backend local call '%s' requires callable type metadata",
            callee_name);
        return NULL;
    }
    if (callee_signature != NULL
        && (!callee_signature->is_callable
            || callee_signature->param_count != ast_call_arg_count(call))) {
        transpiler_set_mir_inventory_missing(ctx,
            "C backend local call '%s' disagrees with its callable signature",
            callee_name);
        return NULL;
    }
    ASTNode *decl = NULL;
    const MIRRoutine *selected_alias_routine = NULL;
    /* The checker resolved this spelling to a stdlib runtime operation: no
     * declaration and no local value own it. The C runtime defines it under
     * the same name, so it is called by name. Any other identifier call
     * needs its selected declaration. */
    bool stdlib_runtime_call = callee->type == AST_IDENTIFIER && !local_callee
        && ast_call_semantic_callee_is_stdlib(call)
        && !ast_call_semantic_callee_declared_callable(call)
        && ast_call_semantic_callee_decl_id(call) == 0;
    if (callee->type == AST_IDENTIFIER && !local_callee
        && !stdlib_runtime_call) {
        TranspilerSelectedCall selected =
            transpiler_selected_source_callable(ctx, call, callee_name);
        ASTNode *host_decl = transpiler_current_host_decl_local(ctx);
        const char *host_name = transpiler_decl_name_local(host_decl);
        bool selected_host =
            selected.kind == TRANSPILER_SELECTED_CALL_HOST_METHOD;
        const MIRDeclMethod *host_method_meta = selected.host_method;
        decl = selected.decl;
        selected_alias_routine = selected.alias;
        if (selected.kind == TRANSPILER_SELECTED_CALL_INVALID
            || selected.kind == TRANSPILER_SELECTED_CALL_EVENT) {
            transpiler_set_mir_inventory_missing(ctx,
                "MIR-only C path missing selected callable declaration for '%s'",
                callee_name != NULL ? callee_name : "(anonymous)");
            return NULL;
        }
        if (selected_host && host_name != NULL) {
            size_t hosted_starts[64];
            size_t hosted_ends[64];
            bool hosted_inline[64] = {false};
            if (ast_call_arg_count(call) > 64) {
                transpiler_set_backend_error_with_hints(ctx,
                    PGY_CODE_C_TYPE_UNSUPPORTED, PGY_CAUSE_C_TYPE_UNSUPPORTED,
                    PGY_FIX_USE_LLVM_BACKEND_OR_EXTEND_TRANSPILER,
                    "C backend: hosted call '%s' has more than 64 arguments",
                    callee_name != NULL ? callee_name : "<call>");
                return NULL;
            }
            CodeBuf *args_buf = codebuf_create();
            codebuf_write(args_buf, "self");
            for (size_t i = 0; i < ast_call_arg_count(call); i++) {
                ASTNode *arg_node = ast_call_argument(call, i);
                const char *arg_type =
                    transpiler_expr_infer_type_name(ctx, arg_node);
                char *arg;
                if (arg_type != NULL && strcmp(arg_type, "Void") == 0) {
                    transpiler_set_backend_error_with_hints(ctx,
                        PGY_CODE_C_TYPE_UNSUPPORTED,
                        PGY_CAUSE_C_TYPE_UNSUPPORTED,
                        PGY_FIX_ALIGN_ARG_TYPE,
                        "C backend: hosted method '%s.%s' cannot consume a Void expression as argument %zu",
                        host_name,
                        callee_name != NULL ? callee_name : "<call>",
                        i + 1);
                    codebuf_destroy(args_buf);
                    return NULL;
                }
                arg = transpiler_user_call_emit_part(ctx, arg_node,
                    callee_name, "hosted method argument");
                if (arg == NULL) {
                    codebuf_destroy(args_buf);
                    return NULL;
                }
                /* A subject parameter is a slot handle: the hosted method
                 * takes it by pointer, as a receiver-qualified call does. */
                FuncParam *param = NULL;
                const char *param_type_name = NULL;
                {
                    size_t param_index = i;
                    size_t param_count =
                        transpiler_mir_decl_method_param_count(host_method_meta);
                    FuncParam *first = param_count > 0
                        ? transpiler_mir_decl_method_param(host_method_meta, 0)
                        : NULL;
                    if (first != NULL && first->name != NULL
                        && strcmp(first->name, "self") == 0)
                        param_index++;
                    if (param_index < param_count) {
                        param = transpiler_mir_decl_method_param(
                            host_method_meta, param_index);
                        param_type_name =
                            transpiler_mir_decl_method_param_type_name(
                                host_method_meta, param_index);
                    }
                }
                bool pass_subject_address =
                    transpiler_call_arg_needs_subject_address(
                        ctx, param, param_type_name, NULL, NULL)
                    && !transpiler_call_arg_is_indirect_ref(ctx, arg_node);
                if (pass_subject_address
                    && !transpiler_call_arg_can_take_subject_address(ctx, arg_node)) {
                    transpiler_set_backend_error_with_hints(ctx,
                        PGY_CODE_C_TYPE_UNSUPPORTED,
                        PGY_CAUSE_C_TYPE_UNSUPPORTED,
                        PGY_FIX_BIND_TO_NAMED_VARIABLE_BEFORE_MOVE,
                        "C backend: subject argument %zu for hosted method '%s.%s' requires addressable storage",
                        i + 1, host_name,
                        callee_name != NULL ? callee_name : "<call>");
                    free(arg);
                    codebuf_destroy(args_buf);
                    return NULL;
                }
                codebuf_write(args_buf, ", ");
                hosted_starts[i] = args_buf->len;
                if (pass_subject_address)
                    codebuf_write(args_buf, "&(%s)", arg);
                else
                    codebuf_write(args_buf, "%s", arg);
                hosted_ends[i] = args_buf->len;
                free(arg);
            }
            {
                char *hosted_prefix = transpiler_user_call_order_args(
                    call, args_buf, hosted_starts, hosted_ends, hosted_inline);
                char *result = hosted_prefix == NULL ? NULL
                    : hosted_prefix[0] != '\0'
                    ? strdup_fmt("({ %s%s_%s(%s); })", hosted_prefix,
                        host_name, callee_name, args_buf->data)
                    : strdup_fmt("%s_%s(%s)",
                        host_name, callee_name, args_buf->data);
                if (hosted_prefix == NULL)
                    transpiler_set_backend_error_with_hints(ctx,
                        PGY_CODE_C_TYPE_UNSUPPORTED, PGY_CAUSE_C_TYPE_UNSUPPORTED,
                        PGY_FIX_USE_LLVM_BACKEND_OR_EXTEND_TRANSPILER,
                        "C backend: ordered arguments for '%s.%s' could not be built",
                        host_name, callee_name != NULL ? callee_name : "<call>");
                free(hosted_prefix);
                codebuf_destroy(args_buf);
                return result;
            }
        }
    }

    char *callee_str = NULL;
    const MIRRoutine *intent_routine = NULL;
    IntentBindingMetadataView binding_metadata = {0};
    size_t binding_meta_count = 0;
    const MIRRoutine *callee_routine = selected_alias_routine;
    bool callee_has_mir_signature = false;
    bool callee_is_generic_func = false;
    bool callee_is_extern_func = false;
    bool mir_requires_routine = false;
    bool mir_only_intent = false;
    GenericBindingEntry callee_bindings[MAX_GENERIC_BINDINGS];
    size_t callee_binding_count = 0;
    if (callee->type == AST_IDENTIFIER) {
        if (decl != NULL && decl->type == AST_FUNC_DECL) {
            callee_routine = transpiler_find_mir_function(ctx, decl);
            callee_is_generic_func =
                transpiler_mir_or_ast_function_is_generic(callee_routine,
                    decl);
        }
        if (decl != NULL && decl->type == AST_FUNC_DECL
            && callee_is_generic_func) {
            callee_is_generic_func = true;
            const char *specialized_name =
                ensure_generic_specialization(ctx, decl, call);
            if (specialized_name == NULL)
                return NULL;
            if (!transpiler_generic_call_bindings_from_mir(ctx, decl, call,
                    callee_bindings, &callee_binding_count)) {
                transpiler_set_mir_inventory_missing(ctx,
                    "C generic call parameter carriage requires MIR specialization facts for '%s'",
                    callee_name);
                return NULL;
            }
            callee_str = pergyra_strdup(specialized_name);
        }
    }
    if (callee_str == NULL)
        callee_str = transpiler_user_call_emit_part(ctx, callee,
            callee_name, "callee");
    if (callee_str == NULL)
        return NULL;

    if (decl != NULL && decl->type == AST_FUNC_DECL)
        callee_is_extern_func = transpiler_decl_is_extern_function(ctx, decl);

    if ((decl != NULL && decl->type == AST_FUNC_DECL
            || selected_alias_routine != NULL)
        && !callee_is_extern_func
        && transpiler_active_has_mir(ctx)) {
        if (callee_routine == NULL) {
            transpiler_set_mir_inventory_missing(ctx,
                "MIR-only C path missing user-call routine for '%s'",
                callee_name != NULL ? callee_name : "(anonymous-call)");
            free(callee_str);
            return NULL;
        }
        if (!transpiler_mir_routine_signature_metadata_complete_for(ctx,
                callee_routine, decl,
                TRANSPILER_MIR_SIGNATURE_REQUIRE_PARAM_TYPE_NAMES,
                "MIR-only C path missing user-call signature metadata for '%s'",
                NULL,
                "MIR-only C path missing user-call parameter type-name metadata for '%s'")) {
            free(callee_str);
            return NULL;
        }
        callee_has_mir_signature = true;
    }

    if (decl != NULL && decl->type == AST_INTENT_DECL) {
        size_t intent_step_count = ast_intent_decl_step_count(decl);
        mir_requires_routine = transpiler_active_has_mir(ctx) && intent_step_count > 0;
        intent_routine = transpiler_find_mir_intent(ctx, decl);
        if (mir_requires_routine && intent_routine == NULL) {
            transpiler_set_mir_inventory_missing(ctx,
                "MIR-only C path missing intent routine for call target '%s'",
                callee_name != NULL ? callee_name : "(anonymous-intent)");
            free(callee_str);
            return NULL;
        }
        mir_only_intent = intent_routine != NULL;
        if (intent_routine != NULL) {
            binding_meta_count = transpiler_collect_mir_intent_bindings(
                intent_routine, &binding_metadata);
        }
        if (mir_only_intent) {
            for (size_t i = 0; i < binding_meta_count; i++) {
                if (!intent_binding_metadata_view_has_complete_row(
                        &binding_metadata, i)) {
                    transpiler_set_mir_inventory_missing(ctx,
                        "MIR-only C path has incomplete ordered intent binding metadata for call target '%s'",
                        callee_name != NULL ? callee_name : "(anonymous-intent)");
                    free(callee_str);
                    intent_binding_metadata_view_dispose(&binding_metadata);
                    return NULL;
                }
                if (!intent_binding_metadata_kind_is_supported(
                        intent_binding_metadata_view_kind_at(
                            &binding_metadata, i))) {
                    transpiler_set_mir_inventory_missing(ctx,
                        "MIR-only C path has invalid ordered intent binding metadata for call target '%s'",
                        callee_name != NULL ? callee_name : "(anonymous-intent)");
                    free(callee_str);
                    intent_binding_metadata_view_dispose(&binding_metadata);
                    return NULL;
                }
            }
            if (ast_call_arg_count(call) != binding_meta_count) {
                transpiler_set_backend_error_with_hints(ctx,
                    PGY_CODE_C_TYPE_UNSUPPORTED,
                    PGY_CAUSE_C_TYPE_UNSUPPORTED,
                    PGY_FIX_ALIGN_ARG_TYPE,
                    "C backend: MIR-backed intent call '%s' expects %zu argument(s), got %zu",
                    callee_name != NULL ? callee_name : "(anonymous-intent)",
                    binding_meta_count,
                    ast_call_arg_count(call));
                free(callee_str);
                intent_binding_metadata_view_dispose(&binding_metadata);
                return NULL;
            }
        }
    }

    /* Each argument's text ends at arg_ends[i]; a later one starts after
     * the ", " separator (transpiler_user_call_order_args). */
    size_t arg_starts[64];
    size_t arg_ends[64];
    bool arg_inline[64];
    if (ast_call_arg_count(call) > 64) {
        transpiler_set_backend_error_with_hints(ctx,
            PGY_CODE_C_TYPE_UNSUPPORTED, PGY_CAUSE_C_TYPE_UNSUPPORTED,
            PGY_FIX_USE_LLVM_BACKEND_OR_EXTEND_TRANSPILER,
            "C backend: call '%s' has more than 64 arguments",
            callee_name != NULL ? callee_name : "<call>");
        free(callee_str);
        intent_binding_metadata_view_dispose(&binding_metadata);
        return NULL;
    }
    CodeBuf *args_buf = codebuf_create();
    for (size_t i = 0; i < ast_call_arg_count(call); i++) {
        ASTNode *arg_node = ast_call_argument(call, i);
        FuncParam *param = NULL;
        const char *param_type_name = NULL;
        char concrete_param_type[sizeof(callee_bindings[0].concrete_type)];
        ASTNode *intent_param_type = NULL;
        const char *intent_param_type_name = NULL;
        bool handled = false;
        char *arg = NULL;
        MIRParamCarriage carriage = MIR_PARAM_CARRIAGE_VALUE;
        MIRParamResourceKind resource_kind = MIR_PARAM_RESOURCE_NONE;
        bool pass_indirect = false;

        if ((decl != NULL && decl->type == AST_FUNC_DECL)
            || selected_alias_routine != NULL) {
            if (callee_has_mir_signature) {
                if (i < transpiler_mir_routine_param_count(callee_routine)) {
                    param = transpiler_mir_routine_param(callee_routine, i);
                    param_type_name =
                        transpiler_mir_routine_param_type_name(
                            callee_routine, i);
                }
            } else if (callee_is_extern_func
                       && i < ast_func_param_count(decl)) {
                param = ast_func_param(decl, i);
            }
        }
        if (callee_is_generic_func && param_type_name != NULL) {
            char *actual = transpiler_generic_type_name_with_bindings(
                param_type_name, callee_bindings, callee_binding_count);
            bool copied = actual != NULL && pergyra_str_copy(concrete_param_type,
                sizeof(concrete_param_type), actual);
            free(actual);
            if (!copied) {
                transpiler_set_mir_inventory_missing(ctx,
                    "C generic call parameter requires a representable concrete MIR type for '%s'",
                    callee_name);
                free(callee_str);
                intent_binding_metadata_view_dispose(&binding_metadata);
                codebuf_destroy(args_buf);
                return NULL;
            }
            param_type_name = concrete_param_type;
        }
        if (param != NULL) {
            carriage = callee_has_mir_signature
                ? transpiler_mir_routine_param_carriage(callee_routine, i)
                : mir_param_carriage_from_source_mode(param->mode);
            pass_indirect = callee_has_mir_signature
                && transpiler_mir_routine_param_passes_indirect(
                    callee_routine, i);
            if (callee_has_mir_signature) {
                resource_kind =
                    transpiler_mir_routine_param_resource_kind(
                        callee_routine, i);
            }
        }

        if (decl != NULL && decl->type == AST_INTENT_DECL) {
            if (mir_only_intent) {
                if (i >= binding_meta_count) {
                    transpiler_set_mir_inventory_missing(ctx,
                        "MIR-only C path missing ordered intent binding metadata for call target '%s'",
                        callee_name != NULL ? callee_name : "(anonymous-intent)");
                } else if (intent_binding_metadata_view_row_is_kind(
                               &binding_metadata, i, "participant")) {
                    intent_param_type_name =
                        intent_binding_metadata_view_type_at(
                            &binding_metadata, i);
                } else if (intent_binding_metadata_view_row_is_kind(
                               &binding_metadata, i, "value")) {
                    intent_param_type_name =
                        intent_binding_metadata_view_type_at(
                            &binding_metadata, i);
                } else {
                    transpiler_set_mir_inventory_missing(ctx,
                        "MIR-only C path has invalid ordered intent binding metadata for call target '%s'",
                        callee_name != NULL ? callee_name : "(anonymous-intent)");
                }
            } else {
                size_t explicit_binding_count = ast_intent_decl_binding_count(decl);
                size_t involve_count = ast_intent_decl_involve_count(decl);
                size_t value_count = ast_intent_decl_value_count(decl);
                size_t binding_count = explicit_binding_count > 0
                    ? explicit_binding_count
                    : (involve_count + value_count);
                ASTNode **bindings = ast_intent_decl_bindings(decl, NULL);
                ASTNode **involves = ast_intent_decl_involves(decl, NULL);
                ASTNode **values = ast_intent_decl_values(decl, NULL);
                if (i < binding_count) {
                    ASTNode *binding = explicit_binding_count > 0
                        ? bindings[i]
                        : (i < involve_count
                            ? involves[i]
                            : values[i - involve_count]);
                    if (binding != NULL && binding->type == AST_INTENT_INVOLVES) {
                        intent_param_type = ast_intent_involves_subject_type(binding);
                    }
                    /* Row 607: intent VALUE param type is MIR-carrier-owned; the
                       non-MIR AST value fallback is retired. */
                }
            }
            if (ctx->backend_error != NULL) {
                free(callee_str);
                intent_binding_metadata_view_dispose(&binding_metadata);
                codebuf_destroy(args_buf);
                return NULL;
            }
        }

        if (param != NULL && (param_type_name != NULL || param->type != NULL)
            && (carriage == MIR_PARAM_CARRIAGE_OWNER_HANDLE
                || carriage == MIR_PARAM_CARRIAGE_READONLY_REF)) {
            char *param_type_owned = NULL;
            const char *param_type = param_type_name;
            if (param_type == NULL) {
                param_type_owned = render_type_name_in_ctx(ctx, param->type);
                param_type = param_type_owned;
            }
            if (!callee_has_mir_signature) {
                resource_kind =
                    mir_param_resource_kind_from_type_name(param_type);
            }
            bool slot_param = resource_kind != MIR_PARAM_RESOURCE_NONE;
            bool secure_param =
                resource_kind == MIR_PARAM_RESOURCE_SECURE_SLOT;
            if (slot_param) {
                char inner_buf[128];
                const char *slot_name = NULL;
                bool secure = false;
                bool saved_suppress = ctx->suppress_slot_auto_read;
                ctx->suppress_slot_auto_read = true;
                arg = transpiler_user_call_emit_part(ctx, arg_node,
                    callee_name, "slot argument");
                ctx->suppress_slot_auto_read = saved_suppress;
                if (arg == NULL) {
                    free(param_type_owned);
                    free(callee_str);
                    intent_binding_metadata_view_dispose(&binding_metadata);
                    codebuf_destroy(args_buf);
                    return NULL;
                }
                (void)transpiler_resolve_slot_target_copy(ctx,
                    arg_node, inner_buf,
                    sizeof(inner_buf), &slot_name, &secure);
                if (i > 0)
                    codebuf_write(args_buf, ", ");
                if (slot_name != NULL) {
                    char *slot_ref = slot_ref_expr(ctx, slot_name, arg);
                    if (slot_ref == NULL) {
                        free(arg);
                        free(param_type_owned);
                        free(callee_str);
                        intent_binding_metadata_view_dispose(&binding_metadata);
                        codebuf_destroy(args_buf);
                        return NULL;
                    }
                    codebuf_write(args_buf, "%s", slot_ref);
                    free(slot_ref);
                    if (secure_param)
                        codebuf_write(args_buf, ", %s_token", slot_name);
                    handled = true;
                } else {
                    free(arg);
                    arg = NULL;
                }
            }
            free(param_type_owned);
        }

        char *param_type_for_ctx = NULL;
        if (param_type_name != NULL)
            param_type_for_ctx = pergyra_strdup(param_type_name);
        else if (param != NULL && param->type != NULL)
            param_type_for_ctx = render_type_name_in_ctx(ctx, param->type);
        else if (intent_param_type_name != NULL)
            param_type_for_ctx = pergyra_strdup(intent_param_type_name);
        else if (intent_param_type != NULL)
            param_type_for_ctx = render_type_name_in_ctx(ctx, intent_param_type);

        if (!handled) {
            const char *arg_type =
                transpiler_expr_infer_type_name(ctx, arg_node);
            if (arg_type != NULL && strcmp(arg_type, "Void") == 0) {
                transpiler_set_backend_error_with_hints(ctx,
                    PGY_CODE_C_TYPE_UNSUPPORTED,
                    PGY_CAUSE_C_TYPE_UNSUPPORTED,
                    PGY_FIX_ALIGN_ARG_TYPE,
                    "C backend: call '%s' cannot consume a Void expression as argument %zu",
                    callee_name != NULL ? callee_name : "<call>",
                    i + 1);
                free(param_type_for_ctx);
                free(callee_str);
                intent_binding_metadata_view_dispose(&binding_metadata);
                codebuf_destroy(args_buf);
                return NULL;
            }
            const char *saved_expected_type = ctx->expected_type;
            if (param_type_for_ctx != NULL)
                ctx->expected_type = param_type_for_ctx;
            arg = transpiler_user_call_emit_part(ctx, arg_node,
                callee_name, "argument");
            ctx->expected_type = saved_expected_type;
            if (arg == NULL) {
                free(param_type_for_ctx);
                free(callee_str);
                intent_binding_metadata_view_dispose(&binding_metadata);
                codebuf_destroy(args_buf);
                return NULL;
            }
        }
        free(param_type_for_ctx);
        if (!handled && i > 0)
            codebuf_write(args_buf, ", ");
        if (!handled && carriage == MIR_PARAM_CARRIAGE_VALUE_RESULT) {
            if (transpiler_host_type_owns_embedded_zone_resource(
                    ctx, param_type_name)
                && transpiler_call_arg_is_indirect_ref(ctx, arg_node)) {
                codebuf_write(args_buf, "%s", arg);
            } else {
                codebuf_write(args_buf, "&%s", arg);
            }
        } else if (!handled) {
            if (pass_indirect
                || transpiler_call_arg_needs_subject_address(ctx,
                    param, param_type_name,
                    intent_param_type, intent_param_type_name)) {
                char *address = transpiler_call_arg_address(
                    ctx, arg_node, arg, callee_name, i);
                if (address == NULL) {
                    free(arg);
                    free(callee_str);
                    intent_binding_metadata_view_dispose(&binding_metadata);
                    codebuf_destroy(args_buf);
                    return NULL;
                }
                codebuf_write(args_buf, "%s", address);
                free(address);
            } else if (transpiler_call_arg_is_carried_by_address(ctx,
                           arg_node)) {
                /* A by-value parameter takes the value of an argument the
                 * caller carries by address (a ref formal), as a
                 * constructor field does. */
                codebuf_write(args_buf, "(*%s)", arg);
            } else {
                codebuf_write(args_buf, "%s", arg);
            }
        }
        arg_starts[i] = i == 0 ? 0 : arg_ends[i - 1] + 2;
        arg_ends[i] = args_buf->len;
        arg_inline[i] = handled;
        free(arg);
    }
    char *arg_prefix = transpiler_user_call_order_args(
        call, args_buf, arg_starts, arg_ends, arg_inline);
    if (arg_prefix == NULL) {
        transpiler_set_backend_error_with_hints(ctx,
            PGY_CODE_C_TYPE_UNSUPPORTED, PGY_CAUSE_C_TYPE_UNSUPPORTED,
            PGY_FIX_USE_LLVM_BACKEND_OR_EXTEND_TRANSPILER,
            "C backend: ordered arguments for '%s' could not be built",
            callee_name != NULL ? callee_name : "<call>");
        free(callee_str);
        intent_binding_metadata_view_dispose(&binding_metadata);
        codebuf_destroy(args_buf);
        return NULL;
    }

    /* Captured-closure dispatch: a local declared with the closure struct type
     * is called as `clo.fn(&clo.env, args)` (docs/135 Stage A). The hidden env
     * pointer is the leading argument. */
    char *result;
    if (callee_is_closure) {
        if (args_buf->data != NULL && args_buf->data[0] != '\0')
            result = strdup_fmt("%s.fn(&%s.env, %s)",
                callee_str, callee_str, args_buf->data);
        else
            result = strdup_fmt("%s.fn(&%s.env)", callee_str, callee_str);
    } else if (ctx->active_mir_instruction &&
               ctx->active_mir_instruction->expr0 == call &&
               ctx->active_mir_instruction->string_receipt_callee) {
        uint32_t id = ctx->active_mir_instruction->string_receipt_callee;
        if (!callee_routine || !callee_routine->produces_string_receipt ||
            id != callee_routine->source_syntax_id) {
            transpiler_set_mir_topology_invalid(ctx, "Missing String result implementation");
            result = NULL;
        } else {
            result = strdup_fmt(PGY_STRING_RECEIPT_IMPL "(%s%s&__pgy_read_string)",
                id, callee_routine->param_count ? args_buf->data : "",
                callee_routine->param_count ? ", " : "");
        }
    } else {
        result = strdup_fmt("%s(%s)", callee_str, args_buf->data);
    }
    if (result != NULL && arg_prefix[0] != '\0') {
        char *ordered = strdup_fmt("({ %s%s; })", arg_prefix, result);
        free(result);
        result = ordered;
    }
    free(arg_prefix);
    free(callee_str);
    intent_binding_metadata_view_dispose(&binding_metadata);
    codebuf_destroy(args_buf);
    return result;
}
