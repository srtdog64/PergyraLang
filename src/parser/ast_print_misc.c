#include "ast_print_internal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The source parser writes decimal Float text. A compact scientific
 * spelling can be expanded without changing any significand digit.
 * Keep the compact spelling if the fixed diagnostic buffer cannot hold
 * its exact decimal expansion. */
static void
ast_expand_float_exponent(char *buffer, size_t capacity)
{
    const char *marker = strpbrk(buffer, "eE");
    if (marker == NULL)
        return;
    char *end = NULL;
    long exponent = strtol(marker + 1, &end, 10);
    if (end == marker + 1 || *end != '\0' || exponent < -400 || exponent > 400)
        return;

    char digits[32];
    size_t count = 0;
    size_t before = 0;
    bool dot = false;
    char sign = (*buffer == '-' || *buffer == '+') ? *buffer : '\0';
    for (const char *p = buffer + (sign != '\0'); p < marker; ++p) {
        if (*p == '.' && !dot) {
            dot = true;
            continue;
        }
        if (*p < '0' || *p > '9' || count == sizeof(digits))
            return;
        digits[count++] = *p;
        if (!dot)
            ++before;
    }
    if (count == 0)
        return;

    long point = (long)before + exponent;
    size_t length = sign != '\0';
    if (point <= 0)
        length += 2 + (size_t)(-point) + count;
    else if ((size_t)point >= count)
        length += (size_t)point + 2;
    else
        length += count + 1;
    if (length >= capacity)
        return;

    char *out = buffer;
    if (sign != '\0')
        *out++ = sign;
    if (point <= 0) {
        *out++ = '0';
        *out++ = '.';
        memset(out, '0', (size_t)(-point));
        out += (size_t)(-point);
        memcpy(out, digits, count);
        out += count;
    } else if ((size_t)point >= count) {
        memcpy(out, digits, count);
        out += count;
        memset(out, '0', (size_t)point - count);
        out += (size_t)point - count;
        *out++ = '.';
        *out++ = '0';
    } else {
        size_t first = (size_t)point;
        memcpy(out, digits, first);
        out += first;
        *out++ = '.';
        memcpy(out, digits + first, count - first);
        out += count - first;
    }
    *out = '\0';
}

void
ast_print_number_text(const ASTNode *node, char *buffer, size_t capacity)
{
    if (buffer == NULL || capacity == 0)
        return;

    buffer[0] = '\0';
    if (node == NULL || node->type != AST_NUMBER)
        return;

    if (ast_number_is_long(node)) {
        int written = snprintf(buffer, capacity,
            ast_number_is_duration(node) ? "%lldns" : "%lldL",
            (long long)ast_number_exact_long_value(node));
        if (written < 0 || (size_t)written >= capacity)
            buffer[0] = '\0';
        return;
    }

    const char *format = ast_number_is_float(node) ? "%g" : "%.0f";
    int written = snprintf(buffer, capacity, format, node->data.number.value);
    /* Keep the compact spelling when it round-trips. A six-digit %g
     * projection must never change the parsed numeric value. */
    if (ast_number_is_float(node)
        && written >= 0 && (size_t)written < capacity
        && strtod(buffer, NULL) != node->data.number.value) {
        written = snprintf(buffer, capacity, "%.17g", node->data.number.value);
    }
    if (written < 0 || (size_t)written >= capacity) {
        buffer[0] = '\0';
        return;
    }

    if (ast_number_is_float(node))
        ast_expand_float_exponent(buffer, capacity);

    if (ast_number_is_float(node)
        && strpbrk(buffer, ".eE") == NULL
        && (size_t)written + 2 < capacity) {
        buffer[written] = '.';
        buffer[written + 1] = '0';
        buffer[written + 2] = '\0';
    }
}

bool
ast_print_needs_trailing_newline(ASTNodeType type)
{
    switch (type) {
        case AST_IDENTIFIER:
        case AST_NUMBER:
        case AST_STRING:
        case AST_BOOLEAN:
        case AST_TYPE:
        case AST_TUPLE_LITERAL:
        case AST_CHANNEL_TYPE:
        case AST_FUTURE_TYPE:
        case AST_CALL:
        case AST_BINARY:
        case AST_UNARY:
        case AST_MEMBER_ACCESS:
        case AST_ARRAY_ACCESS:
        case AST_AWAIT_EXPR:
        case AST_SPAWN_EXPR:
        case AST_EVENT_HANDLER_TYPE:
            return true;
        default:
            return false;
    }
}
