/*
 * Copyright (c) 2025 Pergyra Language Project
 * All rights reserved.
 */

#ifndef PGY_DRIVER_APP_H
#define PGY_DRIVER_APP_H

#include <stdbool.h>
#include <stdint.h>
#include "compiler.h"
#include "driver_scaffold.h"
#include "machine_layer_manifest.h"

typedef enum
{
    BACKEND_C,
    BACKEND_LLVM
} BackendKind;

typedef enum
{
    DIAG_FORMAT_TEXT,   /* Default: human-readable "[ERROR] line:col - msg" */
    DIAG_FORMAT_JSON    /* Machine-readable: JSON array of diagnostic objects */
} DiagnosticFormat;

typedef enum
{
    RUNTIME_DEFAULT,
    RUNTIME_NONE
} RuntimeMode;

typedef struct
{
    double module_load;
    double semantic;
    double hir_lower;
    double dir_lower;
    double dir_validate;
    double rir_lower;
    double rir_enrich;
    double rir_validate;
    double rir_dir_validate;
    double air_synthesize;
    double mir_lower;
    double mir_validate;
    double air_mir_evidence;
    double backend;
    double backend_codegen;
    double backend_native_compile;
    double backend_link;
    double total;
} DriverPhaseTimings;

typedef struct
{
    const char *source_path;
    const char *output_path;
    bool        emit_c_only;
    bool        emit_llvm_ir;
    bool        do_run;
    bool        dump_tokens;
    bool        dump_ast;
    bool        dump_capability_manifest;  /* --capability-manifest */
    bool        report_copies;             /* --report-copies */
    bool        dump_dir;
    bool        dump_rir;
    bool        dump_rir_json;
    bool        dump_machine_manifest_json;
    bool        dump_air;
    bool        dump_air_json;
    bool        dump_mir;
    bool        dump_mir_json;
    bool        test_native_mir_json_oracle;
    /* --native-pipeline: run this compile through the in-process native
     * pipeline instead of delegating to the installed self-host driver.
     * This exists for bootstrap scaffolding only. The gen0 oracle in
     * tests/self_hosted/parity/codegen/codegen_bootstrap.sh cannot be built by the
     * self-host driver: that driver is the artifact the bootstrap is
     * producing, so delegating there is circular on a clean checkout and,
     * even once a driver exists, makes the oracle validate itself. The flag
     * is a named request on the command line, not a silent fallback -- no
     * compile switches pipelines without it appearing in the invocation. */
    bool        native_pipeline;
    bool        dump_hir;
    HIRDumpMode hir_dump_mode;
    bool        check_only;   /* Package/tooling command: validate through MIR/AIR without backend output. */
    bool        verbose;
    bool        repl;
    bool        invalid_args; /* the command line failed to parse; see driver_binary_output_owner.c */
    bool        emit_debug_lines;  /* --debug-lines: #line directives in C */
    BackendKind backend;
    PgyOptProfile opt_profile;
    DiagnosticFormat diag_format;  /* --error-format=text|json (default text) */
    RuntimeMode runtime_mode;       /* --runtime=default|none */
    /* Optional immutable target declaration supplied by an embedding host.
     * NULL retains the checked host-sim default. */
    const PgyMachineLayerPhysicalManifest *machine_layer_physical_manifest;
} DriverFlags;

/* Explicit native text-wire test mode; not part of DriverFlags layout and
 * never selected by ordinary JSON requests. */
typedef enum {
    DRIVER_MIR_WIRE_V1,
    DRIVER_MIR_WIRE_MAP_STORAGE_BIRTH_V1
} DriverMirWireMode;

int  driver_run_pipeline_with_mir_wire_mode(const DriverFlags *flags, DriverMirWireMode mode);
int  driver_run_pipeline(const DriverFlags *flags);
int  driver_run_pipeline_timed(const DriverFlags *flags,
                               DriverPhaseTimings *timings);
void driver_print_usage(void);

/* Emit a single diagnostic as a JSON array to stderr, for error sites
 * outside the SemanticResult accumulator (module loader, backend codegen,
 * linker). Every field is data from the failing owner: `stage` is a short
 * tag; `code`, `cause_ir` and `fix_source` are static catalog literals or
 * NULL (omitted from the JSON); `line` 0 means no source position. A lex or
 * parse stage diagnostic must carry its code: without one the request is
 * refused, reported as a driver-stage identity failure, and false returned. */
bool driver_emit_single_diag_json_full(const char *stage,
                                       const char *code,
                                       const char *cause_ir,
                                       const char *fix_source,
                                       uint32_t line,
                                       uint32_t column,
                                       const char *message);

/* Pick the effective stage tag for a diagnostic given the default (what the
 * runner knows about where it was invoked) and the code prefix (what the
 * failing site knows about why). Hybrid routing:
 *   PGY_MIR_*   → "mir_validation"
 *   PGY_LLVM_*  → "llvm_codegen"
 *   PGY_SEM_*   → "semantic"
 *   PGY_PARSE_* → "parse"
 *   else        → default_stage
 * Unknown prefixes fall through to default_stage, so future prefix churn
 * cannot silently mis-route. */
const char *driver_route_stage(const char *default_stage, const char *code);

#endif /* PGY_DRIVER_APP_H */
