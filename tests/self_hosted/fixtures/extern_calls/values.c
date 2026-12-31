#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static int64_t steps;

int32_t host_negate(int32_t value) { return -value; }
double host_wide(int32_t a, int64_t b, float c, double d) { return (double)a + (double)b + c + d; }
_Bool host_flip(_Bool flag) { return !flag; }
int32_t host_length(const char *text) { return (int32_t)strlen(text); }
char *host_name(int32_t id) {
    static char name[32];
    snprintf(name, sizeof name, "name%d", (int)id);
    return name;
}
int32_t host_apply(int32_t (*body)(int32_t), int32_t value) { return body(value); }
_Bool host_test(_Bool (*body)(int32_t, _Bool), int32_t value) { return body(value, 1) == 1; }
void host_each(void (*body)(int32_t, const char *), int32_t count) {
    for (int32_t i = 0; i < count; i++) { body(-i, "each"); }
}
void host_step(void) { steps++; }
int64_t host_steps(void) { return steps; }
