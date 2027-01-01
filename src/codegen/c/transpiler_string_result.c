#include "transpiler_string_result.h"
#include "../../compiler/mir/mir_string_result.h"
#include "transpiler_context.h"
#include "transpiler_format.h"
#include "transpiler_release_value_emit.h"
#include "transpiler_type_require.h"

/* Ordinary callers, including function values and exports, retain the public
 * ABI. A checked local reader or forwarder requests the private receipt. */
void transpiler_string_result_signature(CodeBuf *out, const MIRRoutine *routine,
    const char *result_type, const char *params, bool definition)
{
    bool carries = routine->forwards_carried_strings;
    if (definition) {
        if (carries) codebuf_write(out, "    PgyArray_String __pgy_unused_list = {0};\n");
        codebuf_write(out, "    char *__pgy_unused[%zu];\n    ", routine->string_receipt_width);
        if (carries) codebuf_write(out, "%s __pgy_value = ", result_type);
        else codebuf_write(out, "return ");
        codebuf_write(out, PGY_STRING_RECEIPT_IMPL "(", routine->source_syntax_id);
        for (size_t i = 0; i < routine->param_count; i++)
            codebuf_write(out, "%s, ", routine->params[i]->name);
        if (carries) codebuf_write(out, "&__pgy_unused_list, ");
        codebuf_write(out, "__pgy_unused);\n");
        if (carries)
            codebuf_write(out, "    pgy_array_drop_String(&__pgy_unused_list);\n    return __pgy_value;\n");
        codebuf_write(out, "}\n\n");
    }
    codebuf_write(out, "static %s " PGY_STRING_RECEIPT_IMPL "(%s%s%schar **%s",
        result_type, routine->source_syntax_id, routine->param_count ? params : "",
        routine->param_count ? ", " : "",
        carries ? "PgyArray_String *__pgy_carried, " : "",
        definition ? "__pgy_out_string)\n{\n" : ");\n");
    if (definition)
        codebuf_write(out, "    for (size_t i = 0; i < %zu; ++i) __pgy_out_string[i] = NULL;\n",
            routine->string_receipt_width);
}

char *transpiler_string_result_call(TranspilerCtx *ctx,
    const MIRRoutine *callee, const MIRStringCall *call, const char *args)
{
    if (!callee || !callee->produces_string_receipt || call->callee != callee->source_syntax_id ||
        call->width != callee->string_receipt_width ||
        call->carries_strings != callee->forwards_carried_strings || (callee->param_count && !args)) {
        transpiler_set_mir_topology_invalid(ctx, "Missing String result implementation");
        return NULL;
    }
    const char *params = callee->param_count ? args : "";
    const char *sep = callee->param_count ? ", " : "";
    if (call->destination == MIR_STRING_MATCH)
        return strdup_fmt(PGY_STRING_RECEIPT_IMPL "(%s%s&__pgy_read_string)",
            call->callee, params, sep);
    return strdup_fmt(PGY_STRING_RECEIPT_IMPL "(%s%s%s&%s[%zu])", call->callee, params, sep,
        call->carries_strings ? "__pgy_carried, " : "",
        call->destination == MIR_STRING_LOCAL ? "__pgy_local_strings" : "__pgy_out_string",
        call->first);
}

bool transpiler_local_release_storage(TranspilerCtx *ctx, const MIRRoutine *routine)
{
    for (size_t i = 0; i < routine->stored_array_count; ++i) {
        const MIRResourceRuntimeRow *row = &routine->stored_array_rows[i];
        char type[256];
        if (!transpiler_require_type_name_c_type_copy(ctx, row->abi_type_name,
                "stored array", type, sizeof(type))) {
            return false;
        }
        codebuf_write(ctx->out, "    %s __pgy_stored_array_%zu = {0};\n", type, i);
    }
    if (routine->retains_loop_strings && !routine->forwards_carried_strings)
        codebuf_write(ctx->out, "    PgyArray_String __pgy_owned = {0};\n"
            "    PgyArray_String *__pgy_carried = &__pgy_owned;\n");
    if (routine->local_string_count)
        codebuf_write(ctx->out, "    char *__pgy_local_strings[%zu] = {0};\n",
            routine->local_string_count);
    if (routine->uses_string_receipt)
        codebuf_write(ctx->out, "    char *__pgy_read_string = NULL;\n");
    return transpiler_declare_value_slots(ctx, routine);
}
