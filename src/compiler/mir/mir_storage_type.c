/* Which types hold storage, and whether all of it can be copied and released.
 *
 * The C and LLVM backends walk the same fields, in the same order, when they
 * copy (Clone) and when they release, so this file is the one list of the
 * parts both have to know. */

#include "mir_storage_type.h"

#include <stdlib.h>
#include <string.h>

#include "../../common/string_compat.h"
#include "mir_abi_layout.h"
#include "mir_decl_headers.h"

/* No program struct nests deeper; the Clone of a deeper one is refused. */
#define STORAGE_MAX_DEPTH 16

static const char *scalar_name(const char *type)
{
    static const char *const names[] = {"Int", "Long", "Float", "Double", "Bool", "Duration"};
    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++)
        if (strcmp(type, names[i]) == 0) return names[i];
    return NULL;
}

const MIRResourceRuntimeRow *mir_storage_release_row(const char *type_name)
{
    if (type_name == NULL) return NULL;
    bool text = strcmp(type_name, "String") == 0;
    /* The elements of an Array<String> are released one by one. */
    if (!text && (strncmp(type_name, "Array<", 6) != 0 || strcmp(type_name, "Array<String>") == 0))
        return NULL;
    const MIRResourceRuntimeRow *row =
        mir_abi_resource_runtime_row_for_type_name(type_name, "ReleaseStorage");
    return row != NULL && (text || strcmp(row->call_shape, "container_ptr_to_void") == 0) ? row : NULL;
}

static MIRStorageKind kind_at(const MIRProgram *mir, const char *type, int depth);

static bool is_slice(const char *type)
{
    return type != NULL && strncmp(type, "Slice<", 6) == 0;
}

/* What lies under a tag. Nobody follows a slice there. */
static MIRStorageKind held_kind(const MIRProgram *mir, const char *type, int depth)
{
    MIRStorageKind kind = kind_at(mir, type, depth + 1);
    return kind == MIR_STORAGE_VIEW || mir_storage_has_slices(mir, type) ? MIR_STORAGE_OPEN : kind;
}

static MIRStorageKind enum_kind(const MIRProgram *mir, const MIRDeclHeader *decl, int depth)
{
    MIRStorageKind kind = MIR_STORAGE_NONE;
    if (mir_decl_header_enum_variant_count(decl) == 0 || mir_decl_header_generic_param_count(decl) != 0)
        return MIR_STORAGE_OPEN;
    for (size_t v = 0; v < mir_decl_header_enum_variant_count(decl); v++) {
        const MIRDeclEnumVariant *variant = mir_decl_header_enum_variant(decl, v);
        if (variant == NULL || mir_decl_enum_variant_name(variant) == NULL) return MIR_STORAGE_OPEN;
        for (size_t i = 0; i < mir_decl_enum_variant_param_count(variant); i++) {
            MIRStorageKind part = held_kind(mir, mir_decl_enum_variant_param_type_name(variant, i), depth);
            if (part == MIR_STORAGE_OPEN) return part;
            if (part > kind) kind = part;
        }
    }
    return kind;
}

static MIRStorageKind record_kind(const MIRProgram *mir, const MIRDeclHeader *decl, int depth, bool *slices)
{
    MIRStorageKind kind = MIR_STORAGE_NONE;
    *slices = false;
    NominalDeclKind nominal = mir_decl_header_nominal_kind_or(decl, NOMINAL_DECL_OBJECT);
    if ((nominal != NOMINAL_DECL_STRUCT && nominal != NOMINAL_DECL_CLASS) ||
        mir_decl_header_generic_param_count(decl) != 0 || mir_decl_header_field_count(decl) == 0)
        return MIR_STORAGE_OPEN;
    for (size_t f = 0; f < mir_decl_header_field_count(decl); f++) {
        const MIRDeclField *field = mir_decl_header_field(decl, f);
        if (field == NULL || mir_decl_field_name(field) == NULL || mir_decl_field_is_subject_like(field) ||
            mir_decl_field_is_dynamic(field)) return MIR_STORAGE_OPEN;
        MIRStorageKind part = kind_at(mir, mir_decl_field_type_name(field), depth + 1);
        if (part == MIR_STORAGE_OPEN) return part;
        if (part > kind) kind = part;
        *slices |= mir_storage_has_slices(mir, mir_decl_field_type_name(field));
    }
    return kind;
}

/* A type made of other types some value has, under the name it is stored by:
 * an Array of its part, an Option or a Result that holds one of its parts. */
struct MIRStorageBuilt
{
    char *name, *parts[2];
    MIRStorageKind kind;
    bool slices, array;
};

/* Declarations by name, with the answer for each one once it is known, and
 * the types made of others met so far, by the hash of their names. */
struct MIRStorageIndex
{
    struct MIRStorageBuilt *built;
    size_t built_count, built_slots;
    size_t count;
    struct MIRStorageRow { const MIRDeclHeader *decl; bool known, slices; MIRStorageKind kind; } rows[];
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
    mir_storage_index_free(mir);
    mir->storage_index = index;
    return true;
}

static void free_built(struct MIRStorageBuilt *made)
{
    free(made->name);
    free(made->parts[0]);
    free(made->parts[1]);
}

void mir_storage_index_free(MIRProgram *mir)
{
    struct MIRStorageIndex *index = mir->storage_index;
    for (size_t i = 0; index != NULL && i < index->built_slots; i++) free_built(&index->built[i]);
    if (index != NULL) free(index->built);
    free(index);
    mir->storage_index = NULL;
}

static struct MIRStorageBuilt *built_slot(const struct MIRStorageIndex *index, const char *type)
{
    size_t h = 1469598103934665603u;
    for (const char *c = type; *c; c++) if (*c != ' ') h = (h ^ (unsigned char)*c) * 1099511628211u;
    size_t at = h & (index->built_slots - 1);
    while (index->built[at].name != NULL && !mir_storage_same_type(index->built[at].name, type))
        at = (at + 1) & (index->built_slots - 1);
    return &index->built[at];
}

static bool grow_built(struct MIRStorageIndex *index)
{
    struct MIRStorageIndex wider = {.built_slots = index->built_slots ? index->built_slots * 2 : 64};
    if (index->built_count * 2 < index->built_slots) return true;
    wider.built = calloc(wider.built_slots, sizeof(*wider.built));
    if (wider.built == NULL) return false;
    for (size_t i = 0; i < index->built_slots; i++)
        if (index->built[i].name != NULL) *built_slot(&wider, index->built[i].name) = index->built[i];
    free(index->built);
    index->built = wider.built;
    index->built_slots = wider.built_slots;
    return true;
}

/* The types between the angle brackets, without the spaces around them. */
static bool split_parts(const char *from, const char *end, char *parts[2], size_t count)
{
    for (size_t i = 0; i < count; i++) {
        const char *stop = from;
        for (int depth = 0; stop < end && (depth != 0 || *stop != ','); stop++)
            depth += *stop == '<' ? 1 : *stop == '>' ? -1 : 0;
        while (from < stop && *from == ' ') from++;
        if (from == stop || (stop == end) != (i + 1 == count)) return false;
        parts[i] = pergyra_strndup(from, (size_t)(stop - from));
        if (parts[i] == NULL) return false;
        from = stop + 1;
    }
    return true;
}

static void judge_built(const MIRProgram *mir, struct MIRStorageBuilt *made, size_t count, int depth)
{
    made->kind = MIR_STORAGE_NONE;
    for (size_t i = 0; i < count; i++) {
        MIRStorageKind part = made->array ? kind_at(mir, made->parts[i], depth + 1)
            : held_kind(mir, made->parts[i], depth);
        if (part == MIR_STORAGE_OPEN || made->kind == MIR_STORAGE_OPEN) made->kind = MIR_STORAGE_OPEN;
        else if (part > made->kind) made->kind = part;
    }
    if (!made->array || made->kind == MIR_STORAGE_OPEN) return;
    made->kind = MIR_STORAGE_OWNED;
    made->slices = mir_storage_has_slices(mir, made->parts[0]);
}

static const struct MIRStorageBuilt *built_of(const MIRProgram *mir, const char *type, int depth)
{
    static const struct { const char *name; size_t parts; } forms[] = {{"Array<", 1}, {"Option<", 1}, {"Result<", 2}};
    struct MIRStorageIndex *index = mir->storage_index;
    size_t length = type != NULL ? strlen(type) : 0, form = 0;
    while (form < 3 && length != 0 && strncmp(type, forms[form].name, strlen(forms[form].name)) != 0) form++;
    if (index == NULL || length == 0 || form == 3 || type[length - 1] != '>' || !grow_built(index)) return NULL;
    struct MIRStorageBuilt *slot = built_slot(index, type);
    if (slot->name != NULL) return slot;
    struct MIRStorageBuilt made = {.name = pergyra_strdup(type), .array = form == 0};
    if (made.name == NULL || !split_parts(type + strlen(forms[form].name), type + length - 1, made.parts,
            forms[form].parts)) {
        free_built(&made);
        return NULL;
    }
    judge_built(mir, &made, forms[form].parts, depth);
    /* A part may have added types of its own. */
    if (!grow_built(index)) { free_built(&made); return NULL; }
    slot = built_slot(index, type);
    if (slot->name == NULL) {
        *slot = made;
        index->built_count++;
    } else {
        free_built(&made);
    }
    return slot;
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
    if (scalar_name(type) != NULL) return MIR_STORAGE_NONE;
    if (mir_storage_release_row(type) != NULL) return MIR_STORAGE_OWNED;
    const struct MIRStorageBuilt *built = built_of(mir, type, depth);
    if (built != NULL) return built->kind;
    if (is_slice(type)) return MIR_STORAGE_VIEW;
    if (strchr(type, '<') != NULL) return MIR_STORAGE_OPEN;
    struct MIRStorageRow *row = row_of(mir, type);
    if (row == NULL) return MIR_STORAGE_OPEN;
    if (row->known) return row->kind;
    /* A type that holds values of its own type has no release yet. */
    row->known = true;
    row->kind = MIR_STORAGE_OPEN;
    switch (mir_decl_header_ast_type_or(row->decl, AST_PROGRAM)) {
    case AST_ENUM_DECL: row->kind = enum_kind(mir, row->decl, depth); break;
    case AST_CLASS_DECL: row->kind = record_kind(mir, row->decl, depth, &row->slices); break;
    default: break;
    }
    return row->kind;
}

MIRStorageKind mir_storage_kind(const MIRProgram *mir, const char *type_name)
{
    return mir != NULL ? kind_at(mir, type_name, 0) : MIR_STORAGE_OPEN;
}

bool mir_storage_has_slices(const MIRProgram *mir, const char *type_name)
{
    if (is_slice(type_name)) return true;
    if (mir_storage_kind(mir, type_name) < MIR_STORAGE_VIEW || mir_storage_release_row(type_name) != NULL) return false;
    const struct MIRStorageBuilt *built = built_of(mir, type_name, 0);
    const struct MIRStorageRow *row = built == NULL ? row_of(mir, type_name) : NULL;
    return built != NULL ? built->slices : row != NULL && row->slices;
}

const MIRDeclHeader *mir_storage_declaration(const MIRProgram *mir, const char *type_name)
{
    const struct MIRStorageRow *row = row_of(mir, type_name);
    return row != NULL ? row->decl : NULL;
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
    if (mir_storage_kind(mir, type_name) != MIR_STORAGE_OWNED) return NULL;
    const MIRResourceRuntimeRow *runtime = mir_storage_release_row(type_name);
    if (runtime != NULL) return runtime->abi_type_name;
    const struct MIRStorageBuilt *built = built_of(mir, type_name, 0);
    if (built != NULL) return built->name;
    const struct MIRStorageRow *row = row_of(mir, type_name);
    return row != NULL ? row->decl->name : NULL;
}

const char *mir_storage_element(const MIRProgram *mir, const char *type_name)
{
    const struct MIRStorageBuilt *built = mir != NULL ? built_of(mir, type_name, 0) : NULL;
    return built != NULL && built->array && built->kind == MIR_STORAGE_OWNED ? built->parts[0] : NULL;
}

bool mir_storage_same_type(const char *a, const char *b)
{
    if (a == NULL || b == NULL) return false;
    for (;; a++, b++) {
        while (*a == ' ') a++;
        while (*b == ' ') b++;
        if (*a != *b) return false;
        if (*a == '\0') return true;
    }
}

bool mir_storage_case(const MIRProgram *mir, const char *type_name, size_t index, MIRStorageCase *out)
{
    static const char *const tags[2][2] = {{"Some", "None"}, {"Ok", "Err"}};
    *out = (MIRStorageCase){0};
    if (mir == NULL || mir_storage_release_row(type_name) != NULL) return false;
    const struct MIRStorageBuilt *built = built_of(mir, type_name, 0);
    if (built != NULL) {
        if (built->array || index > 1) return false;
        out->name = tags[built->parts[1] != NULL][index];
        out->part = built->parts[index];
        out->count = out->part != NULL;
        return true;
    }
    const MIRDeclHeader *decl = mir_storage_declaration(mir, type_name);
    if (decl == NULL) return false;
    if (mir_decl_header_ast_type_or(decl, AST_PROGRAM) == AST_CLASS_DECL) {
        *out = (MIRStorageCase){.name = decl->name, .record = decl, .count = mir_decl_header_field_count(decl)};
        return index == 0;
    }
    out->variant = mir_decl_header_enum_variant(decl, index);
    if (out->variant == NULL) return false;
    out->name = mir_decl_enum_variant_name(out->variant);
    out->count = mir_decl_enum_variant_param_count(out->variant);
    return true;
}

const char *mir_storage_case_part(const MIRStorageCase *of, size_t i)
{
    if (i >= of->count) return NULL;
    if (of->record != NULL) return mir_decl_field_type_name(mir_decl_header_field(of->record, i));
    return of->variant != NULL ? mir_decl_enum_variant_param_type_name(of->variant, i) : of->part;
}

bool mir_storage_has_parts(const MIRProgram *mir, const char *type_name)
{
    return mir_storage_release_row(type_name) == NULL && mir_storage_kind(mir, type_name) == MIR_STORAGE_OWNED;
}
