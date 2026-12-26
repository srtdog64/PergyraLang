/* A forwarding arm is not a last use. This caller owns the allocation
 * and still owns the buffer on the borrowed return path. */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

extern char *FORWARD(char *, int32_t);

void CheckForward(void)
{
    char source[] = "abc";
    char *fresh = FORWARD(source, 4);
    if (strcmp(fresh, "aXc") != 0) abort();
    free(fresh);
    if (strcmp(FORWARD(source, 1), "abc") != 0) abort();
}
