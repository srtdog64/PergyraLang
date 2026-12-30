#ifndef PGY_RUNTIME_BUILTIN_ARRAY_TYPES_H
#define PGY_RUNTIME_BUILTIN_ARRAY_TYPES_H

/* Canonical built-in Array/Slice storage suffixes and C element spellings.
 * Runtime instantiation and native C forward-declaration admission consume
 * the same inventory; other constructed types need their own layout. */
#define PGY_RUNTIME_BUILTIN_ARRAY_TYPES(X) \
    X(Int,    int32_t) \
    X(Long,   int64_t) \
    X(Float,  float) \
    X(Double, double) \
    X(Bool,   bool) \
    X(String, char*)

#endif
