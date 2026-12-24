/* =================================================================
 * Channel<String> inline runtime
 *
 * String channels own messages. Send copies the payload into channel-owned
 * storage, recv transfers that owned payload, and destroy frees pending
 * messages. Keep this owner separate from the generic channel macro so
 * pointer-storage channels cannot silently apply to String.
 *
 * Destroy is quiescent-only: close/drain/join producers and consumers before
 * freeing the backing buffer and destroying mutex/condvar state.
 * ================================================================= */

#ifndef PGY_RUNTIME_CHANNEL_STRING_INLINE_H
#define PGY_RUNTIME_CHANNEL_STRING_INLINE_H

#include "pgy_runtime_channel_status.h"
#include "pgy_parallel.h"

/* PGY_CHANNEL_BLOCKED_TICK (WO-RT-5 compensation hook) is owned by
 * pgy_runtime_channel_status.h -- single home, fail-closed on preemption. */

/* Storage class for the externally-visible String channel ops (main ops here +
 * the Result adapters in pgy_runtime_channel_string_result_inline.h, included at
 * the bottom). Defaults to inline for the self-contained C output; the
 * LLVM-export twin (pgy_runtime_lib_channel_string_exports.h) defines it to
 * extern and includes this header to reuse these SAME bodies as the linked
 * runtime -- one body, two storage classes, no drift (target #4). The file-local
 * dup/free_pending/is_initialized helpers stay static (internal linkage): as
 * extern they would duplicate across the .bc and cache object and conflict. */
#ifndef PGY_CH_STR_STORAGE
#define PGY_CH_STR_STORAGE static inline
#endif

typedef struct
{
    char           **buf;
    size_t           cap;
    size_t           head;
    size_t           tail;
    size_t           count;
    bool             closed;
    pthread_mutex_t  mutex;
    pthread_cond_t   cond_not_full;
    pthread_cond_t   cond_not_empty;
} PgyChannel_String;

static inline bool
pgy_channel_string_inline_is_initialized(PgyChannel_String *ch)
{
    return ch != NULL && ch->buf != NULL && ch->cap > 0;
}

static inline char *
pgy_channel_string_inline_dup(const char *value)
{
    return pgy_runtime_strdup(value != NULL ? value : "");
}

static inline void
pgy_channel_string_inline_free_pending(PgyChannel_String *ch)
{
    if (ch == NULL || ch->buf == NULL || ch->cap == 0)
        return;
    for (size_t i = 0; i < ch->cap; i++) {
        free(ch->buf[i]);
        ch->buf[i] = NULL;
    }
    ch->head = 0;
    ch->tail = 0;
    ch->count = 0;
}

PGY_CH_STR_STORAGE void
pgy_channel_init_String(PgyChannel_String *ch, size_t capacity)
{
    if (ch == NULL) {
        pgy_runtime_warn_invalid_channel("init_String", "null channel");
        return;
    }
    /* CHANNEL_COUNT budget charge (R6) -- C path String channel (see
     * pgy_runtime_channel_inline.h for the rationale; LLVM charges the export
     * twin in pgy_runtime_lib_channel_string_exports.h). */
    if (pgy_budget_is_imposed_export())
        pgy_budget_charge_export(PGY_BUDGET_CHANNEL_COUNT, 1, "channel");
    capacity = pgy_runtime_channel_capacity_or_default("init_String", capacity);
    if (capacity > SIZE_MAX / sizeof(char *)) {
        pgy_runtime_warn_invalid_channel("init_String", "capacity overflows buffer size");
        ch->buf = NULL;
        ch->cap = 0;
        return;
    }
    ch->buf = (char **)calloc(capacity, sizeof(char *));
    if (ch->buf == NULL) {
        pgy_runtime_warn_invalid_channel("init_String", "buffer allocation failed");
        ch->cap = 0;
        return;
    }
    ch->cap = capacity;
    ch->head = 0;
    ch->tail = 0;
    ch->count = 0;
    ch->closed = false;
    if (pthread_mutex_init(&ch->mutex, NULL) != 0) {
        pgy_runtime_warn_invalid_channel("init_String", "mutex initialization failed");
        free(ch->buf);
        ch->buf = NULL;
        ch->cap = 0;
        return;
    }
    if (pthread_cond_init(&ch->cond_not_full, NULL) != 0) {
        pgy_runtime_warn_invalid_channel("init_String", "not-full condition initialization failed");
        pthread_mutex_destroy(&ch->mutex);
        free(ch->buf);
        ch->buf = NULL;
        ch->cap = 0;
        return;
    }
    if (pthread_cond_init(&ch->cond_not_empty, NULL) != 0) {
        pgy_runtime_warn_invalid_channel("init_String", "not-empty condition initialization failed");
        pthread_cond_destroy(&ch->cond_not_full);
        pthread_mutex_destroy(&ch->mutex);
        free(ch->buf);
        ch->buf = NULL;
        ch->cap = 0;
        return;
    }
}

PGY_CH_STR_STORAGE void
pgy_channel_close_String(PgyChannel_String *ch)
{
    if (!pgy_channel_string_inline_is_initialized(ch))
        return;
    pthread_mutex_lock(&ch->mutex);
    ch->closed = true;
    pthread_cond_broadcast(&ch->cond_not_full);
    pthread_cond_broadcast(&ch->cond_not_empty);
    pthread_mutex_unlock(&ch->mutex);
}

PGY_CH_STR_STORAGE void
pgy_channel_destroy_String(PgyChannel_String *ch)
{
    if (!pgy_channel_string_inline_is_initialized(ch))
        return;
    pthread_mutex_lock(&ch->mutex);
    pgy_channel_string_inline_free_pending(ch);
    pthread_mutex_unlock(&ch->mutex);
    pthread_mutex_destroy(&ch->mutex);
    pthread_cond_destroy(&ch->cond_not_full);
    pthread_cond_destroy(&ch->cond_not_empty);
    free(ch->buf);
    ch->buf = NULL;
    ch->cap = 0;
    ch->head = 0;
    ch->tail = 0;
    ch->count = 0;
    ch->closed = true;
}

PGY_CH_STR_STORAGE PgyChannel_String *
pgy_channel_new_String(int32_t capacity)
{
    PgyChannel_String *ch = (PgyChannel_String *)calloc(1, sizeof(*ch));
    if (ch == NULL)
        PGY_RUNTIME_PANIC(PGY_RUNTIME_PANIC_CLASS_OOM, PGY_RUNTIME_PANIC_REASON_ALLOCATION_FAILED);
    pgy_channel_init_String(ch, (size_t)capacity);
    return ch;
}

/* Frees the channel a constructor returned; its last owner calls it once no
 * operation is running. */
PGY_CH_STR_STORAGE void
pgy_channel_drop_String(PgyChannel_String **slot)
{
    if (slot == NULL || *slot == NULL)
        return;
    pgy_channel_destroy_String(*slot);
    free(*slot);
    *slot = NULL;
}

PGY_CH_STR_STORAGE bool
pgy_channel_send_String(PgyChannel_String *ch, char *value)
{
    pgy_channel_require_operable(ch == NULL,
        ch != NULL && !pgy_channel_string_inline_is_initialized(ch), false,
        "send_String");
    pthread_mutex_lock(&ch->mutex);
    while (ch->count >= ch->cap && !ch->closed
           && !pgy_cancel_probe_cancelled()) {
        if (pgy_async_in_coroutine()) {
            pthread_mutex_unlock(&ch->mutex);
            pgy_async_yield();
            pthread_mutex_lock(&ch->mutex);
        } else {
            /* Capacity-bounded compensation tick (WO-RT-5), twin of the
             * int-family shape in pgy_runtime_channel_inline.h. */
            pthread_mutex_unlock(&ch->mutex);
            if (!pgy_async_progress_one()) {
                PGY_CHANNEL_BLOCKED_TICK();
                pthread_mutex_lock(&ch->mutex);
                struct timespec _pgy_q =
                    pgy_timespec_after_ns(PGY_CHANNEL_CANCEL_WAIT_QUANTUM_NS);
                int _pgy_ws = pthread_cond_timedwait(&ch->cond_not_full,
                                                     &ch->mutex, &_pgy_q);
                if (_pgy_ws != 0 && _pgy_ws != ETIMEDOUT) {
                    pgy_runtime_warn_invalid_channel("send_String",
                        "not-full condition wait failed");
                    pthread_mutex_unlock(&ch->mutex);
                    return false;
                }
            } else {
                pthread_mutex_lock(&ch->mutex);
            }
        }
    }
    if (ch->count >= ch->cap && !ch->closed) {
        /* cancelled while still full: contract outcome, no warn */
        pthread_mutex_unlock(&ch->mutex);
        return false;
    }
    if (ch->closed) {
        pgy_runtime_warn_invalid_channel("send_String", "channel is closed");
        pthread_mutex_unlock(&ch->mutex);
        return false;
    }
    char *owned = pgy_channel_string_inline_dup(value);
    if (owned == NULL) {
        pgy_runtime_warn_invalid_channel("send_String", "payload duplication failed");
        pthread_mutex_unlock(&ch->mutex);
        return false;
    }
    ch->buf[ch->tail] = owned;
    ch->tail = (ch->tail + 1) % ch->cap;
    ch->count++;
    pthread_cond_signal(&ch->cond_not_empty);
    pthread_mutex_unlock(&ch->mutex);
    return true;
}

PGY_CH_STR_STORAGE bool
pgy_channel_try_send_String(PgyChannel_String *ch, char *value)
{
    pgy_channel_require_operable(ch == NULL,
        ch != NULL && !pgy_channel_string_inline_is_initialized(ch), false,
        "try_send_String");
    pthread_mutex_lock(&ch->mutex);
    if (ch->closed || ch->count >= ch->cap) {
        pgy_runtime_warn_invalid_channel("try_send_String",
            ch->closed ? "channel is closed" : "channel is full");
        pthread_mutex_unlock(&ch->mutex);
        return false;
    }
    char *owned = pgy_channel_string_inline_dup(value);
    if (owned == NULL) {
        pgy_runtime_warn_invalid_channel("try_send_String", "payload duplication failed");
        pthread_mutex_unlock(&ch->mutex);
        return false;
    }
    ch->buf[ch->tail] = owned;
    ch->tail = (ch->tail + 1) % ch->cap;
    ch->count++;
    pthread_cond_signal(&ch->cond_not_empty);
    pthread_mutex_unlock(&ch->mutex);
    return true;
}

PGY_CH_STR_STORAGE PgyOption_Bool
pgy_channel_try_send_status_String(PgyChannel_String *ch, char *value)
{
    if (!pgy_channel_string_inline_is_initialized(ch))
        return Some_Bool(false);
    pthread_mutex_lock(&ch->mutex);
    if (ch->closed) {
        pthread_mutex_unlock(&ch->mutex);
        return Some_Bool(false);
    }
    if (ch->count >= ch->cap) {
        pthread_mutex_unlock(&ch->mutex);
        return None_Bool();
    }
    char *owned = pgy_channel_string_inline_dup(value);
    if (owned == NULL) {
        pthread_mutex_unlock(&ch->mutex);
        return Some_Bool(false);
    }
    ch->buf[ch->tail] = owned;
    ch->tail = (ch->tail + 1) % ch->cap;
    ch->count++;
    pthread_cond_signal(&ch->cond_not_empty);
    pthread_mutex_unlock(&ch->mutex);
    return Some_Bool(true);
}

PGY_CH_STR_STORAGE bool
pgy_channel_send_timeout_String(PgyChannel_String *ch,
                                char *value, uint64_t timeout_ns)
{
    pgy_channel_require_operable(ch == NULL,
        ch != NULL && !pgy_channel_string_inline_is_initialized(ch), false,
        "send_timeout_String");
    struct timespec deadline = pgy_timespec_after_ns(timeout_ns);
    pthread_mutex_lock(&ch->mutex);
    while (ch->count >= ch->cap && !ch->closed) {
        int wait_status =
            pthread_cond_timedwait(&ch->cond_not_full, &ch->mutex, &deadline);
        if (wait_status == ETIMEDOUT && ch->count >= ch->cap && !ch->closed) {
            pgy_runtime_warn_invalid_channel("send_timeout_String",
                "deadline reached while channel remained full");
            pthread_mutex_unlock(&ch->mutex);
            return false;
        }
        if (wait_status != 0 && wait_status != ETIMEDOUT) {
            pgy_runtime_warn_invalid_channel("send_timeout_String",
                "not-full condition timed wait failed");
            pthread_mutex_unlock(&ch->mutex);
            return false;
        }
    }
    if (ch->closed) {
        pgy_runtime_warn_invalid_channel("send_timeout_String", "channel is closed");
        pthread_mutex_unlock(&ch->mutex);
        return false;
    }
    char *owned = pgy_channel_string_inline_dup(value);
    if (owned == NULL) {
        pgy_runtime_warn_invalid_channel("send_timeout_String", "payload duplication failed");
        pthread_mutex_unlock(&ch->mutex);
        return false;
    }
    ch->buf[ch->tail] = owned;
    ch->tail = (ch->tail + 1) % ch->cap;
    ch->count++;
    pthread_cond_signal(&ch->cond_not_empty);
    pthread_mutex_unlock(&ch->mutex);
    return true;
}

PGY_CH_STR_STORAGE PgyOption_Bool
pgy_channel_send_timeout_status_String(PgyChannel_String *ch,
                                       char *value, uint64_t timeout_ns)
{
    if (!pgy_channel_string_inline_is_initialized(ch))
        return Some_Bool(false);
    struct timespec deadline = pgy_timespec_after_ns(timeout_ns);
    pthread_mutex_lock(&ch->mutex);
    while (ch->count >= ch->cap && !ch->closed) {
        int wait_status =
            pthread_cond_timedwait(&ch->cond_not_full, &ch->mutex, &deadline);
        if (wait_status == ETIMEDOUT && ch->count >= ch->cap && !ch->closed) {
            pthread_mutex_unlock(&ch->mutex);
            return None_Bool();
        }
        if (wait_status != 0 && wait_status != ETIMEDOUT) {
            pgy_runtime_warn_invalid_channel("send_timeout_status_String",
                "not-full condition timed wait failed");
            pthread_mutex_unlock(&ch->mutex);
            return Some_Bool(false);
        }
    }
    if (ch->closed) {
        pthread_mutex_unlock(&ch->mutex);
        return Some_Bool(false);
    }
    char *owned = pgy_channel_string_inline_dup(value);
    if (owned == NULL) {
        pthread_mutex_unlock(&ch->mutex);
        return Some_Bool(false);
    }
    ch->buf[ch->tail] = owned;
    ch->tail = (ch->tail + 1) % ch->cap;
    ch->count++;
    pthread_cond_signal(&ch->cond_not_empty);
    pthread_mutex_unlock(&ch->mutex);
    return Some_Bool(true);
}

PGY_CH_STR_STORAGE bool
pgy_channel_recv_String(PgyChannel_String *ch, char **out)
{
    pgy_channel_require_operable(ch == NULL,
        ch != NULL && (ch->buf == NULL || ch->cap == 0), out == NULL,
        "recv_String");
    *out = NULL;
    pthread_mutex_lock(&ch->mutex);
    while (ch->count == 0 && !ch->closed
           && !pgy_cancel_probe_cancelled()) {
        if (pgy_async_in_coroutine()) {
            pthread_mutex_unlock(&ch->mutex);
            pgy_async_yield();
            pthread_mutex_lock(&ch->mutex);
        } else {
            pthread_mutex_unlock(&ch->mutex);
            if (!pgy_async_progress_one()) {
                PGY_CHANNEL_BLOCKED_TICK();
                pthread_mutex_lock(&ch->mutex);
                struct timespec _pgy_q =
                    pgy_timespec_after_ns(PGY_CHANNEL_CANCEL_WAIT_QUANTUM_NS);
                int _pgy_ws = pthread_cond_timedwait(&ch->cond_not_empty,
                                                     &ch->mutex, &_pgy_q);
                if (_pgy_ws != 0 && _pgy_ws != ETIMEDOUT) {
                    pgy_runtime_warn_invalid_channel("recv_String",
                        "not-empty condition wait failed");
                    pthread_mutex_unlock(&ch->mutex);
                    return false;
                }
            } else {
                pthread_mutex_lock(&ch->mutex);
            }
        }
    }
    if (ch->count == 0) {
        if (ch->closed)
            pgy_runtime_warn_invalid_channel("recv_String",
                "channel is closed and empty");
        /* cancelled while still empty: contract outcome, no warn */
        pthread_mutex_unlock(&ch->mutex);
        return false;
    }
    *out = ch->buf[ch->head];
    ch->buf[ch->head] = NULL;
    ch->head = (ch->head + 1) % ch->cap;
    ch->count--;
    pthread_cond_signal(&ch->cond_not_full);
    pthread_mutex_unlock(&ch->mutex);
    return true;
}

PGY_CH_STR_STORAGE bool
pgy_channel_recv_timeout_String(PgyChannel_String *ch,
                                char **out, uint64_t timeout_ns)
{
    pgy_channel_require_operable(ch == NULL,
        ch != NULL && (ch->buf == NULL || ch->cap == 0), out == NULL,
        "recv_timeout_String");
    *out = NULL;
    struct timespec deadline = pgy_timespec_after_ns(timeout_ns);
    pthread_mutex_lock(&ch->mutex);
    while (ch->count == 0 && !ch->closed) {
        if (pgy_async_in_coroutine()) {
            pthread_mutex_unlock(&ch->mutex);
            pgy_async_yield();
            pthread_mutex_lock(&ch->mutex);
        } else {
            pthread_mutex_unlock(&ch->mutex);
            if (!pgy_async_progress_one()) {
                pthread_mutex_lock(&ch->mutex);
                /* A sender may have come and gone while the lock was open. */
                if (ch->count > 0 || ch->closed)
                    continue;
                int wait_status = pthread_cond_timedwait(
                    &ch->cond_not_empty, &ch->mutex, &deadline);
                if (wait_status == ETIMEDOUT && ch->count == 0 && !ch->closed) {
                    pgy_runtime_warn_invalid_channel("recv_timeout_String",
                        "deadline reached while channel remained empty");
                    pthread_mutex_unlock(&ch->mutex);
                    return false;
                }
                if (wait_status != 0 && wait_status != ETIMEDOUT) {
                    pgy_runtime_warn_invalid_channel("recv_timeout_String",
                        "not-empty condition timed wait failed");
                    pthread_mutex_unlock(&ch->mutex);
                    return false;
                }
            } else {
                pthread_mutex_lock(&ch->mutex);
            }
        }
    }
    if (ch->count == 0 && ch->closed) {
        pgy_runtime_warn_invalid_channel("recv_timeout_String", "channel is closed and empty");
        pthread_mutex_unlock(&ch->mutex);
        return false;
    }
    *out = ch->buf[ch->head];
    ch->buf[ch->head] = NULL;
    ch->head = (ch->head + 1) % ch->cap;
    ch->count--;
    pthread_cond_signal(&ch->cond_not_full);
    pthread_mutex_unlock(&ch->mutex);
    return true;
}

PGY_CH_STR_STORAGE bool
pgy_channel_try_recv_String(PgyChannel_String *ch, char **out)
{
    pgy_channel_require_operable(ch == NULL,
        ch != NULL && (ch->buf == NULL || ch->cap == 0), out == NULL,
        "try_recv_String");
    *out = NULL;
    if (!pgy_async_in_coroutine())
        (void)pgy_async_progress_one();
    pthread_mutex_lock(&ch->mutex);
    if (ch->count == 0) {
        /* Empty is the CONTRACT outcome of a non-blocking try_recv, not
         * misuse; see the Int-family twin. */
        pthread_mutex_unlock(&ch->mutex);
        return false;
    }
    *out = ch->buf[ch->head];
    ch->buf[ch->head] = NULL;
    ch->head = (ch->head + 1) % ch->cap;
    ch->count--;
    pthread_cond_signal(&ch->cond_not_full);
    pthread_mutex_unlock(&ch->mutex);
    return true;
}

PGY_CH_STR_STORAGE bool
pgy_channel_ready_String(PgyChannel_String *ch)
{
    if (!pgy_channel_string_inline_is_initialized(ch))
        return false;
    if (!pgy_async_in_coroutine())
        (void)pgy_async_progress_one();
    pthread_mutex_lock(&ch->mutex);
    bool ready = ch->count > 0;
    pthread_mutex_unlock(&ch->mutex);
    return ready;
}

PGY_CH_STR_STORAGE int32_t
pgy_channel_length_String(PgyChannel_String *ch)
{
    if (!pgy_channel_string_inline_is_initialized(ch))
        return 0;
    pthread_mutex_lock(&ch->mutex);
    int32_t len = (ch->count > (size_t)INT32_MAX) ? INT32_MAX : (int32_t)ch->count;
    pthread_mutex_unlock(&ch->mutex);
    return len;
}

PGY_CH_STR_STORAGE int32_t
pgy_channel_capacity_String(PgyChannel_String *ch)
{
    if (!pgy_channel_string_inline_is_initialized(ch))
        return 0;
    pthread_mutex_lock(&ch->mutex);
    int32_t cap = (ch->cap > (size_t)INT32_MAX) ? INT32_MAX : (int32_t)ch->cap;
    pthread_mutex_unlock(&ch->mutex);
    return cap;
}

PGY_CH_STR_STORAGE bool
pgy_channel_full_String(PgyChannel_String *ch)
{
    if (!pgy_channel_string_inline_is_initialized(ch))
        return false;
    pthread_mutex_lock(&ch->mutex);
    bool full = ch->count >= ch->cap;
    pthread_mutex_unlock(&ch->mutex);
    return full;
}

PGY_CH_STR_STORAGE int32_t
pgy_channel_space_String(PgyChannel_String *ch)
{
    if (!pgy_channel_string_inline_is_initialized(ch))
        return 0;
    pthread_mutex_lock(&ch->mutex);
    size_t used = (ch->count <= ch->cap) ? ch->count : ch->cap;
    size_t raw_space = ch->cap - used;
    int32_t space = (raw_space > (size_t)INT32_MAX) ? INT32_MAX : (int32_t)raw_space;
    pthread_mutex_unlock(&ch->mutex);
    return space;
}

PGY_CH_STR_STORAGE bool
pgy_channel_closed_String(PgyChannel_String *ch)
{
    if (!pgy_channel_string_inline_is_initialized(ch))
        return true;
    pthread_mutex_lock(&ch->mutex);
    bool closed = ch->closed;
    pthread_mutex_unlock(&ch->mutex);
    return closed;
}

#include "pgy_runtime_channel_string_result_inline.h"
#include "pgy_runtime_channel_string_lane_inline.h"

#endif /* PGY_RUNTIME_CHANNEL_STRING_INLINE_H */
