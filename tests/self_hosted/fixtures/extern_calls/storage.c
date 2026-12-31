#include "pgy_runtime.h"

typedef struct { int32_t lo, hi; } HostPair;
typedef struct { const char *name; PgyArray_String tags; } HostCard;

static PgyArray_Int held;
static PgyArray_String names;
static HostCard card;

int32_t host_total(PgyArray_Int values) {
    int32_t total = 0;
    for (size_t i = 0; i < (size_t)values.length; i++) { total += values.data[i]; }
    return total;
}
void host_hold(PgyArray_Int values) { held = values; }
int32_t host_held(int32_t at) { return held.data[at]; }
void host_names(PgyArray_String values) { names = values; }
const char *host_first(void) { return names.data[0]; }
void host_card(HostCard value) { card = value; }
const char *host_tag(void) { return card.tags.data[0]; }
HostPair host_swap(HostPair pair) { return (HostPair){ pair.hi, pair.lo }; }
