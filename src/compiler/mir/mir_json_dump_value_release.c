/* Writes the release plan of a routine beside its blocks. It is for people
 * and for gates: whoever compiles this MIR stores the values itself, so it
 * plans their releases itself. */

#include "mir_json_dump_shared.h"
#include "mir_loop_collection_cleanup.h"
#include "mir_value_release.h"

typedef struct
{
    FILE *out;
    const char *list;       /* the list being written, or NULL */
    bool any, rows;
} PlanWriter;

static void begin_row(PlanWriter *w, const char *list)
{
    if (!w->any) fputs(",\"value_release_plan\":{", w->out);
    if (w->list == NULL || strcmp(w->list, list) != 0) {
        if (w->list != NULL) fputc(']', w->out);
        fprintf(w->out, "%s\"%s\":[", w->any ? "," : "", list);
        w->list = list;
        w->rows = false;
    }
    fputs(w->rows ? ",{" : "{", w->out);
    w->any = w->rows = true;
}

static void end_row(PlanWriter *w, const char *type)
{
    fputs(",\"type\":", w->out);
    mir_json_emit_str_or_null(w->out, type);
    fputc('}', w->out);
}

static void emit_release(PlanWriter *w, size_t block, const MIRInstruction *inst)
{
    const MIRResourceRuntimeRow *row = mir_collection_retirement_runtime_row(inst);
    begin_row(w, "releases");
    fprintf(w->out, "\"block\":%zu,\"target\":", block);
    if (inst->collection_cleanup_target == SIZE_MAX) fputs("null", w->out);
    else fprintf(w->out, "%zu", inst->collection_cleanup_target);
    fprintf(w->out, ",\"binding_syntax_id\":%u,\"value\":", inst->binding_syntax_id);
    mir_json_emit_str_or_null(w->out, inst->arg0);
    end_row(w, row != NULL ? row->abi_type_name : inst->abi_type_name);
}

static void emit_site(PlanWriter *w, const char *list, const MIRInstruction *inst, const ASTNode *site,
                      const char *type)
{
    begin_row(w, list);
    fprintf(w->out, "\"instruction\":%u", (unsigned)inst->id);
    if (site != NULL) fprintf(w->out, ",\"expression\":%u", ast_node_stable_id(site));
    end_row(w, type);
}

void
mir_json_emit_value_releases(FILE *out, const MIRRoutine *routine)
{
    PlanWriter w = {.out = out};
    for (size_t q = 0; q < routine->param_count && q < 64; q++) {
        if (!((routine->params_copied >> q) & 1)) continue;
        begin_row(&w, "parameters");
        fprintf(out, "\"parameter\":%zu", q);
        end_row(&w, routine->param_type_names[q]);
    }
    for (size_t q = 0; q < routine->param_count && q < 64; q++) {
        if (!((routine->params_taken >> q) & 1)) continue;
        begin_row(&w, "taken");
        fprintf(out, "\"parameter\":%zu", q);
        end_row(&w, routine->param_type_names[q]);
    }
    for (size_t e = 0; e < routine->value_element_count; e++) {
        begin_row(&w, "elements");
        fprintf(out, "\"block\":%zu,\"name\":", routine->value_elements[e].body);
        mir_json_emit_str_or_null(out, routine->value_elements[e].name);
        end_row(&w, routine->value_elements[e].type_name);
    }
    for (int list = 0; list < 5; list++)
        for (size_t b = 0; b < routine->block_count; b++)
            for (size_t i = 0; i < routine->blocks[b].instruction_count; i++) {
                const MIRInstruction *inst = &routine->blocks[b].instructions[i];
                if (list == 0 && mir_value_release_planned(inst)) emit_release(&w, b, inst);
                for (size_t k = 0; list == 1 && k < inst->value_copy_count; k++)
                    emit_site(&w, "copies", inst, inst->value_copies[k].site, inst->value_copies[k].type_name);
                for (size_t k = 0; list == 2 && k < inst->value_temp_count; k++)
                    emit_site(&w, "unnamed", inst, inst->value_temps[k].site, inst->value_temps[k].type_name);
                for (size_t k = 0; list == 4 && k < inst->value_give_count; k++)
                    emit_site(&w, "given", inst, inst->value_gives[k].place, inst->value_gives[k].type_name);
                if (list == 3 && inst->replaced_value_type != NULL)
                    emit_site(&w, "replaced", inst, NULL, inst->replaced_value_type);
            }
    if (w.any) fputs("]}", out);
}
