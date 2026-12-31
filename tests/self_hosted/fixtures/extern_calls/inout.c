#include "pgy_runtime.h"

typedef struct { int32_t lo, hi; } HostPair;

void host_number(int64_t *value) { *value = *value + INT64_C(4294967296); }
int32_t host_count(int32_t *value, int32_t step) { int32_t old = *value; *value = old + step; return old; }
void host_flag(_Bool *value) { *value = !*value; }
void host_ratio(double *value) { *value = *value / 4; }
void host_text(const char **value) { static int turn; *value = turn++ ? "host two" : "host one"; }
void host_pair(HostPair *value) { int32_t lo = value->lo; value->lo = value->hi; value->hi = lo; }
void host_fill(PgyArray_Int *values) {
    static int32_t rows[3] = { 5, 6, 7 };
    values->data = rows;
    values->length = 3;
    values->capacity = 3;
}
