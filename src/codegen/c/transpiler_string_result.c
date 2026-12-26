#include "transpiler_string_result.h"
#include "../../compiler/mir/mir_string_result.h"
#include "transpiler_context.h"
#include "transpiler_format.h"

/* Ordinary callers, including function values and exports, retain the public
 * ABI. Only a synchronous match requests the private release receipt. */
void transpiler_string_result_signature(CodeBuf *out, const MIRRoutine *routine,
    const char *result_type, const char *params, bool definition)
{
    if (definition) {
        codebuf_write(out, "    char *__pgy_unused;\n    return "
            PGY_STRING_RECEIPT_IMPL "(", routine->source_syntax_id);
        for (size_t i = 0; i < routine->param_count; i++)
            codebuf_write(out, "%s, ", routine->params[i]->name);
        codebuf_write(out, "&__pgy_unused);\n}\n\n");
    }
    codebuf_write(out, "static %s " PGY_STRING_RECEIPT_IMPL "(%s%schar **%s",
        result_type, routine->source_syntax_id, routine->param_count ? params : "",
        routine->param_count ? ", " : "",
        definition ? "__pgy_out_string)\n{\n    *__pgy_out_string = NULL;\n" : ");\n");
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
    return strdup_fmt(PGY_STRING_RECEIPT_IMPL "(%s%s&__pgy_read_string)",
        id, callee->param_count ? args : "", callee->param_count ? ", " : "");
}
