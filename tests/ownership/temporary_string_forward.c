/* A forwarding arm is not a last use. A function that makes one of its
 * texts hands over a text of its own on every path, so this caller frees
 * every result and keeps the buffer it passed. */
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
    scalar = FORWARD_SCALAR(0);
    if (strcmp(scalar, "") != 0) abort();
    free(scalar);
    char *copy = FORWARD(source, 1);
    if (copy == source || strcmp(copy, "abc") != 0) abort();
    free(copy);
}

void CheckRow(void)
{
    if (!saved || strcmp(saved, "aXc") != 0) abort();
    free(saved);
    saved = NULL;
}
