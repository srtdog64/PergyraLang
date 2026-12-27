/*
 * Copyright (c) 2025 Pergyra Language Project
 * All rights reserved.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stddef.h>

#include "driver_option_owner.h"
#include "driver_self_host_selection_owner.h"

typedef enum {
    DRIVER_OPTION_NOOP,
    DRIVER_OPTION_BOOL,
    DRIVER_OPTION_BACKEND,
    DRIVER_OPTION_OPT_PROFILE,
    DRIVER_OPTION_DIAG_FORMAT,
    DRIVER_OPTION_RUNTIME,
    DRIVER_OPTION_HIR_DUMP,
    DRIVER_OPTION_TEST_MAP_STORAGE_BIRTH
} DriverOptionKind;

typedef struct
{
    const char *name;
    DriverOptionKind kind;
    size_t offset;
    int value;
} DriverOptionSpec;

static const DriverOptionSpec k_driver_options[] = {
    { "--air", DRIVER_OPTION_BOOL, offsetof(DriverFlags, dump_air), true },
    { "--air-json", DRIVER_OPTION_BOOL, offsetof(DriverFlags, dump_air_json), true },
    { "--ast", DRIVER_OPTION_BOOL, offsetof(DriverFlags, dump_ast), true },
    { "--backend=c", DRIVER_OPTION_BACKEND, 0, BACKEND_C },
    { "--capability-manifest", DRIVER_OPTION_BOOL, offsetof(DriverFlags, dump_capability_manifest), true },
    { "--backend=llvm", DRIVER_OPTION_BACKEND, 0, BACKEND_LLVM },
    { "--compile", DRIVER_OPTION_NOOP, 0, 0 },
    { "--debug-lines", DRIVER_OPTION_BOOL, offsetof(DriverFlags, emit_debug_lines), true },
    { "--dir", DRIVER_OPTION_BOOL, offsetof(DriverFlags, dump_dir), true },
    { "--emit-c", DRIVER_OPTION_BOOL, offsetof(DriverFlags, emit_c_only), true },
    { "--emit-llvm", DRIVER_OPTION_BOOL, offsetof(DriverFlags, emit_llvm_ir), true },
    { "--error-format=json", DRIVER_OPTION_DIAG_FORMAT, 0, DIAG_FORMAT_JSON },
    { "--error-format=text", DRIVER_OPTION_DIAG_FORMAT, 0, DIAG_FORMAT_TEXT },
    { "--hir", DRIVER_OPTION_HIR_DUMP, 0, HIR_DUMP_SUMMARY },
    { "--hir-cfg", DRIVER_OPTION_HIR_DUMP, 0, HIR_DUMP_CFG },
    { "--hir-dom", DRIVER_OPTION_HIR_DUMP, 0, HIR_DUMP_DOM },
    { "--hir-ssa", DRIVER_OPTION_HIR_DUMP, 0, HIR_DUMP_SSA },
    { "--mir", DRIVER_OPTION_BOOL, offsetof(DriverFlags, dump_mir), true },
    { "--mir-json", DRIVER_OPTION_BOOL, offsetof(DriverFlags, dump_mir_json), true },
    { "--test-native-mir-json-oracle", DRIVER_OPTION_BOOL, offsetof(DriverFlags, test_native_mir_json_oracle), true },
    { "--test-native-mir-json-map-storage-birth-oracle", DRIVER_OPTION_TEST_MAP_STORAGE_BIRTH, 0, 0 },
    { "--machine-manifest-json", DRIVER_OPTION_BOOL, offsetof(DriverFlags, dump_machine_manifest_json), true },
    { "--native-pipeline", DRIVER_OPTION_BOOL, offsetof(DriverFlags, native_pipeline), true },
    { "--opt=dev", DRIVER_OPTION_OPT_PROFILE, 0, PGY_OPT_DEV },
    { "--opt=release", DRIVER_OPTION_OPT_PROFILE, 0, PGY_OPT_RELEASE },
    { "--repl", DRIVER_OPTION_BOOL, offsetof(DriverFlags, repl), true },
    { "--report-copies", DRIVER_OPTION_BOOL, offsetof(DriverFlags, report_copies), true },
    { "--rir", DRIVER_OPTION_BOOL, offsetof(DriverFlags, dump_rir), true },
    { "--rir-json", DRIVER_OPTION_BOOL, offsetof(DriverFlags, dump_rir_json), true },
    { "--run", DRIVER_OPTION_BOOL, offsetof(DriverFlags, do_run), true },
    { "--runtime=default", DRIVER_OPTION_RUNTIME, 0, RUNTIME_DEFAULT },
    { "--runtime=none", DRIVER_OPTION_RUNTIME, 0, RUNTIME_NONE },
    { "--tokens", DRIVER_OPTION_BOOL, offsetof(DriverFlags, dump_tokens), true },
    { "--verbose", DRIVER_OPTION_BOOL, offsetof(DriverFlags, verbose), true },
    { "-v", DRIVER_OPTION_BOOL, offsetof(DriverFlags, verbose), true },
};

static const DriverOptionSpec *
find_driver_option(const char *arg)
{
    if (arg == NULL)
        return NULL;

    for (size_t i = 0;
         i < sizeof(k_driver_options) / sizeof(k_driver_options[0]);
         i++) {
        if (strcmp(k_driver_options[i].name, arg) == 0)
            return &k_driver_options[i];
    }
    return NULL;
}

static void
apply_driver_option(DriverFlags *f, const DriverOptionSpec *option, bool *map_birth_request)
{
    if (f == NULL)
        return;
    if (option == NULL)
        return;

    switch (option->kind) {
    case DRIVER_OPTION_NOOP:
        break;
    case DRIVER_OPTION_BOOL:
        *(bool *)((char *)f + option->offset) = (bool)option->value;
        if (option->offset == offsetof(DriverFlags, emit_c_only))
            f->backend = BACKEND_C;
        if (option->offset == offsetof(DriverFlags, emit_llvm_ir))
            f->backend = BACKEND_LLVM;
        break;
    case DRIVER_OPTION_BACKEND:
        f->backend = (BackendKind)option->value;
        break;
    case DRIVER_OPTION_OPT_PROFILE:
        f->opt_profile = (PgyOptProfile)option->value;
        break;
    case DRIVER_OPTION_DIAG_FORMAT:
        f->diag_format = (DiagnosticFormat)option->value;
        break;
    case DRIVER_OPTION_RUNTIME:
        f->runtime_mode = (RuntimeMode)option->value;
        break;
    case DRIVER_OPTION_HIR_DUMP:
        f->dump_hir = true;
        f->hir_dump_mode = (HIRDumpMode)option->value;
        break;
    case DRIVER_OPTION_TEST_MAP_STORAGE_BIRTH:
        if (map_birth_request == NULL)
            f->invalid_args = true;
        else
            *map_birth_request = true;
        break;
    }
}

static DriverFlags
parse_args(int argc, char *argv[], bool *map_birth_request)
{
    DriverFlags f;
    memset(&f, 0, sizeof(f));
    if (map_birth_request != NULL)
        *map_birth_request = false;
#ifdef PGY_LLVM_ENABLED
    f.backend = BACKEND_LLVM;
#else
    f.backend = BACKEND_C;
#endif
    f.opt_profile = PGY_OPT_RELEASE;
    f.hir_dump_mode = HIR_DUMP_SUMMARY;
    f.runtime_mode = RUNTIME_DEFAULT;

    for (int i = 1; i < argc; i++) {
        const DriverOptionSpec *option;

        if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            driver_print_usage();
            exit(0);
        }

        option = find_driver_option(argv[i]);
        if (option != NULL) {
            apply_driver_option(&f, option, map_birth_request);
        } else if (strncmp(argv[i], "--runtime=", 10) == 0) {
            fprintf(stderr,
                    "pgy: unknown runtime mode '%s' (expected --runtime=default or --runtime=none)\n",
                    argv[i] + 10);
            f.invalid_args = true;
        } else if (strcmp(argv[i], "-o") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "pgy: -o requires an argument\n");
                f.invalid_args = true;
            }
            f.output_path = argv[++i]; /* argv[argc] is NULL */
        } else if (argv[i][0] != '-') {
            f.source_path = argv[i];
        } else {
            fprintf(stderr, "pgy: unknown option '%s'\n", argv[i]);
            f.invalid_args = true;
        }
    }

    if (f.source_path == NULL && !f.repl
        && !f.dump_machine_manifest_json) {
        driver_print_usage();
        f.invalid_args = true;
    }

#ifndef PGY_LLVM_ENABLED
    if (f.emit_llvm_ir) {
        fprintf(stderr, "pgy: this build was compiled without LLVM backend support\n");
        f.invalid_args = true;
    }
#endif

    return f;
}

/* The explicit test-only extension is a separate request, not a default
 * JSON mode. Recognize it before help, REPL or subcommand dispatch so mixed
 * requests cannot silently choose another route. */
bool
driver_map_birth_selector(const char *arg)
{
    const DriverOptionSpec *option = find_driver_option(arg);
    return option != NULL && option->kind == DRIVER_OPTION_TEST_MAP_STORAGE_BIRTH;
}

static bool
driver_map_birth_exact_args(int argc, char *argv[])
{
    if (argc != 3 || argv[1] == NULL || argv[2] == NULL)
        return false;
    bool first = driver_map_birth_selector(argv[1]);
    bool second = driver_map_birth_selector(argv[2]);
    if (first == second)
        return false;
    const char *source = first ? argv[2] : argv[1];
    return source[0] != '\0' && source[0] != '-';
}

int
driver_run_map_birth_oracle(int argc, char *argv[])
{
    if (!driver_map_birth_exact_args(argc, argv)) {
        fputs("pgy: --test-native-mir-json-map-storage-birth-oracle requires exactly one source path and no other options\n", stderr);
        return 1;
    }
    bool selected = false;
    DriverFlags flags = parse_args(argc, argv, &selected);
    flags.dump_mir_json = true;
    if (!selected || flags.invalid_args || !driver_self_host_mir_json_request_supported(&flags)) {
        fputs("pgy: native MIR oracle options are outside the frozen test contract\n", stderr);
        return 1;
    }
    return driver_run_pipeline_with_mir_wire_mode(&flags, DRIVER_MIR_WIRE_MAP_STORAGE_BIRTH_V1);
}

DriverFlags
driver_parse_args(int argc, char *argv[])
{
    return parse_args(argc, argv, NULL);
}
