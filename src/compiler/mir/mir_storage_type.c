/* Which types hold storage, and whether all of it can be copied and released.
 *
 * The C and LLVM backends walk the same fields, in the same order, when they
 * copy (Clone) and when they release, so this file is the one list of the
 * parts both have to know. */

#include "mir_storage_type.h"

#include <stdlib.h>
#include <string.h>

#include "mir_abi_layout.h"
#include "mir_decl_headers.h"

/* No program struct nests deeper; the Clone of a deeper one is refused. */
#define STORAGE_MAX_DEPTH 16

static bool is_scalar(const char *type)
{
    static const char *const names[] = {"Int", "Long", "Float", "Double", "Bool", "Duration"};
    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++)
        if (strcmp(type, names[i]) == 0) return true;
    return false;
}

const MIRResourceRuntimeRow *mir_storage_release_row(const char *type_name)
{
    if (type_name == NULL) return NULL;
    bool text = strcmp(type_name, "String") == 0;
    /* An Array<String> release depends on who owns the elements. */
    if (!text && (strncmp(type_name, "Array<", 6) != 0 || strcmp(type_name, "Array<String>") == 0))
        return NULL;
    const MIRResourceRuntimeRow *row =
        mir_abi_resource_runtime_row_for_type_name(type_name, "ReleaseStorage");
    return row != NULL && (text || strcmp(row->call_shape, "container_ptr_to_void") == 0) ? row : NULL;
}

static MIRStorageKind kind_at(const MIRProgram *mir, const char *type, int depth);

static MIRStorageKind enum_kind(const MIRDeclHeader *decl)
{
    for (size_t v = 0; v < mir_decl_header_enum_variant_count(decl); v++) {
        const MIRDeclEnumVariant *variant = mir_decl_header_enum_variant(decl, v);
        if (variant == NULL || mir_decl_enum_variant_param_count(variant) != 0) return MIR_STORAGE_OPEN;
    }
    return mir_decl_header_enum_variant_count(decl) != 0 ? MIR_STORAGE_NONE : MIR_STORAGE_OPEN;
}

static MIRStorageKind record_kind(const MIRProgram *mir, const MIRDeclHeader *decl, int depth)
{
    MIRStorageKind kind = MIR_STORAGE_NONE;
    if (mir_decl_header_nominal_kind_or(decl, NOMINAL_DECL_OBJECT) != NOMINAL_DECL_STRUCT ||
        mir_decl_header_generic_param_count(decl) != 0 || mir_decl_header_field_count(decl) == 0)
        return MIR_STORAGE_OPEN;
    for (size_t f = 0; f < mir_decl_header_field_count(decl); f++) {
        const MIRDeclField *field = mir_decl_header_field(decl, f);
        if (field == NULL || mir_decl_field_name(field) == NULL || mir_decl_field_is_subject_like(field) ||
            mir_decl_field_is_dynamic(field)) return MIR_STORAGE_OPEN;
        MIRStorageKind part = kind_at(mir, mir_decl_field_type_name(field), depth + 1);
        if (part == MIR_STORAGE_OPEN) return part;
        if (part == MIR_STORAGE_OWNED) kind = part;
    }
    return kind;
}

/* Declarations by name, with the answer for each one once it is known. */
struct MIRStorageIndex
{
    size_t count;
    struct MIRStorageRow { const MIRDeclHeader *decl; bool known; MIRStorageKind kind; } rows[];
};

static int by_name(const void *a, const void *b)
{
    return strcmp(((const struct MIRStorageRow *)a)->decl->name, ((const struct MIRStorageRow *)b)->decl->name);
}

bool mir_storage_index_build(MIRProgram *mir)
{
    struct MIRStorageIndex *index = calloc(1, sizeof(*index) + mir->decl_header_count * sizeof(index->rows[0]));
    if (index == NULL) return false;
    for (size_t i = 0; i < mir->decl_header_count; i++)
        if (mir->decl_headers[i].name != NULL) index->rows[index->count++].decl = &mir->decl_headers[i];
    qsort(index->rows, index->count, sizeof(index->rows[0]), by_name);
    free(mir->storage_index);
    mir->storage_index = index;
    return true;
}

/* The one declaration of the name. Two of one name answer for nothing. */
static struct MIRStorageRow *row_of(const MIRProgram *mir, const char *type)
{
    struct MIRStorageIndex *index = mir->storage_index;
    size_t low = 0, high = index != NULL ? index->count : 0;
    while (low < high) {
        size_t middle = low + (high - low) / 2;
        int order = strcmp(index->rows[middle].decl->name, type);
        if (order == 0) {
            bool twin = (middle > 0 && strcmp(index->rows[middle - 1].decl->name, type) == 0) ||
                (middle + 1 < index->count && strcmp(index->rows[middle + 1].decl->name, type) == 0);
            return twin ? NULL : &index->rows[middle];
        }
        if (order < 0) low = middle + 1;
        else high = middle;
    }
    return NULL;
}

static MIRStorageKind kind_at(const MIRProgram *mir, const char *type, int depth)
{
    if (type == NULL || depth > STORAGE_MAX_DEPTH) return MIR_STORAGE_OPEN;
    if (is_scalar(type)) return MIR_STORAGE_NONE;
    if (mir_storage_release_row(type) != NULL) return MIR_STORAGE_OWNED;
    if (strchr(type, '<') != NULL) return MIR_STORAGE_OPEN;
    struct MIRStorageRow *row = row_of(mir, type);
    if (row == NULL) return MIR_STORAGE_OPEN;
    if (row->known) return row->kind;
    switch (mir_decl_header_ast_type_or(row->decl, AST_PROGRAM)) {
    case AST_ENUM_DECL: row->kind = enum_kind(row->decl); break;
    case AST_CLASS_DECL: row->kind = record_kind(mir, row->decl, depth); break;
    default: row->kind = MIR_STORAGE_OPEN; break;
    }
    row->known = true;
    return row->kind;
}

MIRStorageKind mir_storage_kind(const MIRProgram *mir, const char *type_name)
{
    return mir != NULL ? kind_at(mir, type_name, 0) : MIR_STORAGE_OPEN;
}

const MIRDeclHeader *mir_storage_record(const MIRProgram *mir, const char *type_name)
{
    if (mir_storage_kind(mir, type_name) != MIR_STORAGE_OWNED) return NULL;
    const struct MIRStorageRow *row = row_of(mir, type_name);
    return row != NULL && mir_decl_header_ast_type_or(row->decl, AST_PROGRAM) == AST_CLASS_DECL
        ? row->decl : NULL;
}

const char *mir_storage_type_name(const MIRProgram *mir, const char *type_name)
{
    const MIRResourceRuntimeRow *row = mir_storage_release_row(type_name);
    if (row != NULL) return row->abi_type_name;
    const MIRDeclHeader *record = mir_storage_record(mir, type_name);
    return record != NULL ? record->name : NULL;
}
