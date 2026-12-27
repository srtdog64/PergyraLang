/* Standalone GNU-ld wrap probe. No production test switch. */
#include "lsp/pgy_lsp_internal.h"
#include "compiler/rir.h"
#include "compiler/air.h"

#include <stdio.h>
#include <string.h>

static volatile unsigned mode, raw_calls, enrich_calls, air_calls, faults;

RIRProgram *__real_rir_lower(ASTNode *, char **);
RIRProgram *__wrap_rir_lower(ASTNode *root, char **error)
{
    ++raw_calls;
    return __real_rir_lower(root, error);
}

bool __real_rir_enrich_with_hir_flow(RIRProgram *, const HIRProgram *, char **);
bool __wrap_rir_enrich_with_hir_flow(RIRProgram *rir, const HIRProgram *hir,
                                    char **error)
{
    ++enrich_calls;
    if (mode == 0 || rir == NULL || rir->program_root == NULL)
        return __real_rir_enrich_with_hir_flow(rir, hir, error);

    /* Trigger the actual checked source-program identity refusal, using only
     * a detached or missing root for this call. Restore before destruction. */
    ASTNode *root = rir->program_root;
    ASTNode foreign = *root;
    rir->program_root = mode == 1 ? NULL : &foreign;
    bool ok = __real_rir_enrich_with_hir_flow(rir, hir, error);
    rir->program_root = root;
    if (!ok && error != NULL && *error != NULL &&
        strcmp(*error, "RIR and HIR have no current source-program identity") == 0)
        ++faults;
    return ok;
}

AIRProgram *__real_air_synthesize(const HIRProgram *, const DIRProgram *,
                                 const RIRProgram *, const char **, char **);
AIRProgram *__wrap_air_synthesize(const HIRProgram *hir, const DIRProgram *dir,
                                 const RIRProgram *rir, const char **code,
                                 char **error)
{
    ++air_calls;
    return __real_air_synthesize(hir, dir, rir, code, error);
}

int main(void)
{
    /* Exact source from test_air_collect_erasure_squiggles. */
    static const char blue_source[] =
        "subject Widget { let value: Int;\n"
        "    action Inspect(self) -> Bool { return true; } }\n"
        "zone CalmZone { subject slot w: Widget }\n"
        "intent Observe(calm: CalmZone, w: Widget) {\n"
        "    step Check {\n"
        "        where: CalmZone;\n"
        "        using: calm;\n"
        "        who: w;\n"
        "        expect: true;\n"
        "    }\n"
        "}\n"
        "func Main() -> Void { Log(\"x\"); }\n";
    /* Independent semantic-positive, nonempty ordinary-advisory control
     * from test_squiggle_advisory. */
    static const char violet_source[] =
        "func Pure() -> Int\n"
        "    with caps clock {\n"
        "    return 42;\n"
        "}\n"
        "func Main() -> Void {\n"
        "    Log(Pure());\n"
        "}\n";
    const char *sources[] = {blue_source, violet_source};
    char json[16384];
    for (unsigned s = 0; s < 2; ++s) {
        for (unsigned i = 0; i < 3; ++i) {
            mode = i;
            raw_calls = enrich_calls = air_calls = faults = 0;
            if (!lsp_build_diagnostics_params("file:///authority.pgy", sources[s],
                                              json, sizeof(json))) {
                fprintf(stderr, "LSP construction failed: %u/%u\n", s, i);
                return 2;
            }
            printf("%s\n", json);
            if (raw_calls != 0 || enrich_calls != 1 ||
                air_calls != (i == 0 ? 1u : 0u) ||
                faults != (i == 0 ? 0u : 1u)) {
                fprintf(stderr, "source=%u mode=%u raw=%u enrich=%u air=%u faults=%u\n",
                        s, i, raw_calls, enrich_calls, air_calls, faults);
                return 1;
            }
        }
    }
    return 0;
}
