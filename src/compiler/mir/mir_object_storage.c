/* Which fields of subjects, vessels, zones and worlds release what a store
 * replaces.
 *
 * The release plan reads the bodies of functions and methods. Intents, roles
 * and whatever else names a field of an object, one of its methods, or a
 * function that takes one, is not read there, so the fields it may reach keep
 * what they hold. So do the fields of objects that lie in a container or in a
 * record, where a copy of the object would share its storage. */

#include "mir_object_storage.h"

#include <stdlib.h>
#include <string.h>

#include "mir_base_helpers.h"
#include "mir_decl_headers.h"
#include "mir_source_local_expr_types.h"
#include "mir_storage_type.h"
#include "mir_value_release_internal.h"

/* Objects are embedded in each other, so they cannot nest without end. */
#define OBJECT_MAX_DEPTH 16

const MIRDeclHeader *mir_object_declaration(const MIRProgram *mir, const char *type_name)
{
    const MIRDeclHeader *decl = type_name != NULL ? mir_storage_declaration(mir, type_name) : NULL;
    if (decl == NULL) return NULL;
    switch (mir_decl_header_ast_type_or(decl, AST_PROGRAM)) {
    case AST_ZONE_DECL: case AST_WORLD_DECL: return decl;
    case AST_CLASS_DECL: break;
    default: return NULL;
    }
    NominalDeclKind kind = mir_decl_header_nominal_kind_or(decl, NOMINAL_DECL_OBJECT);
    return kind == NOMINAL_DECL_SUBJECT || kind == NOMINAL_DECL_VESSEL ? decl : NULL;
}

const MIRDeclHeader *mir_object_of(const MIRRoutine *r, const ASTNode *expr)
{
    MIRSourceLocalTypeScratch scratch = {0};
    return expr == NULL ? NULL : mir_object_declaration(r->program,
        mir_source_local_expr_type_name(r->program, r, &scratch, (ASTNode *)expr));
}

const MIRDeclHeader *mir_object_constructed(const MIRRoutine *r, const ASTNode *expr)
{
    if (expr == NULL || expr->type != AST_CALL || ast_call_semantic_callee_value_binding_id(expr) != 0) return NULL;
    const MIRDeclHeader *decl = mir_object_declaration(r->program, ast_identifier_name(ast_call_callee(expr)));
    return decl != NULL && mir_decl_header_source_syntax_id(decl) != 0 &&
        ast_call_semantic_callee_decl_id(expr) == mir_decl_header_source_syntax_id(decl) ? decl : NULL;
}

static MIRDeclField *field_named(const MIRDeclHeader *decl, const char *name)
{
    for (size_t f = 0; name != NULL && f < decl->field_metadata_count; f++)
        if (decl->field_metadata[f].name != NULL && strcmp(decl->field_metadata[f].name, name) == 0)
            return &decl->field_metadata[f];
    return NULL;
}

const MIRDeclField *mir_object_field(const MIRRoutine *r, const ASTNode *place)
{
    while (place != NULL && (place->type == AST_MEMBER_ACCESS || place->type == AST_ARRAY_ACCESS)) {
        if (place->type == AST_ARRAY_ACCESS) {
            place = ast_array_access_array(place);
            continue;
        }
        const MIRDeclHeader *object = mir_object_of(r, ast_member_object(place));
        if (object != NULL) {
            const MIRDeclField *field = field_named(object, ast_member_name(place));
            return field != NULL && mir_object_declaration(r->program, field->type_name) == NULL ? field : NULL;
        }
        place = ast_member_object(place);
    }
    return NULL;
}

bool mir_object_field_deny(const MIRDeclField *field)
{
    bool held = field->releases_storage || field->keeps_slices;
    ((MIRDeclField *)field)->releases_storage = ((MIRDeclField *)field)->keeps_slices = false;
    return held;
}

static bool deny_at(const MIRProgram *mir, const MIRDeclHeader *object, int depth)
{
    bool held = false;
    for (size_t f = 0; depth < OBJECT_MAX_DEPTH && f < object->field_metadata_count; f++) {
        const MIRDeclHeader *inner = mir_object_declaration(mir, object->field_metadata[f].type_name);
        held |= mir_object_field_deny(&object->field_metadata[f]);
        if (inner != NULL) held |= deny_at(mir, inner, depth + 1);
    }
    return held;
}

bool mir_object_deny(const MIRProgram *mir, const MIRDeclHeader *object)
{
    return deny_at(mir, object, 0);
}

static bool copied_at(const MIRProgram *mir, const MIRDeclHeader *object, int depth)
{
    NominalDeclKind kind = mir_decl_header_nominal_kind_or(object, NOMINAL_DECL_OBJECT);
    bool deep = depth < OBJECT_MAX_DEPTH && mir_decl_header_ast_type_or(object, AST_PROGRAM) == AST_CLASS_DECL &&
        (kind == NOMINAL_DECL_VESSEL || depth == 0);
    for (size_t f = 0; deep && f < object->field_metadata_count; f++) {
        const MIRDeclHeader *inner = mir_object_declaration(mir, object->field_metadata[f].type_name);
        deep = inner == NULL || copied_at(mir, inner, depth + 1);
    }
    return deep;
}

bool mir_object_clone_is_deep(const MIRProgram *mir, const MIRDeclHeader *object)
{
    return copied_at(mir, object, 0);
}

static bool promises_at(const MIRProgram *mir, const MIRDeclHeader *object, bool slices, int depth)
{
    for (size_t f = 0; depth < OBJECT_MAX_DEPTH && f < object->field_metadata_count; f++) {
        const MIRDeclField *field = &object->field_metadata[f];
        const MIRDeclHeader *inner = mir_object_declaration(mir, field->type_name);
        if (field->releases_storage || (slices && field->keeps_slices) ||
            (inner != NULL && promises_at(mir, inner, slices, depth + 1))) return true;
    }
    return false;
}

bool mir_object_releases(const MIRProgram *mir, const MIRDeclHeader *object)
{
    return promises_at(mir, object, false, 0);
}

bool mir_object_promises(const MIRProgram *mir, const MIRDeclHeader *object)
{
    return promises_at(mir, object, true, 0);
}

static bool keeps_at(const MIRProgram *mir, const MIRDeclHeader *object, int depth, bool *any)
{
    for (size_t f = 0; depth < OBJECT_MAX_DEPTH && f < object->field_metadata_count; f++) {
        const MIRDeclField *field = &object->field_metadata[f];
        const MIRDeclHeader *inner = mir_object_declaration(mir, field->type_name);
        bool slices = mir_storage_has_slices(mir, field->type_name);
        *any |= slices;
        if ((slices && !field->keeps_slices) || (inner != NULL && !keeps_at(mir, inner, depth + 1, any))) return false;
    }
    return depth < OBJECT_MAX_DEPTH;
}

bool mir_object_keeps_slices(const MIRProgram *mir, const MIRDeclHeader *object)
{
    bool any = false;
    return keeps_at(mir, object, 0, &any) && any;
}

bool mir_object_part_releases(const MIRProgram *mir, const MIRDeclHeader *decl, const MIRDeclField *field)
{
    if (mir_object_declaration(mir, decl->name) != decl)
        return mir_storage_kind(mir, field->type_name) == MIR_STORAGE_OWNED;
    const MIRDeclHeader *inner = mir_object_declaration(mir, field->type_name);
    return inner != NULL ? mir_object_releases(mir, inner) : field->releases_storage;
}

/* Layers, projections and directives of a zone or a world move what its
 * members hold by code of their own. */
static bool is_plain(const MIRDeclHeader *object)
{
    if (object->generic_param_count != 0 || object->zone_refresh_count != 0 || object->zone_state_count != 0 ||
        object->world_state_count != 0 || object->world_directive_count != 0 || object->field_claim_count != 0)
        return false;
    for (size_t f = 0; f < object->field_metadata_count; f++) {
        const MIRDeclField *field = &object->field_metadata[f];
        if (field->is_dynamic || field->is_relation_layer || field->is_pool_layer || field->is_tobject_like ||
            field->kind == MIR_DECL_FIELD_SHARED || field->kind == MIR_DECL_FIELD_ZONE_LAYER_SLOT ||
            field->kind == MIR_DECL_FIELD_ROLE_SLOT || field->kind == MIR_DECL_FIELD_ROSTER_SLOT ||
            field->kind == MIR_DECL_FIELD_WORLD_ROSTER_SLOT) return false;
    }
    return true;
}

/* A name that leads to an object, and how often a body that is not read by
 * the release plan says it. */
typedef struct
{
    const char *name;
    const MIRDeclHeader *object;
} ObjectName;

typedef struct
{
    const MIRProgram *mir;
    ObjectName *names;
    size_t count, capacity;
    uint8_t *planned;           /* nodes of the bodies that are read */
    size_t nodes;
    bool marks, failed;
} Census;

static void add_name(Census *c, const char *name, const MIRDeclHeader *object)
{
    if (name == NULL) return;
    if (!mir_value_grow((void **)&c->names, c->count, &c->capacity, sizeof(*c->names))) c->failed = true;
    else c->names[c->count++] = (ObjectName){name, object};
}

static int by_name(const void *a, const void *b)
{
    return strcmp(((const ObjectName *)a)->name, ((const ObjectName *)b)->name);
}

static void say(Census *c, const char *name)
{
    size_t low = 0, high = c->count;
    while (name != NULL && low < high) {
        size_t middle = low + (high - low) / 2;
        if (strcmp(c->names[middle].name, name) < 0) low = middle + 1;
        else high = middle;
    }
    for (; name != NULL && low < c->count && strcmp(c->names[low].name, name) == 0; low++) {
        mir_object_deny(c->mir, c->names[low].object);
    }
}

static void visit_body(ASTNode *node, void *context)
{
    Census *c = context;
    uint32_t id = ast_node_stable_id(node);
    bool known = id != 0 && id < c->nodes;
    if (c->marks) {
        if (known) c->planned[id] = 1;
    } else if (!known || !c->planned[id]) {
        if (node->type == AST_IDENTIFIER) say(c, ast_identifier_name(node));
        if (node->type == AST_MEMBER_ACCESS) say(c, ast_member_name(node));
    }
}

static void visit_list(Census *c, ASTNode **list, size_t count)
{
    for (size_t i = 0; i < count; i++)
        if (list[i] != NULL) ast_visit_nodes(list[i], visit_body, c);
}

static bool read_other_bodies(Census *c)
{
    const MIRProgram *mir = c->mir;
    c->nodes = mir->string_lifetime != NULL ? mir->string_lifetime->count : 0;
    c->planned = calloc(c->nodes + 1, sizeof(*c->planned));
    if (c->planned == NULL || c->failed) return false;
    qsort(c->names, c->count, sizeof(*c->names), by_name);
    for (int marks = 1; marks >= 0; marks--) {
        c->marks = marks != 0;
        for (size_t i = 0; i < mir->routine_count; i++) {
            const MIRRoutine *r = &mir->routines[i];
            if (r->ast != NULL && mir_value_routine_has_plan(r) == c->marks)
                ast_visit_nodes(r->ast, visit_body, c);
        }
    }
    ASTNode **lists[] = {mir->externs, mir->types, mir->abilities, mir->roles, mir->parties, mir->rosters,
        mir->worlds, mir->relations, mir->effects, mir->zones, mir->events, mir->intents, mir->functions};
    size_t counts[] = {mir->extern_count, mir->type_count, mir->ability_count, mir->role_count, mir->party_count,
        mir->roster_count, mir->world_count, mir->relation_count, mir->effect_count, mir->zone_count,
        mir->event_count, mir->intent_count, mir->function_count};
    for (size_t k = 0; k < sizeof(lists) / sizeof(lists[0]); k++) visit_list(c, lists[k], counts[k]);
    return true;
}

static bool is_word(char c)
{
    return c == '_' || (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

/* `Array<Hero>`, `Option<Hero>` and the like hold copies of a Hero. */
static void deny_contained(const MIRProgram *mir, const char *type)
{
    if (type == NULL || strchr(type, '<') == NULL) return;
    for (size_t i = 0; i < mir->decl_header_count; i++) {
        const MIRDeclHeader *object = mir_object_declaration(mir, mir->decl_headers[i].name);
        size_t length = object != NULL ? strlen(object->name) : 0;
        const char *at = object != NULL ? strstr(type, object->name) : NULL;
        for (; at != NULL; at = strstr(at + 1, object->name)) {
            if ((at > type && is_word(at[-1])) || is_word(at[length])) continue;
            mir_object_deny(mir, object);
            break;
        }
    }
}

static void deny_copied(const MIRProgram *mir)
{
    for (size_t i = 0; i < mir->decl_header_count; i++) {
        const MIRDeclHeader *decl = &mir->decl_headers[i];
        bool holds = mir_object_declaration(mir, decl->name) == decl;
        for (size_t f = 0; f < decl->field_metadata_count; f++) {
            const MIRDeclHeader *inner = mir_object_declaration(mir, decl->field_metadata[f].type_name);
            if (inner != NULL && !holds) mir_object_deny(mir, inner);
            deny_contained(mir, decl->field_metadata[f].type_name);
        }
    }
    for (size_t i = 0; i < mir->routine_count; i++) {
        const MIRRoutine *r = &mir->routines[i];
        deny_contained(mir, r->return_type_name);
        for (size_t q = 0; r->param_type_names != NULL && q < r->param_count; q++)
            deny_contained(mir, r->param_type_names[q]);
        for (size_t l = 0; l < r->source_local_type_count; l++)
            deny_contained(mir, r->source_local_types[l].type_name);
    }
}

bool mir_object_fields_start(MIRProgram *mir)
{
    Census census = {.mir = mir};
    bool any = false;
    for (size_t i = 0; i < mir->decl_header_count; i++) {
        MIRDeclHeader *object = &mir->decl_headers[i];
        bool follows = !mir->has_top_level_exec && mir->domain_projection_member_assignment_fact_count == 0 &&
            mir_object_declaration(mir, object->name) == object && is_plain(object);
        for (size_t f = 0; f < object->field_metadata_count; f++) {
            MIRDeclField *field = &object->field_metadata[f];
            field->releases_storage = follows && field->initializer == NULL &&
                mir_storage_kind(mir, field->type_name) == MIR_STORAGE_OWNED;
            field->keeps_slices = follows && field->initializer == NULL &&
                mir_storage_has_slices(mir, field->type_name);
            any |= field->releases_storage || field->keeps_slices;
        }
    }
    mir->objects_followed = any;
    if (!any) return true;
    for (size_t i = 0; i < mir->decl_header_count; i++) {
        const MIRDeclHeader *object = mir_object_declaration(mir, mir->decl_headers[i].name);
        if (object != &mir->decl_headers[i] ||  !mir_object_promises(mir, object)) continue;
        for (size_t f = 0; f < object->field_metadata_count; f++) add_name(&census, object->field_metadata[f].name, object);
        for (size_t m = 0; m < object->method_metadata_count; m++) add_name(&census, object->method_metadata[m].name, object);
    }
    for (size_t i = 0; i < mir->routine_count; i++) {
        const MIRRoutine *r = &mir->routines[i];
        for (size_t q = 0; r->param_type_names != NULL && q < r->param_count; q++) {
            const MIRDeclHeader *object = mir_object_declaration(mir, r->param_type_names[q]);
            if (object != NULL) add_name(&census, r->name, object);
        }
    }
    bool valid = read_other_bodies(&census);
    free(census.names);
    free(census.planned);
    if (valid) deny_copied(mir);
    return valid;
}
