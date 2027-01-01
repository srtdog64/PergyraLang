#ifndef PGY_MIR_STORAGE_TYPE_H
#define PGY_MIR_STORAGE_TYPE_H

#include "../mir.h"

/* What storage a value of a type holds besides itself.
 * NONE: nothing, a copy of the value is a value of its own.
 * OWNED: both backends copy all of it (Clone) and release all of it.
 * OPEN: some part has no release yet, so nothing of the type is released. */
typedef enum
{
    MIR_STORAGE_OPEN,
    MIR_STORAGE_NONE,
    MIR_STORAGE_OWNED
} MIRStorageKind;

/* Look declarations up by name from here on. Run once they are all there. */
bool mir_storage_index_build(MIRProgram *mir);

MIRStorageKind mir_storage_kind(const MIRProgram *mir, const char *type_name);

/* The runtime release of a String or an Array of numbers, or NULL. */
const MIRResourceRuntimeRow *mir_storage_release_row(const char *type_name);

/* The name of an OWNED type as it is stored, which lives as long as the
 * program does, or NULL. */
const char *mir_storage_type_name(const MIRProgram *mir, const char *type_name);

/* The declaration of a struct whose values hold storage by their fields. */
const MIRDeclHeader *mir_storage_record(const MIRProgram *mir, const char *type_name);

#endif
