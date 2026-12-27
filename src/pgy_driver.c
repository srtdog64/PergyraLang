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
#include "compiler/driver_option_owner.h"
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
    DriverFlags flags = driver_parse_args(argc, argv);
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
