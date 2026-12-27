#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "type_system.h"

Type *
type_create_tuple(Type **elements, size_t element_count)
{
    if ((element_count > 0 && elements == NULL)
        || element_count > SIZE_MAX / sizeof(Type *))
        return NULL;

    /* Name: "(T0, T1, T2)" */
    size_t name_len = 3; /* "()" + '\0' */
    for (size_t i = 0; i < element_count; i++) {
        const char *en = (elements[i] != NULL && elements[i]->name != NULL)
                            ? elements[i]->name : "?";
        size_t elem_len = strlen(en);
        if (name_len > SIZE_MAX - elem_len) {
            return NULL;
        }
        name_len += elem_len;
        if (i + 1 < element_count) {
            if (name_len > SIZE_MAX - 2) {
                return NULL;
            }
            name_len += 2; /* ", " */
        }
    }

    char *owned_name = malloc(name_len);
    if (owned_name == NULL)
        return NULL;
    {
        size_t offset = 0;
        owned_name[offset++] = '(';
        for (size_t i = 0; i < element_count; i++) {
            const char *en = (elements[i] != NULL && elements[i]->name != NULL)
                                ? elements[i]->name : "?";
            size_t elen = strlen(en);
            memcpy(owned_name + offset, en, elen);
            offset += elen;
            if (i + 1 < element_count) {
                owned_name[offset++] = ',';
                owned_name[offset++] = ' ';
            }
        }
        owned_name[offset++] = ')';
        owned_name[offset] = '\0';
    }

    Type **owned_elements = (element_count > 0)
        ? calloc(element_count, sizeof(Type *))
        : NULL;
    if (element_count > 0 && owned_elements == NULL) {
        free(owned_name);
        return NULL;
    }
    if (element_count > 0)
        memcpy(owned_elements, elements, element_count * sizeof(Type *));
    Type *t = type_alloc();
    if (t == NULL) {
        free(owned_elements);
        free(owned_name);
        return NULL;
    }
    t->kind = TYPE_KIND_TUPLE;
    t->name = owned_name;
    t->data.tuple.element_count = element_count;
    t->data.tuple.elements = owned_elements;
    return t;
}

bool
type_is_tuple(const Type *t)
{
    return t != NULL && t->kind == TYPE_KIND_TUPLE;
}

size_t
type_tuple_arity(const Type *t)
{
    if (!type_is_tuple(t))
        return 0;
    return t->data.tuple.element_count;
}

Type *
type_tuple_get_element(const Type *t, size_t index)
{
    if (!type_is_tuple(t))
        return NULL;
    if (index >= t->data.tuple.element_count)
        return NULL;
    return t->data.tuple.elements[index];
}
