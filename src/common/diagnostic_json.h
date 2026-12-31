#ifndef PERGYRA_DIAGNOSTIC_JSON_H
#define PERGYRA_DIAGNOSTIC_JSON_H

#include <stdio.h>

static inline void
diagnostic_json_emit_string(FILE *out, const char *text)
{
    fputc('"', out);
    if (text == NULL) {
        fputc('"', out);
        return;
    }
    for (const unsigned char *p = (const unsigned char *)text; *p != '\0'; p++) {
        unsigned char c = *p;
        switch (c) {
        case '"':  fputs("\\\"", out); break;
        case '\\': fputs("\\\\", out); break;
        case '\b': fputs("\\b", out);  break;
        case '\f': fputs("\\f", out);  break;
        case '\n': fputs("\\n", out);  break;
        case '\r': fputs("\\r", out);  break;
        case '\t': fputs("\\t", out);  break;
        default:
            if (c < 0x20)
                fprintf(out, "\\u%04x", c);
            else
                fputc((int)c, out);
        }
    }
    fputc('"', out);
}

#endif /* PERGYRA_DIAGNOSTIC_JSON_H */
