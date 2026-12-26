/*
 * Copyright (c) 2025 Pergyra Language Project
 * All rights reserved.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stddef.h>
#include "common/env_flags.h"
#include "compiler/driver_app.h"
#include "compiler/driver_diag.h"
#include "compiler/repl.h"
#include "compiler/fmt.h"
#include "compiler/pkg.h"
#include "compiler/debugger.h"
#include "compiler/self_host/self_host_driver.h"
#include "compiler/self_host/self_host_source_stdout_owner.h"
#include "compiler/self_host/self_host_machine_manifest_artifact_owner.h"
#include "compiler/driver_self_host_selection_owner.h"
#include "compiler/driver_self_host_llvm_selection_owner.h"
#include "compiler/driver_binary_output_owner.h"
#include "compiler/self_host/self_host_llvm_ir_artifact_owner.h"
#include "compiler/self_host/self_host_llvm_ir_stdout_owner.h"
#include "compiler/self_host/self_host_mir_diagnostic_stdout_owner.h"
#include "compiler/c_runner.h"
#include "compiler/llvm_runner.h"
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
static bool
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

static int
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

int
main(int argc, char *argv[])
{
    for (int i = 1; i < argc; i++) {
        if (driver_map_birth_selector(argv[i]))
            return driver_run_map_birth_oracle(argc, argv);
    }
    if (argc >= 2) {
        if (strcmp(argv[1], "--self-driver") == 0)
            return driver_run_self_host_command(argv[0], argc - 2, argv + 2);
        if (strcmp(argv[1], "fmt") == 0 && argc > 2 && argv[2][0] != '-')
            return driver_run_fmt_command(argv[0], argc - 1, argv + 1);
        if (strcmp(argv[1], "fmt") == 0)
            return driver_run_pkg_command(argv[0], pgy_env_value_is_truthy(getenv("PGY_NATIVE_PIPELINE")), "fmt", argc - 2, argv + 2);
        if (strcmp(argv[1], "init") == 0)
            return driver_run_pkg_init(argc - 2, argv + 2);
        if (strcmp(argv[1], "check") == 0
            || strcmp(argv[1], "build") == 0
            || strcmp(argv[1], "run") == 0
            || strcmp(argv[1], "test") == 0
            || strcmp(argv[1], "lint") == 0
            || strcmp(argv[1], "prove") == 0
            || strcmp(argv[1], "package") == 0
            || strcmp(argv[1], "publish") == 0
            || strcmp(argv[1], "install") == 0)
            return driver_run_pkg_command(argv[0], pgy_env_value_is_truthy(getenv("PGY_NATIVE_PIPELINE")), argv[1], argc - 2, argv + 2);
        if (strcmp(argv[1], "debug") == 0)
            return driver_run_debug_command(argv[0], argc - 1, argv + 1);
        if (strcmp(argv[1], "scaffold") == 0)
            return driver_run_scaffold_command(argc - 1, argv + 1);
        if (strcmp(argv[1], "new") == 0) {
            char **sub_argv = calloc((size_t)argc + 2, sizeof(char *));
            if (sub_argv == NULL) {
                fprintf(stderr, "pgy: out of memory\n");
                return 1;
            }
            sub_argv[0] = argv[0];
            sub_argv[1] = "scaffold";
            sub_argv[2] = "project";
            for (int i = 2; i < argc; i++)
                sub_argv[i + 1] = argv[i];
            int rc = driver_run_scaffold_command(argc, sub_argv + 1);
            free(sub_argv);
            return rc;
        }
    }
    DriverFlags flags = parse_args(argc, argv, NULL);
    if (flags.invalid_args) return driver_binary_output_refuse_invalid_args(&flags);
    if (flags.repl)
        return repl_run(argv[0]);
    if (flags.test_native_mir_json_oracle) {
        if (flags.dump_mir_json) {
            fprintf(stderr,
                    "pgy: --test-native-mir-json-oracle is an exact test-only mode\n");
            return 1;
        }
        flags.test_native_mir_json_oracle = false;
        flags.dump_mir_json = true;
        if (!driver_self_host_mir_json_request_supported(&flags)) {
            fprintf(stderr,
                    "pgy: native MIR oracle options are outside the frozen test contract\n");
            return 1;
        }
        return driver_run_pipeline(&flags);
    }
    /* The copy report reads the installed self-host driver's ownership
     * verdict; the native pipeline has no such report, so the request is
     * refused there rather than compiled without it. */
    if (flags.report_copies) {
        const char *mode = driver_self_host_source_stdout_mode(&flags);
        if (mode == NULL || flags.native_pipeline
            || pgy_env_value_is_truthy(getenv("PGY_NATIVE_PIPELINE"))) {
            fprintf(stderr,
                    "pgy: --report-copies takes one source file and no other mode, on the installed self-host driver\n");
            return 1;
        }
        return driver_run_self_host_source_stdout(argv[0], mode, flags.source_path);
    }
    /* Every delegation below hands the compile to the installed self-host
     * driver. --native-pipeline is the one declared opt-out, checked before
     * any of them so it cannot be shadowed by a narrower predicate; bootstrap
     * scaffolding uses it because the driver it would delegate to is the
     * artifact being built; PGY_NATIVE_PIPELINE is the same per-harness opt-out
     * and both spellings land here; it is an opt-out, never a fallback. Unsupported
     * sources still fail closed inside the delegated path. See docs/152. */
    if (flags.native_pipeline
        || pgy_env_value_is_truthy(getenv("PGY_NATIVE_PIPELINE")))
        return driver_run_pipeline(&flags);
    if (flags.dump_mir) return driver_run_self_host_mir_diagnostic_request(argv[0], &flags);
    if (flags.dump_machine_manifest_json) {
        if (!driver_self_host_machine_manifest_request_supported(&flags)) {
            fprintf(stderr,
                    "pgy: --machine-manifest-json options are outside the installed self-host driver contract\n");
            return 1;
        }
        return driver_write_self_host_machine_manifest(argv[0]);
    }
    const char *source_stdout_mode = driver_self_host_source_stdout_mode(&flags);
    if (flags.dump_tokens || flags.dump_ast
        || flags.dump_capability_manifest || flags.dump_dir) {
        if (source_stdout_mode == NULL) {
            const char *option = flags.dump_tokens ? "--tokens" :
                (flags.dump_ast ? "--ast" : (flags.dump_capability_manifest
                    ? "--capability-manifest" : "--dir"));
            fprintf(stderr,
                    "pgy: %s options are outside the installed self-host driver contract\n",
                    option);
            return 1;
        }
        return driver_run_self_host_source_stdout(argv[0], source_stdout_mode, flags.source_path);
    }
    if (flags.dump_mir_json) {
        if (!driver_self_host_mir_json_request_supported(&flags)) {
            fprintf(stderr,
                    "pgy: --mir-json options are outside the installed self-host driver contract\n");
            return 1;
        }
        return driver_run_self_host_mir_json(argv[0], flags.source_path);
    }
    if (flags.emit_llvm_ir) {
        if (flags.output_path != NULL) {
            if (!driver_self_host_llvm_ir_file_request_supported(&flags)) {
                fprintf(stderr,
                        "pgy: --emit-llvm file options are outside the installed self-host driver contract\n");
                return 1;
            }
            return driver_publish_self_host_llvm_ir_file(argv[0],
                flags.source_path, flags.output_path, flags.diag_format == DIAG_FORMAT_JSON);
        }
        if (!driver_self_host_llvm_ir_stdout_request_supported(&flags)) {
            fprintf(stderr,
                    "pgy: --emit-llvm stdout options are outside the installed self-host driver contract\n");
            return 1;
        }
        return driver_write_self_host_llvm_ir_stdout(argv[0], flags.source_path,
            flags.diag_format == DIAG_FORMAT_JSON);
    }
    if (flags.emit_c_only) {
        if (flags.do_run
            || !driver_self_host_c_artifact_request_supported(&flags)) {
            fprintf(stderr,
                    "pgy: --emit-c options are outside the installed self-host driver contract\n");
            return 1;
        }
        return driver_run_self_host_c_emit_artifact(
            argv[0], flags.source_path, flags.output_path, flags.verbose, flags.diag_format == DIAG_FORMAT_JSON);
    }
    if (!driver_binary_output_prepare_for_target(&flags)) return 1;
    if (driver_plain_c_binary_target_requested(&flags)) {
        if (!driver_self_host_c_artifact_request_supported(&flags)) {
            fprintf(stderr,
                    "pgy: C compile options are outside the installed self-host driver contract\n");
            return 1;
        }
        return c_runner_execute_installed_self_host_c(
            argv[0], &flags, NULL);
    }
    if (driver_plain_llvm_binary_target_requested(&flags)) {
        if (!driver_self_host_llvm_artifact_request_supported(&flags)) {
            fprintf(stderr,
                    "pgy: LLVM compile options are outside the installed self-host driver contract\n");
            return 1;
        }
        return llvm_runner_execute_installed_self_host_llvm(
            argv[0], &flags, NULL);
    }
    return driver_emit_uninstalled_self_host_request_fail(&flags);
}
