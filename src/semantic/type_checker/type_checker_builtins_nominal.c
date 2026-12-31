#include <string.h>

#include "../diag_codes.h"
#include "type_checker_internal.h"
#include "type_checker_builtins_internal.h"
#include "../function_param_flow/function_param_publication_owner.h"
#include "../capability_analyze.h"
#include "runtime/pgy_runtime_capability.h"
#include "runtime/pgy_runtime_file_mode_capability.h"

/* TryReadFile(path) -> Result<String, IoError> and
 * TryWriteFile(path, data) -> Result<Bool, IoError>. IoError is the builtin
 * enum the import resolver composes into a program that calls either
 * (pgy_runtime_io_error.def); its absence here is a composition fault. */
static Type *
type_check_try_file_builtin(ASTNode *call, BuiltinKind kind,
                            SemanticContext *ctx)
{
    bool write = kind == BUILTIN_TRY_WRITE_FILE;
    const char *name = write ? "TryWriteFile" : "TryReadFile";
    Symbol *io_error = scope_lookup(ctx->scope, "IoError");
    Type *args[2];

    if (check_call_arity(call, write ? 2 : 1, name, ctx)) {
        for (size_t i = 0; i < (write ? 2u : 1u); i++)
            require_assignable(
                type_check_expression(ast_call_argument(call, i), ctx),
                TYPE_STRING, ast_call_argument(call, i), ctx);
    }
    semantic_record_builtin_effect(ctx, call, name);
    semantic_record_capability(ctx, capability_for_builtin(name));
    if (io_error == NULL || io_error->type == NULL) {
        semantic_error_with_hints(ctx, PGY_CODE_SEM_UNDEFINED_SYMBOL,
            PGY_CAUSE_SYMBOL_UNDEFINED, PGY_FIX_IMPORT_OR_DECLARE_SYMBOL,
            call, "%s needs the builtin IoError enum, which was not composed "
            "into this program", name);
        return TYPE_UNKNOWN;
    }
    args[0] = write ? TYPE_BOOL : TYPE_STRING;
    args[1] = io_error->type;
    /* The parameter-flow result relation reads this sealed receipt. */
    Type *result = type_create_constructed(TYPE_RESULT, args, 2);
    if (result == NULL || result->name == NULL ||
        !ast_call_set_semantic_value_type_name_copy(call, result->name)) {
        semantic_error(ctx, call, "%s result type receipt could not be recorded", name);
        return TYPE_UNKNOWN;
    }
    return result;
}

/* The zone and world query builtins (HasState, HasProjection, HasLayer,
 * HasZone and the HasZone* forms) read declarations by name. Each identifier
 * argument names a state, slot, projection, layer or zone; the call neither
 * reads nor keeps a runtime value through it. It is published as a meta
 * operand, so the parameter-flow walk reads a name instead of a value with no
 * binding, which left every summary of the enclosing routine unproved. */
static Type *publish_query_name_operands(ASTNode *call, Type *result, SemanticContext *ctx)
{
    if (!semantic_param_publication_pending(ctx) || ctx->has_error) return result;
    for (size_t i = 0; i < ast_call_arg_count(call); i++) {
        ASTNode *operand = ast_call_argument(call, i);
        if (operand == NULL || operand->type != AST_IDENTIFIER) continue;
        if (!semantic_param_publication_begin_value(ctx, operand) ||
            !semantic_param_publication_record_value(ctx, operand, TYPE_VOID, true))
            semantic_error(ctx, operand, "Checked query name operand publication failed");
    }
    return result;
}

Type *
type_check_builtin_call(ASTNode *call, BuiltinKind kind, SemanticContext *ctx)
{
    bool intent_obs_handled = false;
    Type *intent_obs_type = type_check_intent_observability_builtin(
        call, ctx, &intent_obs_handled);
    if (intent_obs_handled)
        return intent_obs_type;

    bool nominal_owner_handled = false;
    Type *nominal_owner_type = type_check_nominal_ownership_builtin(
        call, kind, ctx, &nominal_owner_handled);
    if (nominal_owner_handled) {
        semantic_reject_single_owner_handle_parameter_release(call, kind, ctx);
        return nominal_owner_type;
    }

    switch (kind) {
    case BUILTIN_CLAIM_SLOT:
        return type_check_claim_slot(call, ctx);
    case BUILTIN_CLAIM_SECURE_SLOT:
        semantic_record_effect(ctx, EFFECT_SECURE);
        return type_check_claim_slot(call, ctx);
    case BUILTIN_CLAIM_DEVICE_SLOT:
        return type_check_claim_device_slot(call, ctx);
    case BUILTIN_VIEW_READ:
        return type_check_view_read(call, ctx);
    case BUILTIN_VIEW_WRITE:
        return type_check_view_write(call, ctx);
    case BUILTIN_MOVE:
        return type_check_move_token(call, ctx);
    case BUILTIN_WRITE:
        type_check_write_slot(call, ctx);
        return TYPE_VOID;
    case BUILTIN_READ:
        return type_check_read_slot(call, ctx);
    case BUILTIN_RELEASE:
        type_check_release_slot(call, ctx);
        return TYPE_VOID;
    case BUILTIN_SLOT_RAW_POINTER:
        for (size_t i = 0; i < ast_call_arg_count(call); i++)
            type_check_expression(ast_call_argument(call, i), ctx);
        semantic_error_with_hints(ctx,
            PGY_CODE_SEM_RAW_ESCAPE_UNSTABLE,
            PGY_CAUSE_RAW_ESCAPE_UNSTABLE,
            PGY_FIX_USE_PIN_OR_WAIT_FOR_RAW_ESCAPE_CONTRACT,
            call,
            "SlotRawPointer is not beta-stable. Reason: unsafe { } is only a lexical escape marker today, not a scoped unsafe(raw) capability or system-tier raw pointer contract. Fix: use typed Pin/Lease views for hot-path slot access, or wait for the scoped raw escape contract with ABI lowering and diagnostics.");
        return TYPE_UNKNOWN;
    case BUILTIN_DEVICE_WRITE:
    case BUILTIN_DEVICE_READ:
    case BUILTIN_RELEASE_DEVICE_SLOT:
    case BUILTIN_SUBMIT_DEVICE_READ:
        return type_check_stdlib_call(call, ast_identifier_name(ast_call_callee(call)), ctx);
    case BUILTIN_ARGS: {
        Type *args[1] = { TYPE_STRING };
        if (!check_call_arity(call, 0, "Args", ctx))
            return TYPE_UNKNOWN;
        semantic_record_builtin_effect(ctx, call, "Args");
        semantic_record_capability(ctx, capability_for_builtin("Args"));
        return type_create_constructed(TYPE_ARRAY, args, 1);
    }
    case BUILTIN_LOG:
        for (size_t i = 0; i < ast_call_arg_count(call); i++)
            type_check_expression(ast_call_argument(call, i), ctx);
        return TYPE_VOID;
    case BUILTIN_LOG_RAW:
        if (!check_call_arity(call, 1, "LogRaw", ctx))
            return TYPE_VOID;
        require_assignable(type_check_expression(ast_call_argument(call, 0), ctx),
                          TYPE_STRING, ast_call_argument(call, 0), ctx);
        return TYPE_VOID;
    case BUILTIN_LOG_BANNER:
        if (!check_call_arity(call, 1, "LogBanner", ctx))
            return TYPE_VOID;
        require_assignable(type_check_expression(ast_call_argument(call, 0), ctx),
                          TYPE_STRING, ast_call_argument(call, 0), ctx);
        return TYPE_VOID;
    case BUILTIN_LOG_BLOCK:
        if (!check_call_arity(call, 1, "LogBlock", ctx))
            return TYPE_VOID;
        require_assignable(type_check_expression(ast_call_argument(call, 0), ctx),
                          TYPE_STRING, ast_call_argument(call, 0), ctx);
        return TYPE_VOID;
    case BUILTIN_CLONE:
        return type_check_stdlib_call(call, "Clone", ctx);
    case BUILTIN_TO_OBJECT:
        return type_check_to_object(call, ctx);
        case BUILTIN_TO_TOBJECT:
            return type_check_to_tobject(call, ctx);
    case BUILTIN_HAS_PROJECTION:
        return publish_query_name_operands(call, type_check_has_projection(call, ctx), ctx);
    case BUILTIN_HAS_LAYER:
        return publish_query_name_operands(call, type_check_has_layer(call, ctx), ctx);
    case BUILTIN_HAS_STATE:
        return publish_query_name_operands(call, type_check_has_state(call, ctx), ctx);
    case BUILTIN_HAS_ZONE:
        return publish_query_name_operands(call, type_check_has_zone(call, ctx), ctx);
    case BUILTIN_HAS_ZONE_PROJECTION:
        return publish_query_name_operands(call, type_check_has_zone_projection_builtin(call, ctx), ctx);
    case BUILTIN_HAS_ZONE_LAYER:
        return publish_query_name_operands(call, type_check_has_zone_layer_builtin(call, ctx), ctx);
    case BUILTIN_HAS_ZONE_STATE:
        return publish_query_name_operands(call, type_check_has_zone_state_builtin(call, ctx), ctx);
    case BUILTIN_PARALLEL:
        return TYPE_VOID;
    case BUILTIN_COMPILER_ARTIFACT_ABORT:
        if (check_call_arity(call, 1, "CompilerArtifactAbort", ctx)) {
            require_assignable(type_check_expression(ast_call_argument(call, 0), ctx),
                TYPE_INT, ast_call_argument(call, 0), ctx);
        }
        semantic_record_builtin_effect(ctx, call, "CompilerArtifactAbort");
        semantic_record_capability(ctx, capability_for_builtin("CompilerArtifactAbort"));
        return TYPE_INT;
    case BUILTIN_COMPILER_ARTIFACT_BEGIN:
        if (check_call_arity(call, 1, "CompilerArtifactBegin", ctx)) {
            require_assignable(type_check_expression(ast_call_argument(call, 0), ctx),
                TYPE_STRING, ast_call_argument(call, 0), ctx);
        }
        semantic_record_builtin_effect(ctx, call, "CompilerArtifactBegin");
        semantic_record_capability(ctx, capability_for_builtin("CompilerArtifactBegin"));
        return TYPE_INT;
    case BUILTIN_COMPILER_ARTIFACT_COMMIT:
        if (check_call_arity(call, 1, "CompilerArtifactCommit", ctx)) {
            require_assignable(type_check_expression(ast_call_argument(call, 0), ctx),
                TYPE_INT, ast_call_argument(call, 0), ctx);
        }
        semantic_record_builtin_effect(ctx, call, "CompilerArtifactCommit");
        semantic_record_capability(ctx, capability_for_builtin("CompilerArtifactCommit"));
        return TYPE_INT;
    case BUILTIN_COMPILER_ARTIFACT_WRITE:
        if (check_call_arity(call, 2, "CompilerArtifactWrite", ctx)) {
            require_assignable(type_check_expression(ast_call_argument(call, 0), ctx),
                TYPE_INT, ast_call_argument(call, 0), ctx);
            require_assignable(type_check_expression(ast_call_argument(call, 1), ctx),
                TYPE_STRING, ast_call_argument(call, 1), ctx);
        }
        semantic_record_builtin_effect(ctx, call, "CompilerArtifactWrite");
        semantic_record_capability(ctx, capability_for_builtin("CompilerArtifactWrite"));
        return TYPE_BOOL;
    case BUILTIN_DIR_WALK:
        if (check_call_arity(call, 1, "DirWalk", ctx)) {
            require_assignable(type_check_expression(ast_call_argument(call, 0), ctx),
                TYPE_STRING, ast_call_argument(call, 0), ctx);
        }
        {
            Type *args[1] = { TYPE_STRING };
            semantic_record_builtin_effect(ctx, call, "DirWalk");
            semantic_record_capability(ctx, capability_for_builtin("DirWalk"));
            Type *result = type_create_constructed(TYPE_ARRAY, args, 1);
            /* The parameter-flow result relation reads this sealed receipt. */
            if (result == NULL || result->name == NULL ||
                !ast_call_set_semantic_value_type_name_copy(call, result->name)) {
                semantic_error(ctx, call, "DirWalk result type receipt could not be recorded");
                return TYPE_UNKNOWN;
            }
            return result;
        }
    case BUILTIN_FILE_EXISTS:
        if (check_call_arity(call, 1, "FileExists", ctx)) {
            require_assignable(type_check_expression(ast_call_argument(call, 0), ctx),
                TYPE_STRING, ast_call_argument(call, 0), ctx);
        }
        semantic_record_builtin_effect(ctx, call, "FileExists");
        semantic_record_capability(ctx, capability_for_builtin("FileExists"));
        return TYPE_BOOL;
    case BUILTIN_FILE_OPEN:
        if (check_call_arity(call, 2, "FileOpen", ctx)) {
            require_assignable(type_check_expression(ast_call_argument(call, 0), ctx),
                TYPE_STRING, ast_call_argument(call, 0), ctx);
            require_assignable(type_check_expression(ast_call_argument(call, 1), ctx),
                TYPE_STRING, ast_call_argument(call, 1), ctx);
        }
        semantic_record_builtin_effect(ctx, call, "FileOpen");
        semantic_record_capability(ctx, pgy_file_mode_capability_mask(
            ast_string_value(ast_call_arg_count(call) >= 2
                ? ast_call_argument(call, 1)
                : NULL)));
        return TYPE_INT;
    case BUILTIN_FILE_READ:
        if (check_call_arity(call, 1, "FileRead", ctx)) {
            require_assignable(type_check_expression(ast_call_argument(call, 0), ctx),
                TYPE_INT, ast_call_argument(call, 0), ctx);
        }
        semantic_record_builtin_effect(ctx, call, "FileRead");
        semantic_record_capability(ctx, capability_for_builtin("FileRead"));
        return TYPE_STRING;
    case BUILTIN_FILE_WRITE:
        if (check_call_arity(call, 2, "FileWrite", ctx)) {
            require_assignable(type_check_expression(ast_call_argument(call, 0), ctx),
                TYPE_INT, ast_call_argument(call, 0), ctx);
            require_assignable(type_check_expression(ast_call_argument(call, 1), ctx),
                TYPE_STRING, ast_call_argument(call, 1), ctx);
        }
        semantic_record_builtin_effect(ctx, call, "FileWrite");
        semantic_record_capability(ctx, capability_for_builtin("FileWrite"));
        return TYPE_VOID;
    case BUILTIN_FILE_CLOSE:
        if (check_call_arity(call, 1, "FileClose", ctx)) {
            require_assignable(type_check_expression(ast_call_argument(call, 0), ctx),
                TYPE_INT, ast_call_argument(call, 0), ctx);
        }
        semantic_record_builtin_effect(ctx, call, "FileClose");
        return TYPE_VOID;
    case BUILTIN_READ_FILE:
        if (check_call_arity(call, 1, "ReadFile", ctx)) {
            require_assignable(type_check_expression(ast_call_argument(call, 0), ctx),
                TYPE_STRING, ast_call_argument(call, 0), ctx);
        }
        semantic_record_builtin_effect(ctx, call, "ReadFile");
        semantic_record_capability(ctx, capability_for_builtin("ReadFile"));
        return TYPE_STRING;
    case BUILTIN_READ_STDIN:
        if (check_call_arity(call, 1, "ReadStdin", ctx)) {
            require_assignable(type_check_expression(ast_call_argument(call, 0), ctx),
                TYPE_INT, ast_call_argument(call, 0), ctx);
        }
        semantic_record_builtin_effect(ctx, call, "ReadStdin");
        semantic_record_capability(ctx, capability_for_builtin("ReadStdin"));
        return TYPE_STRING;
    case BUILTIN_WRITE_FILE:
        if (check_call_arity(call, 2, "WriteFile", ctx)) {
            require_assignable(type_check_expression(ast_call_argument(call, 0), ctx),
                TYPE_STRING, ast_call_argument(call, 0), ctx);
            require_assignable(type_check_expression(ast_call_argument(call, 1), ctx),
                TYPE_STRING, ast_call_argument(call, 1), ctx);
        }
        semantic_record_builtin_effect(ctx, call, "WriteFile");
        semantic_record_capability(ctx, capability_for_builtin("WriteFile"));
        return TYPE_VOID;
    case BUILTIN_TRY_READ_FILE:
    case BUILTIN_TRY_WRITE_FILE:
        return type_check_try_file_builtin(call, kind, ctx);
    case BUILTIN_INPUT:
        semantic_record_builtin_effect(ctx, call, "Input");
        semantic_record_capability(ctx, capability_for_builtin("Input"));
        if (ast_call_arg_count(call) > 1) {
            semantic_error_with_hints(ctx, PGY_CODE_SEM_BUILTIN_ARGS_INVALID, PGY_CAUSE_BUILTIN_SIGNATURE_MISMATCH, PGY_FIX_MATCH_BUILTIN_SIGNATURE, call,
                "'Input' expects at most 1 argument, got %llu",
                (unsigned long long) ast_call_arg_count(call));
            return TYPE_STRING;
        }
        if (ast_call_arg_count(call) == 1) {
            require_assignable(type_check_expression(ast_call_argument(call, 0), ctx),
                TYPE_STRING, ast_call_argument(call, 0), ctx);
        }
        return TYPE_STRING;
    case BUILTIN_PRINT:
        return type_check_stdlib_call(call, "Print", ctx);
    case BUILTIN_READ_LINE:
        return type_check_stdlib_call(call, "ReadLine", ctx);
    case BUILTIN_NOW:
        return type_check_stdlib_call(call, "Now", ctx);
    case BUILTIN_SLEEP:
        return type_check_stdlib_call(call, "Sleep", ctx);
    case BUILTIN_EXIT:
        /* Checks the Int code and types the call Never (docs/205 L1); the
         * default below used to leave Exit unchecked and Unknown. */
        return type_check_stdlib_call(call, "Exit", ctx);
    case BUILTIN_STRING_LENGTH:
        return type_check_stdlib_call(call, "StringLength", ctx);
    case BUILTIN_CHAR_CODE:
        return type_check_stdlib_call(call, "CharCode", ctx);
    case BUILTIN_CONCAT:
        return type_check_stdlib_call(call, "Concat", ctx);
    default:
        return TYPE_UNKNOWN;
    }
}
