/* Linux GNU ld allocation-fault probe for actual registered function types.
 * Link with the actual type_system and type_system_function objects, ASan,
 * and --wrap=malloc --wrap=calloc --wrap=realloc. No fake registry.
 * Standalone proposal; not yet executed or registered in CI. */
#include <assert.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include "../../src/semantic/type_system.h"

void *__real_malloc(size_t);
void *__real_calloc(size_t, size_t);
void *__real_realloc(void *, size_t);
static size_t nth, count;
static int armed, hit;
static int allocation_fails(void)
{
    if (!armed)
        return 0;
    ++count;
    if (count == nth) {
        hit = 1;
        return 1;
    }
    return 0;
}
void *__wrap_malloc(size_t n) { return allocation_fails() ? NULL : __real_malloc(n); }
void *__wrap_calloc(size_t n, size_t z) { return allocation_fails() ? NULL : __real_calloc(n,z); }
void *__wrap_realloc(void *p, size_t n) { return allocation_fails() ? NULL : __real_realloc(p,n); }

int main(void)
{
    Type scalar = { .kind = TYPE_KIND_PRIMITIVE, .name = "Int" };
    Type *params[] = { &scalar };
    size_t tested = 0;
    /* Probe every fallible allocation in the actual constructor. The
     * registry itself is created and destroyed with fault injection off. */
    for (nth = 1; nth <= 12; ++nth) {
        TypeRegistry *registry = type_registry_begin();
        assert(registry != NULL);
        hit = 0; count = 0; armed = 1;
        Type *fn = type_create_function(params, 1, &scalar);
        armed = 0;
        if (hit) {
            assert(fn == NULL);
            ++tested;
        } else {
            assert(fn != NULL);
            assert(strcmp(fn->name,"(Int) -> Int") == 0);
            assert(type_function_param_count(fn) == 1);
            assert(type_function_param_type(fn,0) == &scalar);
            assert(type_function_return_type(fn) == &scalar);
        }
        type_registry_end(registry);
        type_registry_destroy(registry);
        if (!hit)
            break;
    }
    assert(tested >= 6 && nth <= 12);
    /* Invalid arguments are rejected before enrollment too. */
    TypeRegistry *registry = type_registry_begin();
    assert(registry != NULL);
    assert(type_create_function(params, 1, NULL) == NULL);
    assert(type_create_function(NULL, 1, &scalar) == NULL);
    type_registry_end(registry);
    type_registry_destroy(registry);
    return 0;
}
