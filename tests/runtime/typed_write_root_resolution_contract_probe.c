/* The stable IoError ordinals are ResolveFailed=0, OpenFailed=1. */
#include "runtime/pgy_runtime.h"
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv)
{
    int32_t out_error = -1;
    int32_t expected;
    if (argc != 3 || (strcmp(argv[2], "0") && strcmp(argv[2], "1")))
        return 2;
    expected = argv[2][0] - '0';
    if (pgy_try_write_file_export(argv[1], "bad", &out_error)
        || out_error != expected) {
        fprintf(stderr, "expected IoError ordinal %d, got %d\n", expected, out_error);
        return 1;
    }
    return 0;
}
