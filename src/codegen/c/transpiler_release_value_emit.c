/*
 * Copyright (c) 2026 Pergyra Language Project
 * C backend release owner: what the release of a value gives back, by type.
 * It walks the parts transpiler_clone_value_emit.c copies.
 */

#include "transpiler_release_value_emit.h"

#include <stdlib.h>
#include <string.h>

#include "../../common/string_compat.h"
#include "../../compiler/mir/mir_object_storage.h"
#include "../../compiler/mir/mir_storage_type.h"
#include "../../compiler/mir/mir_decl_headers.h"
#include "../../compiler/mir/mir_value_release.h"
#include "../codegen_type_mapping.h"
#include "transpiler_context.h"
#include "transpiler_clone_value_emit.h"
#include "transpiler_format.h"
#include "transpiler_mir_cfg_control_emit.h"
#include "transpiler_mir_match_pattern_emit.h"
#include "transpiler_specialization_registry.h"
#include "transpiler_type_require.h"

static const char *
transpiler_release_named(TranspilerCtx *ctx, const char *type_name)
{
    for (size_t i = 0; i < ctx->release_fn_count; i++)
        if (mir_storage_same_type(ctx->release_fns[i].type_name, type_name))
            return ctx->release_fns[i].fn_name;
    return NULL;
}

/* Writes the function after the ones its body calls. Takes both texts. */
static const char *
transpiler_release_define(TranspilerCtx *ctx, const char *type_name, char *name, char *body)
{
    TranspilerReleaseFn *grown = name == NULL || body == NULL ? NULL
        : realloc(ctx->release_fns, (ctx->release_fn_count + 1) * sizeof(*grown));
    if (grown == NULL) {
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

static const char *
transpiler_release_record(TranspilerCtx *ctx, const MIRDeclHeader *decl, const char *type_name)
{
    char *body = strdup_fmt("static void pgy_drop_value_%s(%s *value)\n{\n", type_name, type_name);
    for (size_t i = 0; body != NULL && i < mir_decl_header_field_count(decl); i++) {
        const MIRDeclField *field = mir_decl_header_field(decl, i);
        const char *part = mir_decl_field_type_name(field);
        if (!mir_object_part_releases(ctx->mir, decl, field)) continue;
        const char *release = transpiler_release_value_fn(ctx, part);
        char *grown = release != NULL
            ? strdup_fmt("%s    %s(&value->%s);\n", body, release, mir_decl_field_name(field)) : NULL;
        free(body);
        body = grown;
    }
    return transpiler_release_define(ctx, decl->name, strdup_fmt("pgy_drop_value_%s", type_name), body);
}

/* What lies under the tag the value has. */
static const char *
transpiler_release_cases(TranspilerCtx *ctx, const char *type_name)
{
    char suffix[128], type[256], tag[256], place[256];
    MIRStorageCase of;
    if (!sanitize_c_suffix(type_name, suffix, sizeof(suffix)) ||
        !transpiler_require_type_name_c_type_copy(ctx, type_name, "released value", type, sizeof(type))) return NULL;
    char *body = strdup_fmt("static void pgy_drop_value_%s(%s *value)\n{\n", suffix, type);
    for (size_t c = 0; body != NULL && mir_storage_case(ctx->mir, type_name, c, &of); c++)
        for (size_t i = 0; body != NULL && i < of.count; i++) {
            const char *part = mir_storage_case_part(&of, i);
            if (mir_storage_kind(ctx->mir, part) != MIR_STORAGE_OWNED) continue;
            const char *release = transpiler_release_value_fn(ctx, part);
            char *grown = release != NULL && transpiler_case_spelling(type_name, &of, i, tag, place)
                ? strdup_fmt("%s    if (value->tag == %s) %s(%s&value->%s);\n", body, tag, release,
                    strcmp(part, "String") == 0 ? "(char **)" : "", place) : NULL;
            free(body);
            body = grown;
        }
    return transpiler_release_define(ctx, mir_storage_type_name(ctx->mir, type_name),
        strdup_fmt("pgy_drop_value_%s", suffix), body);
}

/* The elements go first, then the storage they lie in. */
static const char *
transpiler_release_array(TranspilerCtx *ctx, const char *element, const char *type_name)
{
    char suffix[128];
    if (!sanitize_c_suffix(element, suffix, sizeof(suffix))) return NULL;
    bool parts = mir_storage_kind(ctx->mir, element) == MIR_STORAGE_OWNED;
    const char *release = parts ? transpiler_release_value_fn(ctx, element) : NULL;
    if (parts && release == NULL) return NULL;
    ensure_collection_specialization(ctx, "Array", element);
    char *each = parts ? strdup_fmt(
        "    for (size_t i = 0; value->data != NULL && i < value->length; i++)\n"
        "        %s(&value->data[i]);\n", release) : strdup("");
    char *body = each != NULL ? strdup_fmt("static void pgy_drop_values_%s(PgyArray_%s *value)\n{\n%s"
        "    pgy_array_drop_%s(value);\n", suffix, suffix, each, suffix) : NULL;
    free(each);
    return transpiler_release_define(ctx, type_name, strdup_fmt("pgy_drop_values_%s", suffix), body);
}

const char *
transpiler_release_value_fn(TranspilerCtx *ctx, const char *type_name)
{
    if (type_name == NULL) return NULL;
    const MIRResourceRuntimeRow *row = mir_storage_release_row(type_name);
    if (row != NULL) return row->runtime_fn;
    const char *known = transpiler_release_named(ctx, type_name);
    const MIRDeclHeader *decl = known == NULL ? mir_storage_record(ctx->mir, type_name) : NULL;
    if (known == NULL && decl == NULL) decl = mir_object_declaration(ctx->mir, type_name);
    const char *element = known == NULL ? mir_storage_element(ctx->mir, type_name) : NULL;
    if (known == NULL && decl != NULL) known = transpiler_release_record(ctx, decl, type_name);
    if (known == NULL && element != NULL)
        known = transpiler_release_array(ctx, element, mir_storage_type_name(ctx->mir, type_name));
    MIRStorageCase of;
    if (known == NULL && decl == NULL && element == NULL && mir_storage_case(ctx->mir, type_name, 0, &of))
        known = transpiler_release_cases(ctx, mir_storage_type_name(ctx->mir, type_name));
    if (known == NULL && ctx->backend_error == NULL)
        transpiler_set_mir_topology_invalid(ctx, "MIR releases a value whose type has no release");
    return known;
}

char *
transpiler_release_array_part(const char *release, const char *change, const char *array,
                              const char *at, const char *element)
{
    if (release == NULL) return NULL;
    if (at == NULL)
        return strdup_fmt("({ __auto_type _pgy_array = &(%s); __typeof__(*_pgy_array->data) _pgy_old = {0}; "
            "if (_pgy_array->length > 0) _pgy_old = _pgy_array->data[_pgy_array->length - 1]; "
            "%s(_pgy_array); %s(&_pgy_old); })", array, change, release);
    return strdup_fmt("({ __auto_type _pgy_at = %s; __auto_type _pgy_element = %s; "
        "__auto_type _pgy_array = &(%s); __typeof__(*_pgy_array->data) _pgy_old = {0}; "
        "if ((size_t)_pgy_at < _pgy_array->length) _pgy_old = _pgy_array->data[_pgy_at]; "
        "%s(_pgy_array, _pgy_at, _pgy_element); %s(&_pgy_old); })", at, element, array, change, release);
}

/* A literal whose elements stay with the names it was made of. */
static char *
transpiler_release_backing(TranspilerCtx *ctx, const char *type_name)
{
    char suffix[128];
    const char *element = mir_storage_element(ctx->mir, type_name);
    if (element == NULL || !sanitize_c_suffix(element, suffix, sizeof(suffix))) return NULL;
    ensure_collection_specialization(ctx, "Array", element);
    return strdup_fmt("pgy_array_drop_%s", suffix);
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
    for (size_t q = 0; q < routine->param_count && q < 64; q++) {
        if (!((routine->params_copied >> q) & 1)) continue;
        const char *name = routine->params[q]->name;
        char *copy = transpiler_copy_value(ctx, routine->param_type_names[q], name);
        if (copy == NULL) return false;
        codebuf_write(ctx->out, "    %s = %s;\n", name, copy);
        free(copy);
    }
    return true;
}

/* The C variable a loop or a case binds. */
char *
transpiler_value_element_name(const MIRValueElement *element)
{
    char name[256];
    if (element->in_loop) transpiler_mir_loop_binding_name(element->taken_by, element->name, name, sizeof(name));
    else transpiler_mir_match_binding_name(element->taken_by, element->name, name, sizeof(name));
    return pergyra_strdup(name);
}

bool
transpiler_copy_value_elements(TranspilerCtx *ctx, CodeBuf *out, const MIRRoutine *routine, size_t block)
{
    for (size_t i = 0; i < routine->value_element_count; i++) {
        const MIRValueElement *element = &routine->value_elements[i];
        if (element->body != block) continue;
        char *name = transpiler_value_element_name(element);
        char *copy = name != NULL ? transpiler_copy_value(ctx, element->type_name, name) : NULL;
        if (copy != NULL) {
            write_indent_to(out, ctx->indent);
            codebuf_write(out, "%s = %s;\n", name, copy);
        }
        free(name);
        if (copy == NULL) return false;
        free(copy);
    }
    return true;
}

bool
transpiler_release_value_temps(TranspilerCtx *ctx, CodeBuf *out, const MIRInstruction *inst)
{
    for (size_t i = 0; i < inst->value_temp_count; i++) {
        const MIRValueTemp *temp = &inst->value_temps[i];
        char *backing = temp->backing ? transpiler_release_backing(ctx, temp->type_name) : NULL;
        const char *release = temp->backing ? backing : transpiler_release_value_fn(ctx, temp->type_name);
        if (release == NULL) return false;
        write_indent_to(out, ctx->indent);
        codebuf_write(out, "%s(&__pgy_value_%zu);\n", release, temp->slot);
        free(backing);
    }
    return true;
}

/* A zone or a world is laid out after the methods of other types. */
static bool
transpiler_is_laid_out(TranspilerCtx *ctx, const char *type_name, bool all)
{
    const MIRDeclHeader *object = mir_object_declaration(ctx->mir, type_name);
    return all || object == NULL || mir_decl_header_ast_type_or(object, AST_PROGRAM) == AST_CLASS_DECL;
}

static bool
transpiler_define_releases_of(TranspilerCtx *ctx, const MIRInstruction *inst, bool all)
{
    const char *stored = inst->replaced_value_type;
    const char *ended = inst->collection_cleanup_kind == 4 ? inst->abi_type_name : NULL;
    if (stored != NULL && transpiler_is_laid_out(ctx, stored, all) &&
        transpiler_release_value_fn(ctx, stored) == NULL) return false;
    if (ended != NULL && transpiler_is_laid_out(ctx, ended, all) &&
        transpiler_release_value_fn(ctx, ended) == NULL) return false;
    for (size_t i = 0; i < inst->value_temp_count; i++) {
        const MIRValueTemp *temp = &inst->value_temps[i];
        if (!transpiler_is_laid_out(ctx, temp->type_name, all)) continue;
        char *backing = temp->backing ? transpiler_release_backing(ctx, temp->type_name) : NULL;
        bool ready = temp->backing ? backing != NULL
            : transpiler_release_value_fn(ctx, temp->type_name) != NULL;
        free(backing);
        if (!ready) return false;
    }
    return true;
}

bool
transpiler_define_method_releases(TranspilerCtx *ctx, const char *owner, bool all)
{
    if (ctx->mir == NULL) return true;
    CodeBuf *decls = ctx->decls;
    bool ready = true;
    ctx->decls = ctx->out;
    for (size_t i = 0; ready && i < ctx->mir->routine_count; i++) {
        const MIRRoutine *routine = &ctx->mir->routines[i];
        if (routine->kind != MIR_SCOPE_METHOD ||
            (owner != NULL && (routine->owner_name == NULL || strcmp(routine->owner_name, owner) != 0))) continue;
        for (size_t b = 0; ready && b < routine->block_count; b++)
            for (size_t k = 0; ready && k < routine->blocks[b].instruction_count; k++)
                ready = transpiler_define_releases_of(ctx, &routine->blocks[b].instructions[k], all);
    }
    ctx->decls = decls;
    return ready;
}
