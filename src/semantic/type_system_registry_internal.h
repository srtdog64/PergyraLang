#ifndef PGY_TYPE_SYSTEM_REGISTRY_INTERNAL_H
#define PGY_TYPE_SYSTEM_REGISTRY_INTERNAL_H

#include "type_system.h"

typedef struct TypeRegistry
{
    Type  **types;
    size_t  count;
    size_t  capacity;
    uint32_t generation;
} TypeRegistry;

#define TYPE_ID_BUILTIN UINT32_C(0x80000000)
#define TYPE_ID_ORDINAL_MAX UINT32_C(0x7fffffff)
static inline PgyTypeIdentity type_identity_pack(uint32_t generation, uint32_t code)
{
    return ((uint64_t) generation << 32) | code;
}

void type_identity_assign_builtins(void);

#endif
