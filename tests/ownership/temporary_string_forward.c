/* A forwarding arm is not a last use. This caller owns the allocation
 * and still owns the buffer on the borrowed return path. */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

extern char *FORWARD(char *, int32_t);
extern char *FORWARD_SCALAR(int32_t);

static char *saved;

void SaveScalar(char *value)
{
    saved = value;
}

void CheckForward(void)
{
    if (!saved || strcmp(saved, "B") != 0) abort();
    free(saved);
    saved = NULL;
    char source[] = "abc";
    char *fresh = FORWARD(source, 4);
    if (strcmp(fresh, "aXc") != 0) abort();
    free(fresh);
    char *scalar = FORWARD_SCALAR(65);
    if (strcmp(scalar, "A") != 0) abort();
    free(scalar);
    if (strcmp(FORWARD_SCALAR(0), "") != 0) abort();
    if (strcmp(FORWARD(source, 1), "abc") != 0) abort();
}

void CheckRow(void)
{
    if (!saved || strcmp(saved, "aXc") != 0) abort();
    free(saved);
    saved = NULL;
}
