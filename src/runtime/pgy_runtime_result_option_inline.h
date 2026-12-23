#include "pgy_runtime_linkage.h"
/* =================================================================
 * Result Type (Error Handling)
 * ================================================================= */

typedef enum {
    PgyResultOk,
    PgyResultErr
} PgyResultTag;

#define PGY_RESULT_DEFINE(SuffixName, CType, ErrType) \
\
typedef struct { \
    PgyResultTag tag; \
    union { \
        CType ok; \
        ErrType err; \
    }; \
} PgyResult_##SuffixName; \
\
PGY_RT_PROGRAM_DECL PgyResult_##SuffixName \
pgy_result_ok_##SuffixName(CType value) \
PGY_RT_PROGRAM_BODY({ \
    PgyResult_##SuffixName r; \
    r.tag = PgyResultOk; \
    r.ok = value; \
    return r; \
}) \
\
PGY_RT_PROGRAM_DECL PgyResult_##SuffixName \
pgy_result_err_##SuffixName(ErrType err) \
PGY_RT_PROGRAM_BODY({ \
    PgyResult_##SuffixName r; \
    r.tag = PgyResultErr; \
    r.err = err; \
    return r; \
}) \
\
PGY_RT_PROGRAM_DECL bool \
pgy_result_is_ok_##SuffixName(PgyResult_##SuffixName* r) \
PGY_RT_PROGRAM_BODY({ \
    return r->tag == PgyResultOk; \
}) \
\
PGY_RT_PROGRAM_DECL CType \
pgy_result_unwrap_##SuffixName(PgyResult_##SuffixName* r) \
PGY_RT_PROGRAM_BODY({ \
    if (r->tag != PgyResultOk) { \
        PGY_PANIC(PGY_RUNTIME_PANIC_REASON_RESULT_UNWRAP_ERR); \
    } \
    return r->ok; \
}) \
\
PGY_RT_PROGRAM_DECL ErrType \
pgy_result_unwrap_err_##SuffixName(PgyResult_##SuffixName* r) \
PGY_RT_PROGRAM_BODY({ \
    if (r->tag != PgyResultErr) { \
        PGY_PANIC(PGY_RUNTIME_PANIC_REASON_RESULT_UNWRAP_ERR_ON_OK); \
    } \
    return r->err; \
})

/* Result types for common error types */
typedef const char* PgyError;

PGY_RESULT_DEFINE(Int, int32_t, PgyError)
PGY_RESULT_DEFINE(Bool, bool, PgyError)
PGY_RESULT_DEFINE(String, char*, PgyError)

/* Convenience wrappers for Pergyra language syntax:
 *   Ok(val), Err(msg), IsOk(r), IsErr(r), Unwrap(r), UnwrapOr(r, fallback) */
#define Ok_Int(...)         pgy_result_ok_Int(__VA_ARGS__)
#define Err_Int(...)        pgy_result_err_Int(__VA_ARGS__)
#define IsOk_Int(r)         ((r).tag == PgyResultOk)
#define IsErr_Int(r)        ((r).tag == PgyResultErr)
#define Unwrap_Int(r)       pgy_result_unwrap_Int(&(PgyResult_Int[1]){ (r) }[0])
#define UnwrapErr_Int(r)      ((char*)pgy_result_unwrap_err_Int(&(PgyResult_Int[1]){ (r) }[0]))
/* A function, so the result and the fallback are each evaluated once,
 * left to right, as for any call. */
static inline int32_t UnwrapOr_Int(PgyResult_Int pgy_r, int32_t pgy_fallback)
{
    return pgy_r.tag == PgyResultOk ? pgy_r.ok : pgy_fallback;
}

#define Ok_Bool(...)        pgy_result_ok_Bool(__VA_ARGS__)
#define Err_Bool(...)       pgy_result_err_Bool(__VA_ARGS__)
#define IsOk_Bool(r)        ((r).tag == PgyResultOk)
#define IsErr_Bool(r)       ((r).tag == PgyResultErr)
#define Unwrap_Bool(r)      pgy_result_unwrap_Bool(&(PgyResult_Bool[1]){ (r) }[0])
#define UnwrapErr_Bool(r)     ((char*)pgy_result_unwrap_err_Bool(&(PgyResult_Bool[1]){ (r) }[0]))
static inline bool UnwrapOr_Bool(PgyResult_Bool pgy_r, bool pgy_fallback)
{
    return pgy_r.tag == PgyResultOk ? pgy_r.ok : pgy_fallback;
}

#define Ok_String(...)        pgy_result_ok_String(__VA_ARGS__)
#define Err_String(...)       pgy_result_err_String(__VA_ARGS__)
#define IsOk_String(r)        ((r).tag == PgyResultOk)
#define IsErr_String(r)       ((r).tag == PgyResultErr)
#define Unwrap_String(r)      pgy_result_unwrap_String(&(PgyResult_String[1]){ (r) }[0])
#define UnwrapErr_String(r)   ((char*)pgy_result_unwrap_err_String(&(PgyResult_String[1]){ (r) }[0]))
static inline char* UnwrapOr_String(PgyResult_String pgy_r, char* pgy_fallback)
{
    return pgy_r.tag == PgyResultOk ? pgy_r.ok : pgy_fallback;
}

/* Result helper macros (similar to Rust's ? operator)
 * ResultType: the concrete result struct type (e.g. PgyResult_Int)
 */
#define PGY_RESULT_TRY(ResultType, result_expr, ok_var, err_handler) \
    do { \
        ResultType pgy__try_tmp_ = (result_expr); \
        if (pgy__try_tmp_.tag != PgyResultOk) { \
            err_handler(pgy__try_tmp_.err); \
        } \
        (ok_var) = pgy__try_tmp_.ok; \
    } while (0)

/* RemoteFuture<T> -> Result<T>: wraps the raw await pointer in a
 * PgyResult. NULL result -> Err("remote operation failed"),
 * non-NULL -> Ok(value). SuffixName must match PGY_RESULT_DEFINE
 * (e.g. Int, Bool, String). RawCType is the C storage type. */
#define pgy_await_result_take(handle, SuffixName, RawCType) \
    ({ \
        void *_pgy_raw = pgy_await((handle)); \
        PgyResult_##SuffixName _pgy_r; \
        if (_pgy_raw != NULL) { \
            _pgy_r.tag = PgyResultOk; \
            _pgy_r.ok  = *(RawCType *)_pgy_raw; \
            free(_pgy_raw); \
        } else { \
            _pgy_r.tag = PgyResultErr; \
            _pgy_r.err = "remote operation failed"; \
        } \
        _pgy_r; \
    })

/* =================================================================
 * Option Type (Nullable Values)
 * ================================================================= */

#define PGY_RUNTIME_OPTION_BOOL_ENABLE_UNWRAP
#include "pgy_runtime_option_bool_inline.h"
#undef PGY_RUNTIME_OPTION_BOOL_ENABLE_UNWRAP

#define PGY_OPTION_DEFINE(SuffixName, CType) \
\
typedef struct { \
    PgyOptionTag tag; \
    CType value; \
} PgyOption_##SuffixName; \
\
PGY_RT_PROGRAM_DECL PgyOption_##SuffixName \
pgy_option_some_##SuffixName(CType value) \
PGY_RT_PROGRAM_BODY({ \
    PgyOption_##SuffixName o; \
    o.tag = PgyOptionSome; \
    o.value = value; \
    return o; \
}) \
\
PGY_RT_PROGRAM_DECL PgyOption_##SuffixName \
pgy_option_none_##SuffixName(void) \
PGY_RT_PROGRAM_BODY({ \
    PgyOption_##SuffixName o; \
    o.tag = PgyOptionNone; \
    return o; \
}) \
\
PGY_RT_PROGRAM_DECL bool \
pgy_option_is_some_##SuffixName(PgyOption_##SuffixName* o) \
PGY_RT_PROGRAM_BODY({ \
    return o->tag == PgyOptionSome; \
}) \
\
PGY_RT_PROGRAM_DECL CType \
pgy_option_unwrap_##SuffixName(PgyOption_##SuffixName* o) \
PGY_RT_PROGRAM_BODY({ \
    if (o->tag != PgyOptionSome) { \
        PGY_PANIC(PGY_RUNTIME_PANIC_REASON_OPTION_UNWRAP_NONE); \
    } \
    return o->value; \
})

PGY_OPTION_DEFINE(Int, int32_t)
PGY_OPTION_DEFINE(Float, float)
PGY_OPTION_DEFINE(Double, double)
PGY_OPTION_DEFINE(String, char*)

#define Some_Int(...)           pgy_option_some_Int(__VA_ARGS__)
#define None_Int()              pgy_option_none_Int()
#define IsSome_Int(o)           ((o).tag == PgyOptionSome)
#define IsNone_Int(o)           ((o).tag == PgyOptionNone)
#define UnwrapOption_Int(o)     pgy_option_unwrap_Int(&(PgyOption_Int[1]){ (o) }[0])

#define Some_Float(...)         pgy_option_some_Float(__VA_ARGS__)
#define None_Float()            pgy_option_none_Float()
#define IsSome_Float(o)         ((o).tag == PgyOptionSome)
#define IsNone_Float(o)         ((o).tag == PgyOptionNone)
#define UnwrapOption_Float(o)   pgy_option_unwrap_Float(&(PgyOption_Float[1]){ (o) }[0])

#define Some_Double(...)        pgy_option_some_Double(__VA_ARGS__)
#define None_Double()           pgy_option_none_Double()
#define IsSome_Double(o)        ((o).tag == PgyOptionSome)
#define IsNone_Double(o)        ((o).tag == PgyOptionNone)
#define UnwrapOption_Double(o)  pgy_option_unwrap_Double(&(PgyOption_Double[1]){ (o) }[0])

#define Some_String(...)        pgy_option_some_String(__VA_ARGS__)
#define None_String()           pgy_option_none_String()
#define IsSome_String(o)        ((o).tag == PgyOptionSome)
#define IsNone_String(o)        ((o).tag == PgyOptionNone)
#define UnwrapOption_String(o)  pgy_option_unwrap_String(&(PgyOption_String[1]){ (o) }[0])
