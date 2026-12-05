/* The driver JSON emitter publishes a lex or parse stage failure only with
 * the catalog code its owner supplied. Without one it refuses: the record
 * is published as a driver-stage identity failure and false is returned.
 * Each call writes one JSON array line to stderr; the gate
 * (tests/language/diagnostic_identity_typed_smoke.sh) checks those lines. */
#include "compiler/driver_app.h"
#include "semantic/diag_codes.h"
#include <stdio.h>

static unsigned checks, failures;
#define CHECK(condition) do { checks++; if (!(condition)) { failures++; \
    fprintf(stdout, "driver diag identity line %d: %s\n", __LINE__, #condition); \
} } while (0)

int main(void)
{
    /* 1, 2: uncoded lex/parse failures are refused. */
    CHECK(!driver_emit_single_diag_json_full(
        "parse", NULL, NULL, NULL, 3, 4, "probe: uncoded parse failure"));
    CHECK(!driver_emit_single_diag_json_full(
        "lex", NULL, NULL, NULL, 3, 4, "probe: uncoded lex failure"));
    /* 3: a coded parse failure is published with its position. */
    CHECK(driver_emit_single_diag_json_full(
        "parse", PGY_CODE_PARSE_SYNTAX, PGY_CAUSE_PARSE_UNEXPECTED_TOKEN,
        PGY_FIX_CHECK_SYNTAX, 3, 4, "probe: coded parse failure"));
    /* 4: a module loader failure has no catalog code and is published. */
    CHECK(driver_emit_single_diag_json_full(
        "module_load", NULL, NULL, NULL, 0, 0, "probe: loader failure"));
    fflush(stderr);
    printf("DRIVER DIAG IDENTITY: %u checks, %u failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
