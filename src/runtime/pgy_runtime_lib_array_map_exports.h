/* =================================================================
 * Array operations - extern wrappers for LLVM linker
 * ================================================================= */

#define PGY_ARRAY_EXPORT_COPY_VALUE_Int(value)    (value)
#define PGY_ARRAY_EXPORT_COPY_VALUE_Long(value)   (value)
#define PGY_ARRAY_EXPORT_COPY_VALUE_Float(value)  (value)
#define PGY_ARRAY_EXPORT_COPY_VALUE_Double(value) (value)
#define PGY_ARRAY_EXPORT_COPY_VALUE_Bool(value)   (value)
#define PGY_ARRAY_EXPORT_COPY_VALUE_String(value) \
    ({ const char *pgy_copy_source = (value); \
       char *pgy_copy = pgy_runtime_strdup_export(pgy_copy_source != NULL ? pgy_copy_source : ""); \
       if (pgy_copy == NULL) \
           PGY_RUNTIME_PANIC(PGY_RUNTIME_PANIC_CLASS_OOM, PGY_RUNTIME_PANIC_REASON_ALLOCATION_FAILED); \
       pgy_copy; })

void pgy_array_drop_storage_raw_export(void *storage, size_t element_size);

#define PGY_DEFINE_ARRAY_EXPORTS(Suffix, CType)                                  \
typedef struct {                                                                 \
    CType  *data;                                                                \
    size_t  length;                                                              \
    size_t  capacity;                                                            \
    void   *allocator;                                                           \
} PgyArray_##Suffix;                                                             \
                                                                                 \
typedef struct {                                                                 \
    CType  *data;                                                                \
    size_t  length;                                                              \
} PgySlice_##Suffix;                                                             \
                                                                                 \
void pgy_array_push_##Suffix(PgyArray_##Suffix *arr, CType value);                \
void pgy_array_drop_##Suffix(PgyArray_##Suffix *arr)                             \
{ pgy_array_drop_storage_raw_export(arr, sizeof(CType)); }                       \
                                                                                 \
PgyArray_##Suffix pgy_array_new_##Suffix(size_t capacity)                        \
{                                                                                \
    PgyArray_##Suffix arr;                                                       \
    arr.length = 0;                                                              \
    arr.capacity = capacity;                                                     \
    arr.allocator = NULL;                                                        \
    if (capacity > 0 && capacity > SIZE_MAX / sizeof(CType)) {                   \
        PGY_RUNTIME_PANIC(PGY_RUNTIME_PANIC_CLASS_OOM,                           \
                          PGY_RUNTIME_PANIC_REASON_ALLOCATION_FAILED);           \
    }                                                                            \
    arr.data = capacity > 0                                                      \
        ? (CType *)malloc(sizeof(CType) * capacity)                              \
        : NULL;                                                                  \
    if (arr.data == NULL && capacity > 0) {                                       \
        PGY_RUNTIME_PANIC(PGY_RUNTIME_PANIC_CLASS_OOM,                           \
                          PGY_RUNTIME_PANIC_REASON_ALLOCATION_FAILED);           \
    }                                                                            \
    return arr;                                                                  \
}                                                                                \
                                                                                 \
PgyArray_##Suffix pgy_array_clone_##Suffix(PgyArray_##Suffix *arr)               \
{                                                                                \
    PgyArray_##Suffix out;                                                       \
    if (arr == NULL) {                                                           \
        PGY_RUNTIME_PANIC(PGY_RUNTIME_PANIC_CLASS_INTERNAL_INVARIANT,            \
                          "array clone on null array");                         \
    }                                                                            \
    if (arr->length > arr->capacity || (arr->capacity > 0 && arr->data == NULL)) { \
        PGY_RUNTIME_PANIC(PGY_RUNTIME_PANIC_CLASS_INTERNAL_INVARIANT,            \
                          "array clone on invalid array descriptor");            \
    }                                                                            \
    out = pgy_array_new_##Suffix(arr->length);                                   \
    for (size_t i = 0; i < arr->length; i++)                                    \
        pgy_array_push_##Suffix(&out,                                            \
            PGY_ARRAY_EXPORT_COPY_VALUE_##Suffix(arr->data[i]));                 \
    return out;                                                                  \
}                                                                                \
                                                                                 \
void pgy_array_push_##Suffix(PgyArray_##Suffix *arr, CType value)                \
{                                                                                \
    if (arr == NULL)                                                             \
        return;                                                                  \
    if (arr->length == arr->capacity) {                                          \
        size_t next = arr->capacity == 0 ? 4 : arr->capacity * 2;                \
        if (next < arr->capacity || next > SIZE_MAX / sizeof(CType)) {           \
            PGY_RUNTIME_PANIC(PGY_RUNTIME_PANIC_CLASS_OOM,                       \
                              PGY_RUNTIME_PANIC_REASON_ALLOCATION_FAILED);       \
        }                                                                        \
        CType *next_data = arr->data == NULL                                     \
            ? (CType *)malloc(sizeof(CType) * next)                              \
            : (CType *)realloc(arr->data, sizeof(CType) * next);                 \
        if (next_data == NULL) {                                                 \
            PGY_RUNTIME_PANIC(PGY_RUNTIME_PANIC_CLASS_OOM,                       \
                              PGY_RUNTIME_PANIC_REASON_ALLOCATION_FAILED);       \
        }                                                                        \
        arr->data = next_data;                                                   \
        arr->capacity = next;                                                    \
    }                                                                            \
    arr->data[arr->length++] = value;                                            \
}                                                                                \
                                                                                 \
CType pgy_array_get_##Suffix(PgyArray_##Suffix *arr, size_t index)               \
{                                                                                \
    if (arr == NULL) {                                                           \
        pgy_runtime_panic_internal_invariant_export(                            \
            "array get on null array");                                        \
    }                                                                            \
    if (index >= arr->length) {                                                  \
        pgy_runtime_panic_out_of_bounds_export(                                 \
            PGY_RUNTIME_PANIC_REASON_ARRAY_INDEX_OUT_OF_BOUNDS);                 \
    }                                                                            \
    if (arr->data == NULL) {                                                     \
        pgy_runtime_panic_internal_invariant_export(                            \
            "array get on array without backing storage");                     \
    }                                                                            \
    return arr->data[index];                                                     \
}                                                                                \
                                                                                 \
void pgy_array_set_##Suffix(PgyArray_##Suffix *arr, size_t index, CType value)   \
{                                                                                \
    if (arr == NULL) {                                                           \
        pgy_runtime_panic_internal_invariant_export(                            \
            "array set on null array");                                        \
    }                                                                            \
    if (index >= arr->length) {                                                  \
        pgy_runtime_panic_out_of_bounds_export(                                 \
            PGY_RUNTIME_PANIC_REASON_ARRAY_INDEX_OUT_OF_BOUNDS);                 \
    }                                                                            \
    if (arr->data == NULL) {                                                     \
        pgy_runtime_panic_internal_invariant_export(                            \
            "array set on array without backing storage");                     \
    }                                                                            \
    arr->data[index] = value;                                                    \
}                                                                                \
                                                                                 \
void pgy_array_pop_##Suffix(PgyArray_##Suffix *arr)                              \
{                                                                                \
    if (arr == NULL)                                                             \
        return;                                                                  \
    if (arr->length > 0)                                                         \
        arr->length--;                                                           \
}                                                                                \
                                                                                 \
CType pgy_slice_get_##Suffix(PgySlice_##Suffix *slice, size_t index)             \
{                                                                                \
    if (slice == NULL) {                                                         \
        pgy_runtime_panic_internal_invariant_export(                            \
            "slice get on null slice");                                        \
    }                                                                            \
    if (index >= slice->length) {                                                \
        pgy_runtime_panic_out_of_bounds_export(                                 \
            PGY_RUNTIME_PANIC_REASON_SLICE_OUT_OF_BOUNDS);                       \
    }                                                                            \
    if (slice->data == NULL) {                                                   \
        pgy_runtime_panic_internal_invariant_export(                            \
            "slice get on slice without backing storage");                     \
    }                                                                            \
    return slice->data[index];                                                   \
}                                                                                \
                                                                                 \
void pgy_slice_set_##Suffix(PgySlice_##Suffix *slice, size_t index, CType value) \
{                                                                                \
    if (slice == NULL) {                                                         \
        pgy_runtime_panic_internal_invariant_export(                            \
            "slice set on null slice");                                        \
    }                                                                            \
    if (index >= slice->length) {                                                \
        pgy_runtime_panic_out_of_bounds_export(                                 \
            PGY_RUNTIME_PANIC_REASON_SLICE_OUT_OF_BOUNDS);                       \
    }                                                                            \
    if (slice->data == NULL) {                                                   \
        pgy_runtime_panic_internal_invariant_export(                            \
            "slice set on slice without backing storage");                     \
    }                                                                            \
    slice->data[index] = value;                                                  \
}                                                                                \
                                                                                 \
PgySlice_##Suffix pgy_array_slice_##Suffix(PgyArray_##Suffix *arr,               \
                                           size_t start, size_t len)             \
{                                                                                \
    PgySlice_##Suffix slice;                                                     \
    slice.data = NULL;                                                           \
    slice.length = 0;                                                            \
    if (arr == NULL) {                                                           \
        PGY_RUNTIME_PANIC(PGY_RUNTIME_PANIC_CLASS_INTERNAL_INVARIANT,            \
                          "array slice on null array");                          \
    }                                                                            \
    if (start > arr->length || len > arr->length - start) {                      \
        PGY_RUNTIME_PANIC(PGY_RUNTIME_PANIC_CLASS_OUT_OF_BOUNDS,                 \
                          PGY_RUNTIME_PANIC_REASON_SLICE_OUT_OF_BOUNDS);         \
    }                                                                            \
    if (len == 0)                                                                \
        return slice;                                                            \
    if (arr->data == NULL) {                                                     \
        PGY_RUNTIME_PANIC(PGY_RUNTIME_PANIC_CLASS_INTERNAL_INVARIANT,            \
                          "array slice on null backing storage");                \
    }                                                                            \
    slice.data = arr->data + start;                                              \
    slice.length = len;                                                          \
    return slice;                                                                \
}                                                                                \
                                                                                 \
PgyArray_##Suffix pgy_slice_copy_##Suffix(PgySlice_##Suffix *slice)              \
{                                                                                \
    PgyArray_##Suffix out;                                                       \
    if (slice == NULL) {                                                         \
        PGY_RUNTIME_PANIC(PGY_RUNTIME_PANIC_CLASS_INTERNAL_INVARIANT,            \
                          "slice copy on null slice");                           \
    }                                                                            \
    if (slice->length > 0 && slice->data == NULL) {                              \
        PGY_RUNTIME_PANIC(PGY_RUNTIME_PANIC_CLASS_INTERNAL_INVARIANT,            \
                          "slice copy on slice without backing storage");        \
    }                                                                            \
    out = pgy_array_new_##Suffix(slice->length);                                 \
    for (size_t i = 0; i < slice->length; i++)                                   \
        pgy_array_push_##Suffix(&out,                                            \
            PGY_ARRAY_EXPORT_COPY_VALUE_##Suffix(slice->data[i]));               \
    return out;                                                                  \
}

PGY_DEFINE_ARRAY_EXPORTS(Int, int32_t)
PGY_DEFINE_ARRAY_EXPORTS(Long, int64_t)
PGY_DEFINE_ARRAY_EXPORTS(Float, float)
PGY_DEFINE_ARRAY_EXPORTS(Double, double)
PGY_DEFINE_ARRAY_EXPORTS(Bool, bool)
PGY_DEFINE_ARRAY_EXPORTS(String, char *)

#include "pgy_runtime_string_array_payloads.h"

void pgy_string_array_push_attached_export(PgyArray_String *array, const char *element)
{
    pgy_array_push_String(array, pgy_string_array_record_copy(&array->allocator, element));
}

void pgy_string_array_retire_element_export(const PgyArray_String *array, const char *element)
{
    pgy_string_array_retire_element(array->allocator, element);
}

void pgy_string_array_drop_attached_export(PgyArray_String *array, int retire_inherited)
{
    if (array == NULL)
        return;
    pgy_string_array_retire_payloads(&array->allocator, (const char *const *)array->data,
                                     array->length, retire_inherited != 0);
    pgy_array_drop_String(array);
}

/* Explicit owner pair for compiler semantic scratch arrays. Unlike the
 * ordinary exported Array<String> push, this path duplicates its input so
 * the matching drop owns every element it releases. */
void pgy_array_push_owned_String(PgyArray_String *arr, char *value)
{
    char *owned = pgy_runtime_strdup_export(value != NULL ? value : "");
    if (owned == NULL)
        PGY_RUNTIME_PANIC(PGY_RUNTIME_PANIC_CLASS_OOM,
                          PGY_RUNTIME_PANIC_REASON_ALLOCATION_FAILED);
    pgy_array_push_String(arr, owned);
}

void pgy_array_set_owned_String(PgyArray_String *arr, size_t index, char *value)
{
    char *owned;

    if (arr == NULL) {
        PGY_RUNTIME_PANIC(PGY_RUNTIME_PANIC_CLASS_INTERNAL_INVARIANT,
                          "owned string array set on null array");
    }
    if (index >= arr->length) {
        PGY_RUNTIME_PANIC(PGY_RUNTIME_PANIC_CLASS_OUT_OF_BOUNDS,
                          PGY_RUNTIME_PANIC_REASON_ARRAY_INDEX_OUT_OF_BOUNDS);
    }
    if (arr->data == NULL) {
        PGY_RUNTIME_PANIC(PGY_RUNTIME_PANIC_CLASS_INTERNAL_INVARIANT,
                          "owned string array set without backing storage");
    }
    owned = pgy_runtime_strdup_export(value != NULL ? value : "");
    if (owned == NULL) {
        PGY_RUNTIME_PANIC(PGY_RUNTIME_PANIC_CLASS_OOM,
                          PGY_RUNTIME_PANIC_REASON_ALLOCATION_FAILED);
    }
    free(arr->data[index]);
    arr->data[index] = owned;
}

void pgy_array_pop_owned_String(PgyArray_String *arr)
{
    size_t index;

    if (arr == NULL || arr->length == 0)
        return;
    index = arr->length - 1;
    free(arr->data[index]);
    arr->data[index] = NULL;
    arr->length = index;
}

void pgy_array_drop_owned_String(PgyArray_String *arr)
{
    if (arr == NULL)
        return;
    for (size_t i = 0; i < arr->length; i++) {
        free(arr->data[i]);
        arr->data[i] = NULL;
    }
    free(arr->data);
    arr->data = NULL;
    arr->length = 0;
    arr->capacity = 0;
}

/* ArraySort extern symbols for the LLVM linker. The C backend emits a
 * self-contained translation unit and uses the static-inline kernels in
 * pgy_runtime_array_sort_inline.h; the LLVM backend links these standalone
 * definitions instead, mirroring how pgy_array_new/pgy_array_push export. */
static int pgy_array_sort_export_cmp_Int(const void *a, const void *b)
{ int32_t x = *(const int32_t *)a, y = *(const int32_t *)b;
  return (x > y) - (x < y); }
static int pgy_array_sort_export_cmp_Long(const void *a, const void *b)
{ int64_t x = *(const int64_t *)a, y = *(const int64_t *)b;
  return (x > y) - (x < y); }
static int pgy_array_sort_export_cmp_Float(const void *a, const void *b)
{ float x = *(const float *)a, y = *(const float *)b;
  return (x > y) - (x < y); }
static int pgy_array_sort_export_cmp_Double(const void *a, const void *b)
{ double x = *(const double *)a, y = *(const double *)b;
  return (x > y) - (x < y); }
static int pgy_array_sort_export_cmp_String(const void *a, const void *b)
{ return strcmp(*(const char *const *)a, *(const char *const *)b); }
static int pgy_array_sort_export_cmp_Bool(const void *a, const void *b)
{ return (int)(*(const bool *)a) - (int)(*(const bool *)b); }

void pgy_array_sort_Int(int32_t *arr, size_t n)
{ if (n > 1) qsort(arr, n, sizeof(int32_t), pgy_array_sort_export_cmp_Int); }
void pgy_array_sort_Long(int64_t *arr, size_t n)
{ if (n > 1) qsort(arr, n, sizeof(int64_t), pgy_array_sort_export_cmp_Long); }
void pgy_array_sort_Float(float *arr, size_t n)
{ if (n > 1) qsort(arr, n, sizeof(float), pgy_array_sort_export_cmp_Float); }
void pgy_array_sort_Double(double *arr, size_t n)
{ if (n > 1) qsort(arr, n, sizeof(double), pgy_array_sort_export_cmp_Double); }
void pgy_array_sort_String(char **arr, size_t n)
{ if (n > 1) qsort(arr, n, sizeof(char *), pgy_array_sort_export_cmp_String); }
void pgy_array_sort_Bool(bool *arr, size_t n)
{ if (n > 1) qsort(arr, n, sizeof(bool), pgy_array_sort_export_cmp_Bool); }

/* Reverse, like sort, mutates element storage without replacing the descriptor. */
#define PGY_DEFINE_ARRAY_REVERSE_EXPORT(type, suffix) \
    void pgy_array_reverse_##suffix(type *data, size_t count) { \
        for (size_t i = 0; i < count / 2; ++i) { \
            type value = data[i]; \
            data[i] = data[count - 1 - i]; \
            data[count - 1 - i] = value; \
        } \
    }
PGY_DEFINE_ARRAY_REVERSE_EXPORT(int32_t, Int)
PGY_DEFINE_ARRAY_REVERSE_EXPORT(int64_t, Long)
PGY_DEFINE_ARRAY_REVERSE_EXPORT(float, Float)
PGY_DEFINE_ARRAY_REVERSE_EXPORT(double, Double)
PGY_DEFINE_ARRAY_REVERSE_EXPORT(char *, String)
PGY_DEFINE_ARRAY_REVERSE_EXPORT(bool, Bool)
#undef PGY_DEFINE_ARRAY_REVERSE_EXPORT

void
pgy_map_keys_raw_export(void *map_ptr, void *out_array_ptr)
{
    PgyHashMapRaw *map = (PgyHashMapRaw *)map_ptr;
    PgyArray_String *out = (PgyArray_String *)out_array_ptr;

    if (out == NULL) {
        pgy_runtime_panic_invalid_collection("map_keys", "null output");
        return;
    }

    if (map == NULL) {
        *out = (PgyArray_String){0};
        pgy_runtime_panic_invalid_collection("map_keys", "null map");
        return;
    }
    if (!pgy_map_raw_is_initialized(map))
        PGY_RUNTIME_PANIC(PGY_RUNTIME_PANIC_CLASS_INTERNAL_INVARIANT,
                          "map keys on invalid map");
    pgy_map_raw_require_storage_kind(map, PGY_HASHMAP_KEY_STORAGE_STRING);
    *out = pgy_array_new_String(map->count);
    if (map->count == 0 || map->keys == NULL || map->occupied == NULL)
        return;

    for (size_t i = 0; i < map->capacity; i++) {
        char *dup_key;

        if (map->occupied[i] != PGY_MAP_RAW_LIVE
            || PGY_MAP_RAW_STRING_KEYS(map)[i] == NULL)
            continue;
        dup_key = pgy_runtime_strdup_export(PGY_MAP_RAW_STRING_KEYS(map)[i]);
        if (dup_key == NULL) {
            PGY_RUNTIME_PANIC(PGY_RUNTIME_PANIC_CLASS_OOM,
                              PGY_RUNTIME_PANIC_REASON_ALLOCATION_FAILED);
        }
        pgy_array_push_String(out, dup_key);
    }
    pgy_array_sort_String(out->data, out->length);
}

void
pgy_map_keys_raw_i32_export(void *map_ptr, void *out_array_ptr)
{
    PgyHashMapRaw *map = (PgyHashMapRaw *)map_ptr;
    PgyArray_Int *out = (PgyArray_Int *)out_array_ptr;

    if (out == NULL) {
        pgy_runtime_panic_invalid_collection("map_keys_i32", "null output");
        return;
    }

    *out = pgy_array_new_Int(map != NULL ? map->count : 0);
    if (map == NULL) {
        pgy_runtime_panic_invalid_collection("map_keys_i32", "null map");
        return;
    }
    pgy_map_raw_require_storage_kind(map, PGY_HASHMAP_KEY_STORAGE_I32);
    if (map->count == 0 || map->keys == NULL || map->occupied == NULL)
        return;

    for (size_t i = 0; i < map->capacity; i++) {
        if (map->occupied[i] != PGY_MAP_RAW_LIVE)
            continue;
        pgy_array_push_Int(out, PGY_MAP_RAW_I32_KEYS(map)[i]);
    }
    pgy_array_sort_Int(out->data, out->length);
}

void
pgy_map_keys_raw_i64_export(void *map_ptr, void *out_array_ptr)
{
    PgyHashMapRaw *map = (PgyHashMapRaw *)map_ptr;
    PgyArray_Long *out = (PgyArray_Long *)out_array_ptr;

    if (out == NULL) {
        pgy_runtime_panic_invalid_collection("map_keys_i64", "null output");
        return;
    }

    *out = pgy_array_new_Long(map != NULL ? map->count : 0);
    if (map == NULL) {
        pgy_runtime_panic_invalid_collection("map_keys_i64", "null map");
        return;
    }
    pgy_map_raw_require_storage_kind(map, PGY_HASHMAP_KEY_STORAGE_I64);
    if (map->count == 0 || map->keys == NULL || map->occupied == NULL)
        return;

    for (size_t i = 0; i < map->capacity; i++) {
        if (map->occupied[i] != PGY_MAP_RAW_LIVE)
            continue;
        pgy_array_push_Long(out, PGY_MAP_RAW_I64_KEYS(map)[i]);
    }
    pgy_array_sort_Long(out->data, out->length);
}

void
pgy_map_keys_raw_bool_export(void *map_ptr, void *out_array_ptr)
{
    PgyHashMapRaw *map = (PgyHashMapRaw *)map_ptr;
    PgyArray_Bool *out = (PgyArray_Bool *)out_array_ptr;

    if (out == NULL) {
        pgy_runtime_panic_invalid_collection("map_keys_bool", "null output");
        return;
    }

    if (map == NULL) {
        *out = (PgyArray_Bool){0};
        pgy_runtime_panic_invalid_collection("map_keys_bool", "null map");
        return;
    }
    pgy_map_raw_require_storage_kind(map, PGY_HASHMAP_KEY_STORAGE_BOOL);
    *out = pgy_array_new_Bool(map->count);
    if (map->count == 0 || map->keys == NULL || map->occupied == NULL)
        return;

    for (size_t i = 0; i < map->capacity; i++) {
        if (map->occupied[i] != PGY_MAP_RAW_LIVE)
            continue;
        pgy_array_push_Bool(out, PGY_MAP_RAW_BOOL_KEYS(map)[i]);
    }
    pgy_array_sort_Bool(out->data, out->length);
}
