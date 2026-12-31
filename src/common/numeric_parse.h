#ifndef PGY_NUMERIC_PARSE_H
#define PGY_NUMERIC_PARSE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

bool pgy_parse_int_prefix(const char *text, int *out);
/* Signed decimal, requiring the parsed value to reach the terminating NUL. */
bool pgy_parse_int_exact(const char *text, int *out);
bool pgy_parse_positive_int_prefix(const char *text, int *out);
bool pgy_parse_positive_int_strict(const char *text, int *out);
bool pgy_parse_size_prefix(const char *text, size_t *out);
bool pgy_parse_size_strict(const char *text, size_t *out);
bool pgy_parse_size_strict_allow_zero(const char *text, size_t *out);
bool pgy_parse_u64_strict_allow_zero(const char *text, uint64_t *out);
/* A signed decimal whose only trailing character is `suffix` (a Long
 * literal's 'L'); false when it is out of int64_t range. */
bool pgy_parse_i64_with_suffix(const char *text, char suffix, int64_t *out);

#endif /* PGY_NUMERIC_PARSE_H */
