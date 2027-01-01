/*
 * Copyright (c) 2026 Pergyra Language Project
 * C backend release owner: what the release of a value gives back, by type.
 * It walks the parts transpiler_clone_value_emit.c copies.
 */

#include "transpiler_release_value_emit.h"

#include <stdlib.h>
#include <string.h>

#include "../../common/string_compat.h"
#include "../../compiler/mir/mir_storage_type.h"
#include "../../compiler/mir/mir_decl_headers.h"
#include "transpiler_context.h"
#include "transpiler_format.h"
#include "transpiler_type_require.h"

static const char *
transpiler_release_named(TranspilerCtx *ctx, const char *type_name)
{
    for (size_t i = 0; i < ctx->release_fn_count; i++)
        if (strcmp(ctx->release_fns[i].type_name, type_name) == 0)
            return ctx->release_fns[i].fn_name;
    return NULL;
}

static const char *
transpiler_release_record(TranspilerCtx *ctx, const MIRDeclHeader *decl, const char *type_name)
{
    char *body = strdup_fmt("static void pgy_drop_value_%s(%s *value)\n{\n", type_name, type_name);
    for (size_t i = 0; body != NULL && i < mir_decl_header_field_count(decl); i++) {
        const MIRDeclField *field = mir_decl_header_field(decl, i);
        const char *part = mir_decl_field_type_name(field);
        if (mir_storage_kind(ctx->mir, part) != MIR_STORAGE_OWNED) continue;
        const char *release = transpiler_release_value_fn(ctx, part);
        char *grown = release != NULL
            ? strdup_fmt("%s    %s(&value->%s);\n", body, release, mir_decl_field_name(field)) : NULL;
        free(body);
        body = grown;
    }
    TranspilerReleaseFn *grown = body == NULL ? NULL
        : realloc(ctx->release_fns, (ctx->release_fn_count + 1) * sizeof(*grown));
    char *name = strdup_fmt("pgy_drop_value_%s", type_name);
    if (grown == NULL || name == NULL) {
        if (grown != NULL) ctx->release_fns = grown;
        free(name);
        free(body);
        return NULL;
    }
    ctx->release_fns = grown;
    ctx->release_fns[ctx->release_fn_count++] = (TranspilerReleaseFn){type_name, name};
    codebuf_write(ctx->decls, "%s}\n", body);
    free(body);
    return name;
}

const char *
transpiler_release_value_fn(TranspilerCtx *ctx, const char *type_name)
{
    if (type_name == NULL) return NULL;
    const MIRResourceRuntimeRow *row = mir_storage_release_row(type_name);
    if (row != NULL) return row->runtime_fn;
    const char *known = transpiler_release_named(ctx, type_name);
    const MIRDeclHeader *decl = known == NULL ? mir_storage_record(ctx->mir, type_name) : NULL;
    if (known == NULL && decl != NULL) known = transpiler_release_record(ctx, decl, type_name);
    if (known == NULL && ctx->backend_error == NULL)
        transpiler_set_mir_topology_invalid(ctx, "MIR releases a value whose type has no release");
    return known;
}

bool
transpiler_declare_value_slots(TranspilerCtx *ctx, const MIRRoutine *routine)
{
    for (size_t i = 0; i < routine->value_slot_count; i++) {
        char type[256];
        if (!transpiler_require_type_name_c_type_copy(ctx, routine->value_slot_types[i],
                "value without a name", type, sizeof(type))) return false;
        codebuf_write(ctx->out, "    %s __pgy_value_%zu = {0};\n", type, i);
    }
    return true;
}

bool
transpiler_release_value_temps(TranspilerCtx *ctx, CodeBuf *out, const MIRInstruction *inst)
{
    for (size_t i = 0; i < inst->value_temp_count; i++) {
        const char *release = transpiler_release_value_fn(ctx, inst->value_temps[i].type_name);
        if (release == NULL) return false;
        write_indent_to(out, ctx->indent);
        codebuf_write(out, "%s(&__pgy_value_%zu);\n", release, inst->value_temps[i].slot);
    }
    return true;
}
