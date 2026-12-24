/* A timed channel wait opens its lock twice: for one step of the task pool,
 * and inside the condition wait. This test replaces both openings with one
 * that lets the other side act before the lock is taken again, so it needs no
 * second thread and no particular schedule. */
#include "runtime/pgy_runtime_platform_io_core.h"
#include "runtime/pgy_runtime_inline_core.h"
#include "runtime/pgy_parallel.h"

static bool test_progress_one(void);
static int test_timedwait(pthread_cond_t *cond, pthread_mutex_t *mutex,
                          const struct timespec *deadline);

#define pgy_async_progress_one test_progress_one
#define pthread_cond_timedwait test_timedwait
#include "runtime/pgy_runtime_channel_inline.h"
#undef pgy_async_progress_one
#undef pthread_cond_timedwait

#include <stdio.h>
#include <string.h>

#define LONG_WAIT_NS 10000000000ULL
#define PROMPT_NS 5000000000ULL

static void (*between_locks)(void);
static void (*at_deadline)(void);
static PgyChannel_Int numbers;
static PgyChannel_String texts;

static void run_once(void (**action)(void))
{
    void (*run)(void) = *action;
    *action = NULL;
    if (run != NULL)
        run();
}

static bool test_progress_one(void)
{
    run_once(&between_locks);
    return false;
}

/* With an action set, the deadline passes and the other side acts before the
 * waiter has the lock again. Without one, this is the real wait. */
static int test_timedwait(pthread_cond_t *cond, pthread_mutex_t *mutex,
                          const struct timespec *deadline)
{
    if (at_deadline == NULL)
        return pthread_cond_timedwait(cond, mutex, deadline);
    pthread_mutex_unlock(mutex);
    run_once(&at_deadline);
    pthread_mutex_lock(mutex);
    return ETIMEDOUT;
}

static void send_number(void) { (void)pgy_channel_send_Int(&numbers, 41); }
static void send_text(void) { (void)pgy_channel_send_String(&texts, "late"); }
static void close_number(void) { pgy_channel_close_Int(&numbers); }
static void close_text(void) { pgy_channel_close_String(&texts); }
static void take_number(void)
{
    int32_t out = 0;
    (void)pgy_channel_recv_Int(&numbers, &out);
}
static void take_text(void)
{
    char *out = NULL;
    (void)pgy_channel_recv_String(&texts, &out);
    free(out);
}

static uint64_t now_ns(void)
{
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (uint64_t)now.tv_sec * 1000000000ULL + (uint64_t)now.tv_nsec;
}

static void expect(const char *name, bool holds)
{
    if (holds)
        return;
    fprintf(stderr, "channel timeout wakeup: %s\n", name);
    exit(1);
}

static void open_channels(bool full)
{
    pgy_channel_init_Int(&numbers, 1);
    pgy_channel_init_String(&texts, 1);
    if (!full)
        return;
    send_number();
    send_text();
}

static void drop_channels(void)
{
    expect("an action was not reached", between_locks == NULL && at_deadline == NULL);
    pgy_channel_destroy_Int(&numbers);
    pgy_channel_destroy_String(&texts);
}

/* What the other side does at `opening` reaches the receiver: a message is
 * taken, a close ends the wait, and neither takes the whole timeout. */
static void receive_case(const char *name, void (**opening)(void),
                         void (*on_number)(void), void (*on_text)(void), bool message)
{
    int32_t number = 0;
    char *text = NULL;
    open_channels(false);
    uint64_t start = now_ns();
    *opening = on_number;
    expect(name, pgy_channel_recv_timeout_Int(&numbers, &number, LONG_WAIT_NS) == message);
    *opening = on_text;
    expect(name, pgy_channel_recv_timeout_String(&texts, &text, LONG_WAIT_NS) == message);
    expect(name, now_ns() - start < PROMPT_NS);
    if (message)
        expect(name, number == 41 && text != NULL && strcmp(text, "late") == 0);
    free(text);
    drop_channels();
}

/* A place that is free when the deadline passes takes the message. */
static void send_case(void)
{
    open_channels(true);
    at_deadline = take_number;
    expect("send Int", pgy_channel_send_timeout_Int(&numbers, 2, LONG_WAIT_NS));
    at_deadline = take_text;
    expect("send String", pgy_channel_send_timeout_String(&texts, "two", LONG_WAIT_NS));
    at_deadline = take_number;
    PgyOption_Bool number = pgy_channel_send_timeout_status_Int(&numbers, 3, LONG_WAIT_NS);
    expect("send status Int", number.tag == PgyOptionSome && number.value);
    at_deadline = take_text;
    PgyOption_Bool text = pgy_channel_send_timeout_status_String(&texts, "three", LONG_WAIT_NS);
    expect("send status String", text.tag == PgyOptionSome && text.value);
    drop_channels();
}

/* An empty and a full channel still time out. */
static void timeout_case(void)
{
    int32_t number = 0;
    char *text = NULL;
    open_channels(false);
    expect("empty Int", !pgy_channel_recv_timeout_Int(&numbers, &number, 1000000));
    expect("empty String", !pgy_channel_recv_timeout_String(&texts, &text, 1000000));
    send_number();
    send_text();
    expect("full Int", !pgy_channel_send_timeout_Int(&numbers, 2, 1000000));
    expect("full String", !pgy_channel_send_timeout_String(&texts, "two", 1000000));
    drop_channels();
}

int main(void)
{
    receive_case("message between the locks", &between_locks, send_number, send_text, true);
    receive_case("close between the locks", &between_locks, close_number, close_text, false);
    receive_case("message at the deadline", &at_deadline, send_number, send_text, true);
    send_case();
    timeout_case();
    puts("channel timeout wakeup: ok");
    return 0;
}
