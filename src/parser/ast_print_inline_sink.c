/*
 * Copyright (c) 2025 Pergyra Language Project
 * Output and capture for the compact AST printer.
 */

#include "ast_print_internal.h"
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Every byte of the inline printer flows through one sink: stdout for
 * ast_print_inline in normal mode, a
 * growing malloc buffer for ast_capture_inline. The previous capture
 * route left the printf printer untouched and captured it by dup2-ing
 * stdout into a FRESH tmpfile() per call -- a disk temp file plus two
 * fd swaps per MIR instruction, which was the dominant wallclock of
 * mir_lower on Windows (docs/183: 7.5s of an 11s selfhost compile).
 * The printer was already stdout-global, so a file-static sink keeps
 * the same non-reentrant contract without threading a context through
 * the recursion. */
typedef struct {
    bool to_buffer;
    bool failed;
    char *buf;
    size_t len;
    size_t cap;
} InlineSink;

static InlineSink g_inline_sink;

static bool
inline_sink_reserve(size_t extra)
{
    if (g_inline_sink.len + extra + 1 <= g_inline_sink.cap)
        return true;
    size_t next = g_inline_sink.cap == 0 ? 64 : g_inline_sink.cap;
    while (next < g_inline_sink.len + extra + 1) {
        if (next > SIZE_MAX / 2) {
            g_inline_sink.failed = true;
            return false;
        }
        next *= 2;
    }
    char *grown = realloc(g_inline_sink.buf, next);
    if (grown == NULL) {
        g_inline_sink.failed = true;
        return false;
    }
    g_inline_sink.buf = grown;
    g_inline_sink.cap = next;
    return true;
}

void
inline_emitf(const char *fmt, ...)
{
    va_list args;

    if (!g_inline_sink.to_buffer) {
        va_start(args, fmt);
        vprintf(fmt, args);
        va_end(args);
        return;
    }
    if (g_inline_sink.failed)
        return;
    va_start(args, fmt);
    int needed = vsnprintf(NULL, 0, fmt, args);
    va_end(args);
    if (needed < 0) {
        g_inline_sink.failed = true;
        return;
    }
    if (!inline_sink_reserve((size_t)needed))
        return;
    va_start(args, fmt);
    vsnprintf(g_inline_sink.buf + g_inline_sink.len, (size_t)needed + 1,
              fmt, args);
    va_end(args);
    g_inline_sink.len += (size_t)needed;
}

void
inline_emitc(int ch)
{
    if (!g_inline_sink.to_buffer) {
        putchar(ch);
        return;
    }
    if (g_inline_sink.failed || !inline_sink_reserve(1))
        return;
    g_inline_sink.buf[g_inline_sink.len++] = (char)ch;
    g_inline_sink.buf[g_inline_sink.len] = '\0';
}

/*
 * Capture the inline/compact rendering of `node` into a malloc'd string.
 * Same printer, same format strings as ast_print_inline -- the sink just
 * points at a malloc buffer instead of stdout. Caller frees the result.
 * Returns "" for a render that emits nothing and NULL only on OOM, the
 * same contract as the old tmpfile-based capture.
 */
char *
ast_capture_inline(ASTNode* node)
{
    InlineSink saved = g_inline_sink;
    char *result;

    memset(&g_inline_sink, 0, sizeof(g_inline_sink));
    g_inline_sink.to_buffer = true;
    ast_print_inline(node);
    if (g_inline_sink.failed) {
        free(g_inline_sink.buf);
        result = NULL;
    } else if (g_inline_sink.buf == NULL) {
        result = calloc(1, 1);
    } else {
        result = g_inline_sink.buf;
    }
    g_inline_sink = saved;
    return result;
}
