#ifndef PGY_MIR_OBJECT_STORAGE_H
#define PGY_MIR_OBJECT_STORAGE_H

#include "../mir.h"

/* Subjects, vessels, zones and worlds are objects: they stay where they are
 * and are named, not copied. A field of one whose every store is known, and
 * puts storage of its own there, releases what a store replaces
 * (MIRDeclField.releases_storage). */

/* The declaration of an object type, or NULL. */
const MIRDeclHeader *mir_object_declaration(const MIRProgram *mir, const char *type_name);

/* The object type of an expression, or NULL. */
const MIRDeclHeader *mir_object_of(const MIRRoutine *r, const ASTNode *expr);

/* The object type this call constructs, or NULL. */
const MIRDeclHeader *mir_object_constructed(const MIRRoutine *r, const ASTNode *expr);

/* The field of the nearest object `place` lies in. NULL: it is an object
 * itself, or lies in none. */
const MIRDeclField *mir_object_field(const MIRRoutine *r, const ASTNode *place);

/* Start from every field the release plan can see all the uses of. */
bool mir_object_fields_start(MIRProgram *mir);

/* Take the promise back for one field, or for an object and what lies in
 * it. True when there was one to take back. */
bool mir_object_field_deny(const MIRDeclField *field);
bool mir_object_deny(const MIRProgram *mir, const MIRDeclHeader *object);

/* A Clone copies a subject and its vessels. What another subject, a zone or
 * a world holds inside it stays shared. */
bool mir_object_clone_is_deep(const MIRProgram *mir, const MIRDeclHeader *object);

/* Whether the release of a record or of an object releases this field. */
bool mir_object_part_releases(const MIRProgram *mir, const MIRDeclHeader *decl, const MIRDeclField *field);

/* Whether an object type still has such a field. */
bool mir_object_releases(const MIRProgram *mir, const MIRDeclHeader *object);

/* Whether there is anything to take back for the object. */
bool mir_object_promises(const MIRProgram *mir, const MIRDeclHeader *object);

/* Whether slices lie in the object, and all of them stay there. */
bool mir_object_keeps_slices(const MIRProgram *mir, const MIRDeclHeader *object);

#endif
