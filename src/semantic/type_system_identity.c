#include "type_system_registry_internal.h"

/* Frozen builtin codes 1..29; UNKNOWN is not a valid type identity. */
static Type *type_identity_builtin(uint32_t code)
{
    switch (code) {
    case 1: return TYPE_INT;
    case 2: return TYPE_LONG;
    case 3: return TYPE_DURATION;
    case 4: return TYPE_FLOAT;
    case 5: return TYPE_DOUBLE;
    case 6: return TYPE_BOOL;
    case 7: return TYPE_STRING;
    case 8: return TYPE_PROJECTION;
    case 9: return TYPE_QUBIT;
    case 10: return TYPE_VOID;
    case 11: return TYPE_NEVER;
    case 12: return TYPE_ARRAY;
    case 13: return TYPE_SLICE;
    case 14: return TYPE_LIST;
    case 15: return TYPE_QUEUE;
    case 16: return TYPE_HASHMAP;
    case 17: return TYPE_SET;
    case 18: return TYPE_BOX;
    case 19: return TYPE_RC;
    case 20: return TYPE_WEAK;
    case 21: return TYPE_CHANNEL;
    case 22: return TYPE_FUTURE;
    case 23: return TYPE_REMOTE_FUTURE;
    case 24: return TYPE_TOKEN;
    case 25: return TYPE_DEVICE_SLOT;
    case 26: return TYPE_ALLOCATOR;
    case 27: return TYPE_TEXT_BUILDER;
    case 28: return TYPE_RESULT;
    case 29: return TYPE_OPTION;
    default: return NULL;
    }
}

const Type *
type_registry_resolve_identity(const TypeRegistry *registry, PgyTypeIdentity id)
{
    if (registry == NULL || registry->generation == 0
        || (uint32_t)(id >> 32) != registry->generation)
        return NULL;
    uint32_t code = (uint32_t)id;
    uint32_t ordinal = code & TYPE_ID_ORDINAL_MAX;
    if (ordinal == 0)
        return NULL;
    if (code & TYPE_ID_BUILTIN) {
        Type *type = type_identity_builtin(ordinal);
        return type != NULL && type->identity == code ? type : NULL;
    }
    if (ordinal > registry->count)
        return NULL;
    Type *type = registry->types[ordinal - 1];
    return type != NULL && type->identity == id ? type : NULL;
}

bool
type_registry_bind_identity(const TypeRegistry *registry,
                            PgyTypeIdentity minted, PgyTypeIdentity *out)
{
    if (out == NULL)
        return false;
    *out = 0;
    if (registry == NULL || registry->generation == 0)
        return false;
    uint32_t code = (uint32_t)minted;
    PgyTypeIdentity id = minted;
    if (code & TYPE_ID_BUILTIN) {
        if ((minted >> 32) != 0) /* no rebinding an old sealed builtin */
            return false;
        id = type_identity_pack(registry->generation, code);
    }
    if (!type_registry_resolve_identity(registry, id))
        return false;
    *out = id;
    return true;
}

void
type_identity_assign_builtins(void)
{
    for (uint32_t code = 1; code <= 29; code++) {
        Type *type = type_identity_builtin(code);
        if (type != NULL)
            type->identity = TYPE_ID_BUILTIN | code;
    }
}
