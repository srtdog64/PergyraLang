#ifndef PGY_STRING_LIFETIME_H
#define PGY_STRING_LIFETIME_H

#include "region_escape_fact.h"
struct SemanticContext;

/* Indexed by stable syntax id within a single checked program. The low bits
 * name synchronous operand releases, never an obligation on a stored value.
 * The registered String readers have String operands at ordinals 0..2. */
enum {
    PGY_STRING_OPERANDS = 3,
    PGY_STRING_RELEASE_MASK = (1u << PGY_STRING_OPERANDS) - 1,
    PGY_STRING_HEAP = 1u << 3,
    PGY_STRING_VOID = 1u << 4,
    PGY_STRING_RESULT_OK = 1u << 5,
    PGY_STRING_RECORD = 1u << 6,
    PGY_STRING_SCALAR = 1u << 7,
    PGY_STRING_VALUE = 1u << 8,
    PGY_STRING_OPTION_HEAP = 1u << 9,
    PGY_STRING_COPY_INPUT = 1u << 10,
    PGY_STRING_RESULT_BUFFER = 1u << 11,
    PGY_STRING_VALUE_CONSTRUCTION = 1u << 12,
    PGY_STRING_INERT_VALUE = 1u << 13,
    PGY_STRING_MAP_COPY = 1u << 14,
    PGY_STRING_INDEPENDENT_CLONE = 1u << 15
};
/* The operator or call reads its String operand k and keeps nothing of it. */
#define PGY_STRING_READS(k) (1u << (16 + (k)))
/* The expression a function returns hands the caller an allocation nobody
 * else keeps, such as the payload of a local Option. */
#define PGY_STRING_HANDED_ON (1u << 19)
/* The release plan: this call of a declared function gives the caller a
 * text to release. What the callee does with its arguments is separate. */
#define PGY_STRING_MADE (1u << 20)
typedef struct {
    uint32_t *sites;
    size_t count;
} PgyStringLifetime;

static inline unsigned pgy_string_site(const PgyStringLifetime *facts, uint32_t id)
{
    return facts && id && id < facts->count ? facts->sites[id] : 0;
}

bool semantic_string_lifetime_collect(const struct SemanticContext *ctx,
    const PgyRegionEscapeFact *regions, size_t count, PgyStringLifetime *out);

#endif
