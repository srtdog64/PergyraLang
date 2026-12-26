#include "transpiler_string_result.h"
#include "../../compiler/mir/mir_string_result.h"
#include "transpiler_context.h"
#include "transpiler_format.h"
#include "transpiler_type_require.h"

/* Ordinary callers, including function values and exports, retain the public
 * ABI. A checked local reader or forwarder requests the private receipt. */
void transpiler_string_result_signature(CodeBuf *out, const MIRRoutine *routine,
    const char *result_type, const char *params, bool definition)
{
    if (definition) {
        codebuf_write(out, "    char *__pgy_unused[%zu];\n    return "
            PGY_STRING_RECEIPT_IMPL "(", routine->string_receipt_width, routine->source_syntax_id);
        for (size_t i = 0; i < routine->param_count; i++)
            codebuf_write(out, "%s, ", routine->params[i]->name);
        codebuf_write(out, "__pgy_unused);\n}\n\n");
    }
    codebuf_write(out, "static %s " PGY_STRING_RECEIPT_IMPL "(%s%schar **%s",
        result_type, routine->source_syntax_id, routine->param_count ? params : "",
        routine->param_count ? ", " : "",
        definition ? "__pgy_out_string)\n{\n" : ");\n");
    if (definition)
        codebuf_write(out, "    for (size_t i = 0; i < %zu; ++i) __pgy_out_string[i] = NULL;\n",
            routine->string_receipt_width);
}

char *transpiler_string_result_call(TranspilerCtx *ctx,
    const MIRRoutine *callee, const char *args)
{
    uint32_t id = ctx->active_mir_instruction->string_receipt_callee;
    if (!callee || !callee->produces_string_receipt || id != callee->source_syntax_id ||
        (callee->param_count && !args)) {
        transpiler_set_mir_topology_invalid(ctx, "Missing String result implementation");
        return NULL;
    }
    const MIRInstruction *inst = ctx->active_mir_instruction;
    const char *output = inst->string_receipt_forward ? "__pgy_out_string" : "&__pgy_read_string";
    if (inst->string_receipt_slot)
        return strdup_fmt(PGY_STRING_RECEIPT_IMPL "(%s%s&__pgy_local_strings[%zu])",
            id, callee->param_count ? args : "", callee->param_count ? ", " : "",
            inst->string_receipt_slot - 1);
    return strdup_fmt(PGY_STRING_RECEIPT_IMPL "(%s%s%s)",
        id, callee->param_count ? args : "", callee->param_count ? ", " : "", output);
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
    if (routine->retains_loop_strings)
        codebuf_write(ctx->out, "    PgyArray_String __pgy_carried = {0};\n");
    if (routine->local_string_count)
        codebuf_write(ctx->out, "    char *__pgy_local_strings[%zu] = {0};\n",
            routine->local_string_count);
    if (routine->uses_string_receipt)
        codebuf_write(ctx->out, "    char *__pgy_read_string = NULL;\n");
    return true;
}
