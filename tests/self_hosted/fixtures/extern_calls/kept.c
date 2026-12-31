#include <stdint.h>
#include <stdio.h>

static const char *kept[8];
static int32_t count;

void host_keep(const char *text) { kept[count++ & 7] = text; }
char *host_kept(int32_t at) { return (char *)kept[at & 7]; }
char *host_static(int32_t id) {
    static char names[8][32];
    snprintf(names[id & 7], sizeof names[0], "name%d", (int)id);
    return names[id & 7];
}
char *host_pick(char *first, char *second) { (void)second; return first; }
