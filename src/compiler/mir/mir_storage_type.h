#ifndef PGY_MIR_STORAGE_TYPE_H
#define PGY_MIR_STORAGE_TYPE_H

#include "../mir.h"

/* What storage a value of a type holds besides itself.
 * NONE: nothing, a copy of the value is a value of its own.
 * VIEW: slices, which look at storage of somebody else. A copy of the value
 * is another view of the same storage.
 * OWNED: both backends copy all of it (Clone) and release all of it. Slices
 * that lie beside it look where they looked before.
 * OPEN: some part has no release yet, so nothing of the type is released. */
typedef enum
{
    MIR_STORAGE_OPEN,
    MIR_STORAGE_NONE,
    MIR_STORAGE_VIEW,
    MIR_STORAGE_OWNED
} MIRStorageKind;

/* Look declarations up by name from here on. Run once they are all there. */
bool mir_storage_index_build(MIRProgram *mir);
void mir_storage_index_free(MIRProgram *mir);

MIRStorageKind mir_storage_kind(const MIRProgram *mir, const char *type_name);

/* Whether a VIEW or OWNED value holds slices. */
bool mir_storage_has_slices(const MIRProgram *mir, const char *type_name);

/* The runtime release of a String or an Array of numbers, or NULL. */
const MIRResourceRuntimeRow *mir_storage_release_row(const char *type_name);

/* The name of an OWNED type as it is stored, which lives as long as the
 * program does, or NULL. */
const char *mir_storage_type_name(const MIRProgram *mir, const char *type_name);

/* The type of the elements of an OWNED Array, which lives as long as the
 * program does, or NULL. */
const char *mir_storage_element(const MIRProgram *mir, const char *type_name);

/* Whether both names spell one type. */
bool mir_storage_same_type(const char *a, const char *b);

/* A way to make a value of a type, and the parts it is made of: the
 * fields of a struct, or what an Option, a Result or an enum holds under one
 * of its tags. */
typedef struct
{
    const char *name;
    const MIRDeclHeader *record;
    const MIRDeclEnumVariant *variant;
    const char *part;       /* of an Option or a Result */
    size_t count;
} MIRStorageCase;

/* The ways in the order of their tags. False after the last one, and for a
 * type that has none. */
bool mir_storage_case(const MIRProgram *mir, const char *type_name, size_t index, MIRStorageCase *out);
const char *mir_storage_case_part(const MIRStorageCase *of, size_t i);

/* Whether a value of the type is released part by part. */
bool mir_storage_has_parts(const MIRProgram *mir, const char *type_name);

/* The one declaration of the name, whatever it declares, or NULL. */
const MIRDeclHeader *mir_storage_declaration(const MIRProgram *mir, const char *type_name);

/* The declaration of a struct whose values hold storage by their fields. */
const MIRDeclHeader *mir_storage_record(const MIRProgram *mir, const char *type_name);

#endif
