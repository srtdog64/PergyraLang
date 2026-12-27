#!/usr/bin/env bash
# Owns the generic DRV-2 per-fixture pipeline steps: canonicalize, MIR
# consumption, graph negatives, source emission, and emitted-C compilation.
# Split from driver_rung2_machine_mir_parity_owner.sh by responsibility; that
# owner keeps machine-fixture classification and machine-fact verification.

pgy_selfhost_driver_rung2_canonicalize() {
    local machine_fixture="$1" driver_bin="$2" mode="$3" input_arg="$4"
    local output="$5"
    local -a command=("$driver_bin" "$mode" "$input_arg")
    if [[ "$machine_fixture" -eq 1 ]]; then
        command+=(--machine-manifest-json \
            "$DRIVER_RUNG2_MACHINE_MANIFEST_REL")
    fi
    if ! (cd "$ROOT_DIR" && "${command[@]}" | tr -d '\r' >"$output"); then
        echo "[self-host-parity:driver-rung2] MIR canonicalization failed: mode=$mode input=$input_arg" >&2
        cat "$output" >&2
        return 1
    fi
}

pgy_selfhost_driver_rung2_consume_mir() {
    local machine_fixture="$1" driver_bin="$2" input_arg="$3" output="$4"
    local error="$5"
    local -a command=("$driver_bin" --mir-json "$input_arg")
    if [[ "$machine_fixture" -eq 1 ]]; then
        command+=(--machine-manifest-json \
            "$DRIVER_RUNG2_MACHINE_MANIFEST_REL")
    fi
    (cd "$ROOT_DIR" && "${command[@]}" >"$output" 2>"$error")
}

pgy_selfhost_driver_rung2_verify_graph_negatives() {
    local machine_fixture="$1" backend="$2" base="$3" self_mir_json="$4"
    local driver_bin="$5"
    if [[ "$machine_fixture" -eq 1 ]]; then
        pgy_selfhost_verify_driver_rung2_mir_graph_negatives \
            "$backend" "$base" "$self_mir_json" "$driver_bin" \
            "$DRIVER_RUNG2_MACHINE_MANIFEST_REL"
    else
        pgy_selfhost_verify_driver_rung2_mir_graph_negatives \
            "$backend" "$base" "$self_mir_json" "$driver_bin"
    fi
    pgy_selfhost_verify_driver_rung2_defer_graph_negative \
        "$backend" "$base" "$self_mir_json" "$driver_bin"
}

pgy_selfhost_driver_rung2_emit_source() {
    local machine_fixture="$1" driver_bin="$2" fixture_rel="$3" output="$4"
    local error="$5"
    local -a command=("$driver_bin" "$fixture_rel" --emit-c-verified)
    if [[ "$machine_fixture" -eq 1 ]]; then
        command=("$driver_bin" "$fixture_rel" --machine-manifest-json \
            "$DRIVER_RUNG2_MACHINE_MANIFEST_REL")
    fi
    (cd "$ROOT_DIR" && "${command[@]}" >"$output" 2>"$error")
}

pgy_selfhost_driver_rung2_compile_emitted() {
    local machine_fixture="$1" actual="$2" output_bin="$3" log="$4"
    local -a command=("$CC" -x c -std=c11)
    local runtime_artifact="$machine_fixture"
    if pgy_selfhost_emitted_c_uses_runtime_headers "$actual"; then
        runtime_artifact=1
    fi
    if [[ "$runtime_artifact" -eq 1 ]]; then
        command+=("-I$ROOT_DIR/src" "-I$ROOT_DIR/src/runtime" -pthread)
    fi
    command+=("$actual" -o "$output_bin")
    if [[ "$machine_fixture" -eq 1 ]]; then
        command+=(-lm)
    fi
    "${command[@]}" >"$log" 2>&1
}

# The source path gives a program it claims whole to the general C emitter and
# any other program to the round trip. Its C is the text one of the two emits
# for the same MIR, and a general artifact prints what the oracle prints. The
# driver the LLVM leg builds takes no backend request, so the prebuilt driver
# answers for the general emitter.
pgy_selfhost_driver_rung2_verify_source_c() {
    local machine_fixture="$1" backend="$2" base="$3" driver_bin="$4"
    local self_mir_arg="$5" round_trip="$6" source_actual="$7"
    local label="driver-rung2:$backend:$base" stem="$BUILD_DIR/${base}_${backend}.source"
    cmp -s "$round_trip" "$source_actual" && return 0
    if ! (cd "$ROOT_DIR" && "${PREBUILT_DRIVER:-$driver_bin}" --mir-json-backend=c "$self_mir_arg" \
        -o "$(pgy_selfhost_path_relative_to_root "$stem.general.raw")") \
        >"$stem.general.log" 2>&1; then
        echo "[self-host-parity:$label] source C is not the round trip's, and the general emitter refused the MIR" >&2
        cat "$stem.general.log" >&2; diff "$round_trip" "$source_actual" | head -40 >&2
        exit 1
    fi
    tr -d '\r' <"$stem.general.raw" >"$stem.general.c"
    pgy_selfhost_compare_expected_text_artifact_file_with_owner \
        "$label:source-mir-c" "$BUILD_DIR" "$stem.general.c" "$source_actual" "emitted_c"
    if ! pgy_selfhost_driver_rung2_compile_emitted "$machine_fixture" \
        "$source_actual" "$stem.exe" "$stem.cc.log"; then
        echo "[self-host-parity:$label] source C compile failed" >&2
        cat "$stem.cc.log" >&2
        exit 1
    fi
    "$stem.exe" | tr -d '\r' >"$stem.run"
    pgy_selfhost_compare_expected_text_artifact_file_with_owner \
        "$label:source-run" "$BUILD_DIR" "$BUILD_DIR/${base}.oracle.run" "$stem.run" "run_output"
}
