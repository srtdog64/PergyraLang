#ifndef PGY_RUNTIME_LIB_SET_RAW_EXPORTS_H
#define PGY_RUNTIME_LIB_SET_RAW_EXPORTS_H

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

bool
pgy_set_has_raw_export(void *set_ptr, void *elem_ptr, int64_t elem_size)
{
    PgySetRaw *set = (PgySetRaw *)set_ptr;
    if (set == NULL) {
        pgy_runtime_panic_invalid_collection("set_has", "null set");
        return false;
    }
    if (elem_ptr == NULL) {
        pgy_runtime_panic_invalid_collection("set_has", "null element");
        return false;
    }
    if (elem_size <= 0) {
        pgy_runtime_panic_invalid_collection("set_has", "non-positive element size");
        return false;
    }
    if (!pgy_set_raw_is_initialized(set)) {
        pgy_runtime_panic_invalid_collection("set_has", "set is not initialized");
        return false;
    }
    if (set->count == 0)
        return false;
    uint32_t h = pgy_set_raw_hash(elem_ptr, elem_size) % (uint32_t)set->capacity;
    size_t p = 0;
    while (set->occupied[h] && p < set->capacity) {
        if (set->occupied[h] == PGY_SET_RAW_LIVE
            && pgy_set_raw_elem_eq(SET_RAW_ELEM(set, h, elem_size), elem_ptr, elem_size))
            return true;
        h = (h + 1) % (uint32_t)set->capacity; p++;
    }
    return false;
}

bool
pgy_set_has_string_raw_export(void *set_ptr, const char *value)
{
    PgySetRaw *set = (PgySetRaw *)set_ptr;
    const char *probe = value != NULL ? value : "";
    uint32_t h;
    size_t p = 0;

    if (set == NULL) {
        pgy_runtime_panic_invalid_collection("set_has_string", "null set");
        return false;
    }
    if (!pgy_set_raw_is_initialized(set)) {
        pgy_runtime_panic_invalid_collection("set_has_string",
            "set is not initialized");
        return false;
    }
    if (set->count == 0)
        return false;
    h = pgy_set_raw_string_hash_value(probe) % (uint32_t)set->capacity;
    while (set->occupied[h] && p < set->capacity) {
        if (set->occupied[h] == PGY_SET_RAW_LIVE
            && pgy_set_raw_string_slot_eq(
                SET_RAW_ELEM(set, h, sizeof(char *)), probe)) {
            return true;
        }
        h = (h + 1) % (uint32_t)set->capacity;
        p++;
    }
    return false;
}

void
pgy_set_remove_raw_export(void *set_ptr, void *elem_ptr, int64_t elem_size)
{
    PgySetRaw *set = (PgySetRaw *)set_ptr;
    if (set == NULL) {
        pgy_runtime_panic_invalid_collection("set_remove", "null set");
        return;
    }
    if (elem_ptr == NULL) {
        pgy_runtime_panic_invalid_collection("set_remove", "null element");
        return;
    }
    if (elem_size <= 0) {
        pgy_runtime_panic_invalid_collection("set_remove", "non-positive element size");
        return;
    }
    if (!pgy_set_raw_is_initialized(set)) {
        pgy_runtime_panic_invalid_collection("set_remove", "set is not initialized");
        return;
    }
    if (set->count == 0)
        return;
    uint32_t h = pgy_set_raw_hash(elem_ptr, elem_size) % (uint32_t)set->capacity;
    size_t p = 0;
    while (set->occupied[h] && p < set->capacity) {
        if (set->occupied[h] == PGY_SET_RAW_LIVE
            && pgy_set_raw_elem_eq(SET_RAW_ELEM(set, h, elem_size), elem_ptr, elem_size)) {
            memset(SET_RAW_ELEM(set, h, elem_size), 0, (size_t)elem_size);
            set->occupied[h] = PGY_SET_RAW_DELETED;
            set->count--;
            return;
        }
        h = (h + 1) % (uint32_t)set->capacity; p++;
    }
}

void
pgy_set_remove_string_raw_export(void *set_ptr, const char *value)
{
    PgySetRaw *set = (PgySetRaw *)set_ptr;
    const char *probe = value != NULL ? value : "";
    int64_t elem_size = (int64_t)sizeof(char *);
    uint32_t h;
    size_t p = 0;

    if (set == NULL) {
        pgy_runtime_panic_invalid_collection("set_remove_string", "null set");
        return;
    }
    if (!pgy_set_raw_is_initialized(set)) {
        pgy_runtime_panic_invalid_collection("set_remove_string", "set is not initialized");
        return;
    }
    if (set->count == 0)
        return;
    h = pgy_set_raw_string_hash_value(probe) % (uint32_t)set->capacity;
    while (set->occupied[h] && p < set->capacity) {
        if (set->occupied[h] == PGY_SET_RAW_LIVE
            && pgy_set_raw_string_slot_eq(
                SET_RAW_ELEM(set, h, elem_size), probe)) {
            char **owned = (char **)SET_RAW_ELEM(set, h, elem_size);
            free(*owned);
            memset(owned, 0, (size_t)elem_size);
            set->occupied[h] = PGY_SET_RAW_DELETED;
            set->count--;
            return;
        }
        h = (h + 1) % (uint32_t)set->capacity; p++;
    }
}

int32_t
pgy_set_size_raw_export(void *set_ptr)
{
    PgySetRaw *set = (PgySetRaw *)set_ptr;
    if (set == NULL) {
        pgy_runtime_panic_invalid_collection("set_size", "null set");
        return 0;
    }
    if (!pgy_set_raw_is_initialized(set)) {
        pgy_runtime_panic_invalid_collection("set_size", "set is not initialized");
        return 0;
    }
    return (int32_t)set->count;
}

/* Releases the slots of a Set the compiler retires and leaves it empty. */
void
pgy_set_drop_raw_export(void *set_ptr)
{
    PgySetRaw *set = (PgySetRaw *)set_ptr;
    if (set == NULL)
        PGY_RUNTIME_PANIC(PGY_RUNTIME_PANIC_CLASS_INTERNAL_INVARIANT, "set drop on null set");
    free(set->data);
    free(set->occupied);
    set->data = NULL;
    set->occupied = NULL;
    set->count = 0;
    set->capacity = 0;
}

/* A String Set owns its live keys; removed slots are already freed. */
void
pgy_set_drop_string_raw_export(void *set_ptr)
{
    PgySetRaw *set = (PgySetRaw *)set_ptr;
    if (set == NULL)
        PGY_RUNTIME_PANIC(PGY_RUNTIME_PANIC_CLASS_INTERNAL_INVARIANT, "set drop on null set");
    for (size_t h = 0; set->data != NULL && set->occupied != NULL && h < set->capacity; h++) {
        if (set->occupied[h] == PGY_SET_RAW_LIVE)
            free(((char **)set->data)[h]);
    }
    pgy_set_drop_raw_export(set_ptr);
}

#endif /* PGY_RUNTIME_LIB_SET_RAW_EXPORTS_H */
