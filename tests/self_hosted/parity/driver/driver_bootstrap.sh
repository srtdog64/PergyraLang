#!/usr/bin/env bash
# Integrated parser/codegen driver fixed-point gate.
#
# The codegen bootstrap is the seed producer and must run first. This runner
# consumes its Pergyra-built gen2 codegen through the typed source-artifact
# path, builds the shared driver pipeline, then proves the Pergyra producer
# matches the C oracle and gen2/gen3 consume that one Pergyra-owned MIR fact
# on the general C route: the C the installed driver is built from comes from
# the MIR alone.

set -euo pipefail

if ! command -v dirname >/dev/null 2>&1 \
    || ! command -v tr >/dev/null 2>&1 \
    || ! command -v pwd >/dev/null 2>&1; then
    PATH="/usr/bin:/bin:$PATH"
    export PATH
fi

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
source "$ROOT_DIR/tests/self_hosted/parity/llvm_leg_helpers.sh"
source "$ROOT_DIR/tests/self_hosted/parity/emitted_c_runtime_header_owner.sh"
source "$ROOT_DIR/tests/self_hosted/parity/driver/self_host_driver_fixed_point_receipt_owner.sh"
source "$ROOT_DIR/tests/self_hosted/parity/driver/self_host_fixed_point_profile_receipt_owner.sh"
source "$ROOT_DIR/tests/self_hosted/parity/driver/driver_bootstrap_part_receipt_owner.sh"
pgy_prepend_windows_runtime_paths

# CI runs the fixed point as three jobs
# (docs/truth/decisions/2026-11-11_native_oracle_emission_runs_in_its_own_job.md):
# `oracle` emits and compiles the native oracle driver, `seed` runs the
# Pergyra-built seed driver through gen3, and `join` runs the oracle driver
# and compares every oracle artifact with the seed's. `all` runs every step
# in one process, in the order a single job always ran them.
PART="${PGY_SELFHOST_DRIVER_BOOTSTRAP_PART:-all}"
case "$PART" in
    all|oracle|seed|join) ;;
    *) echo "[self-host-driver-bootstrap] unknown part: $PART" >&2; exit 2 ;;
esac
part_runs() { [[ "$PART" == all || "$PART" == "$1" ]]; }

PGY="${PGY_BIN:-$ROOT_DIR/bin/pgy}"
if [[ "$PGY" != *.exe ]] && pgy_binary_expects_windows_paths "${PGY}.exe"; then
    PGY="${PGY}.exe"
fi
if [[ ! -x "$PGY" ]]; then
    echo "[self-host-driver-bootstrap] missing compiler binary: $PGY" >&2
    exit 1
fi
pgy_reject_wsl_windows_pgy_parity_mix "self-host-driver-bootstrap" "$PGY"

CC="${PGY_SELFHOST_CC:-gcc}"
if ! command -v "$CC" >/dev/null 2>&1; then
    echo "[self-host-driver-bootstrap] missing C compiler on PATH: $CC" >&2
    exit 1
fi

CODEGEN_BUILD="${PGY_SELFHOST_CODEGEN_BUILD_DIR:-$ROOT_DIR/.tmp/self_hosted/codegen/bootstrap}"
BUILD_DIR="${PGY_SELFHOST_DRIVER_BUILD_DIR:-$ROOT_DIR/.tmp/self_hosted/driver/bootstrap}"
PATHS_FILE="$BUILD_DIR/driver_bootstrap_paths.txt"
CODEGEN_BIN="${PGY_SELFHOST_CODEGEN_SEED:-$CODEGEN_BUILD/gen2.exe}"
DRIVER_SEED_C="$BUILD_DIR/driver_seed.c"
DRIVER_SEED_C_RAW="$BUILD_DIR/driver_seed.c.raw"
mkdir -p "$BUILD_DIR"

pgy_selfhost_read_test_harness_manifest \
    "self-host-driver-bootstrap" \
    "$BUILD_DIR" \
    "codegen-bootstrap-paths" \
    "$PATHS_FILE"

paths=()
while IFS= read -r line; do
    [[ -n "$line" ]] || continue
    paths+=("$line")
done <"$PATHS_FILE"
if [[ "${#paths[@]}" -ne 9 ]]; then
    echo "[self-host-driver-bootstrap] TestHarness expected 9 paths, got ${#paths[@]}" >&2
    exit 1
fi

DRIVER_SOURCE="$ROOT_DIR/${paths[8]}"
SAMPLE_SOURCE="$ROOT_DIR/${paths[7]}"
# The oracle part runs only the native compiler; every other part names
# the codegen seed (the join through the profile receipt).
bootstrap_inputs=("$DRIVER_SOURCE" "$SAMPLE_SOURCE")
[[ "$PART" == oracle ]] || bootstrap_inputs+=("$CODEGEN_BIN")
for path in "${bootstrap_inputs[@]}"; do
    if [[ ! -f "$path" ]]; then
        echo "[self-host-driver-bootstrap] missing bootstrap input: $path" >&2
        exit 1
    fi
done
# The seed binaries come from a PREVIOUS codegen-bootstrap run via the shared
# .tmp cache, which survives host switches. A WSL run leaves ELF executables
# behind, and a later Windows run then dies mid-gate with "Exec format error"
# -- or worse, the mismatch is read as compiler drift. Existence is not
# enough; the seed must be runnable on THIS host, else the fix is a reseed.
for seed_bin in "$CODEGEN_BIN"; do
    [[ "$PART" != oracle ]] || break
    if ! pgy_binary_is_runnable_here "$seed_bin"; then
        echo "[self-host-driver-bootstrap] seed binary is not runnable on this host: $seed_bin" >&2
        echo "[self-host-driver-bootstrap] it was likely produced on another platform (WSL<->Windows .tmp reuse)" >&2
        echo "[self-host-driver-bootstrap] rerun: make self-host-codegen-bootstrap-seed-test-smoke" >&2
        exit 1
    fi
done

driver_bootstrap_heartbeat_pid=""
driver_bootstrap_stop_heartbeat() {
    if [[ -n "$driver_bootstrap_heartbeat_pid" ]]; then
        kill "$driver_bootstrap_heartbeat_pid" 2>/dev/null || true
        wait "$driver_bootstrap_heartbeat_pid" 2>/dev/null || true
    fi
}
trap driver_bootstrap_stop_heartbeat EXIT
(
    while sleep 60; do
        echo "[self-host-driver-bootstrap] still running"
    done
) &
driver_bootstrap_heartbeat_pid=$!

compile_c() {
    local label="$1"
    local source="$2"
    local output="$3"
    local log="$BUILD_DIR/${label}.compile.log"
    pgy_selfhost_select_emitted_c_compile_profile
    local -a compile_command=("$CC" -x c -std=c11 ${PGY_SELFHOST_EMITTED_C_COMPILE_FLAGS[@]} "$source")
    if pgy_selfhost_emitted_c_uses_runtime_headers "$source"; then
        compile_command+=("-I$ROOT_DIR/src" "-I$ROOT_DIR/src/runtime" -pthread)
    fi
    compile_command+=(-o "$output")

    echo "[self-host-driver-bootstrap] compiling $label"
    if ! pgy_selfhost_fixed_point_profile_run "${label}_compile" host_c_compile "${compile_command[@]}" >"$log" 2>&1; then
        echo "[self-host-driver-bootstrap] $label C compile failed" >&2
        tail -c 65536 "$log" >&2 || true
        exit 1
    fi
}

run_driver_to_file() {
    local label="$1"
    local bin="$2"
    local source="$3"
    local output="$4"
    local stdout="$BUILD_DIR/${label}.out"
    local stderr="$BUILD_DIR/${label}.err"
    local source_rel
    local output_rel

    source_rel="$(pgy_selfhost_path_relative_to_root "$source")"
    output_rel="$(pgy_selfhost_path_relative_to_root "$output")"
    rm -f "$output"
    echo "[self-host-driver-bootstrap] running $label"
    if ! pgy_selfhost_fixed_point_profile_run_to_files "$ROOT_DIR" "$label" driver_execution "$stdout" "$stderr" \
        "$bin" --emit-c-artifact-verified "$source_rel" "$output_rel"; then
        echo "[self-host-driver-bootstrap] $label failed for $source_rel" >&2
        cat "$stdout" "$stderr" >&2 || true
        exit 1
    fi
    if [[ ! -s "$output" ]]; then
        echo "[self-host-driver-bootstrap] $label emitted no artifact" >&2
        exit 1
    fi
}
run_driver_mode_to_file() {
    local label="$1"
    local bin="$2"
    local mode="$3"
    local input="$4"
    local output="$5"; shift 5; local -a extra_args=("$@")
    local stdout="$BUILD_DIR/${label}.out"
    local stderr="$BUILD_DIR/${label}.err"
    local input_rel
    local output_rel
    input_rel="$(pgy_selfhost_path_relative_to_root "$input")"
    output_rel="$(pgy_selfhost_path_relative_to_root "$output")"
    rm -f "$output"
    echo "[self-host-driver-bootstrap] running $label"
    if ! pgy_selfhost_fixed_point_profile_run_to_files "$ROOT_DIR" "$label" driver_execution "$stdout" "$stderr" \
        "$bin" "$mode" "$input_rel" "${extra_args[@]}" -o "$output_rel"; then
        echo "[self-host-driver-bootstrap] $label failed for $input_rel" >&2
        cat "$stdout" "$stderr" >&2 || true
        exit 1
    fi
    if [[ ! -s "$output" ]]; then
        echo "[self-host-driver-bootstrap] $label emitted no artifact" >&2
        exit 1
    fi
}
FULL_FIXPOINT="${PGY_SELFHOST_DRIVER_FULL_FIXPOINT:-0}"
PROFILE_RECEIPT="${PGY_SELFHOST_FIXED_POINT_PROFILE_RECEIPT:-$BUILD_DIR/driver.fixed-point.profile.receipt}"
ORACLE_PART_RECEIPT="$BUILD_DIR/driver_oracle.part.receipt"
[[ "$FULL_FIXPOINT" != "1" ]] || pgy_selfhost_fixed_point_profile_begin \
    "$BUILD_DIR" "$PROFILE_RECEIPT"
driver_rel="$(pgy_selfhost_path_relative_to_root "$DRIVER_SOURCE")"
if part_runs seed; then
    echo "[self-host-driver-bootstrap] emitting integrated driver seed"
    rm -f "$DRIVER_SEED_C_RAW" "$DRIVER_SEED_C"
    if ! pgy_selfhost_fixed_point_profile_run_to_files "$ROOT_DIR" driver_seed_emit self_codegen_source_emit \
        "$DRIVER_SEED_C_RAW" "$BUILD_DIR/seed_emit.err" "$CODEGEN_BIN" --source "$driver_rel"; then
        echo "[self-host-driver-bootstrap] Pergyra-built codegen failed to emit driver seed" >&2
        tail -c 65536 "$DRIVER_SEED_C_RAW" >&2 || true
        cat "$BUILD_DIR/seed_emit.err" >&2 || true
        exit 1
    fi
    if ! tr -d '\r' <"$DRIVER_SEED_C_RAW" >"$DRIVER_SEED_C"; then
        echo "[self-host-driver-bootstrap] driver seed C normalization failed" >&2
        exit 1
    fi
    rm -f "$DRIVER_SEED_C_RAW"
    if grep -q '^CODEGEN ERROR' "$DRIVER_SEED_C"; then
        echo "[self-host-driver-bootstrap] integrated driver is outside the codegen subset" >&2
        grep '^CODEGEN ERROR' "$DRIVER_SEED_C" | head -3 >&2
        exit 1
    fi
    compile_c "driver_seed" "$DRIVER_SEED_C" "$BUILD_DIR/driver_seed.exe"
fi
if part_runs oracle; then
    echo "[self-host-driver-bootstrap] emitting native oracle C"
    # Keep native compilation and host C compilation in separate lifetimes.
    rm -f "$BUILD_DIR/driver_oracle.c"
    if ! (cd "$ROOT_DIR" && pgy_selfhost_fixed_point_profile_run "driver_oracle_emit" native_source_emit \
        "$PGY" "$(pgy_path_for_compiler "$PGY" "$DRIVER_SOURCE")" \
        --native-pipeline \
        --emit-c -o "$(pgy_path_for_compiler "$PGY" "$BUILD_DIR/driver_oracle.c")" \
        >"$BUILD_DIR/driver_oracle.emit.log" 2>&1); then
        echo "[self-host-driver-bootstrap] oracle driver C emission failed" >&2
        tail -c 65536 "$BUILD_DIR/driver_oracle.emit.log" >&2 || true
        exit 1
    fi
    [[ -s "$BUILD_DIR/driver_oracle.c" ]] || { echo "[self-host-driver-bootstrap] oracle emitted no C" >&2; exit 1; }
    compile_c "driver_oracle" "$BUILD_DIR/driver_oracle.c" "$BUILD_DIR/driver_oracle.exe"
fi
if [[ "$PART" == oracle ]]; then
    pgy_selfhost_driver_oracle_part_write "$ROOT_DIR" "$PGY" "$CC" \
        "$BUILD_DIR/driver_oracle.c" "$BUILD_DIR/driver_oracle.exe" \
        "$ORACLE_PART_RECEIPT" || exit 1
    if [[ "$FULL_FIXPOINT" == "1" ]]; then
        pgy_selfhost_driver_part_save_profile_rows oracle "$PROFILE_RECEIPT" || exit 1
    fi
    echo "[self-host-driver-bootstrap] oracle part ok: $(wc -l < "$BUILD_DIR/driver_oracle.c") lines of native oracle C"
    exit 0
fi
if [[ "$PART" == join ]]; then
    pgy_selfhost_driver_oracle_part_validate "$ROOT_DIR" "$PGY" "$CC" \
        "$BUILD_DIR/driver_oracle.c" "$BUILD_DIR/driver_oracle.exe" \
        "$ORACLE_PART_RECEIPT" || exit 1
    for seed_output in sample_self.c bounded_seed.mir.json bounded_seed.c; do
        [[ -s "$BUILD_DIR/$seed_output" ]] || {
            echo "[self-host-driver-bootstrap] join is missing the seed part's $seed_output" >&2
            exit 1
        }
    done
fi
if part_runs seed; then
    run_driver_to_file "sample_self" "$BUILD_DIR/driver_seed.exe" "$SAMPLE_SOURCE" "$BUILD_DIR/sample_self.c"
fi
if part_runs join; then
    run_driver_to_file "sample_oracle" "$BUILD_DIR/driver_oracle.exe" "$SAMPLE_SOURCE" "$BUILD_DIR/sample_oracle.c"
    pgy_selfhost_compare_expected_text_artifact_file_with_owner \
        "self-host-driver-bootstrap:sample" \
        "$BUILD_DIR" \
        "$BUILD_DIR/sample_oracle.c" \
        "$BUILD_DIR/sample_self.c" \
        "emitted_c"
fi
if part_runs seed; then
    run_driver_mode_to_file \
        "bounded_mir_seed" \
        "$BUILD_DIR/driver_seed.exe" \
        "--emit-mir-json-verified" \
        "$SAMPLE_SOURCE" \
        "$BUILD_DIR/bounded_seed.mir.json"
fi
if part_runs join; then
    run_driver_mode_to_file \
        "bounded_mir_oracle" \
        "$BUILD_DIR/driver_oracle.exe" \
        "--emit-mir-json-verified" \
        "$SAMPLE_SOURCE" \
        "$BUILD_DIR/bounded_oracle.mir.json"
    pgy_selfhost_compare_expected_text_artifact_file_with_owner \
        "self-host-driver-bootstrap:bounded-mir-producer" \
        "$BUILD_DIR" \
        "$BUILD_DIR/bounded_oracle.mir.json" \
        "$BUILD_DIR/bounded_seed.mir.json" \
        "mir_json"
fi
if part_runs seed; then
    run_driver_mode_to_file \
        "bounded_seed" \
        "$BUILD_DIR/driver_seed.exe" \
        "--mir-json" \
        "$BUILD_DIR/bounded_seed.mir.json" \
        "$BUILD_DIR/bounded_seed.c"
fi
if part_runs join; then
    run_driver_mode_to_file \
        "bounded_oracle" \
        "$BUILD_DIR/driver_oracle.exe" \
        "--mir-json" \
        "$BUILD_DIR/bounded_seed.mir.json" \
        "$BUILD_DIR/bounded_oracle.c"
    pgy_selfhost_compare_expected_text_artifact_file_with_owner \
        "self-host-driver-bootstrap:bounded-mir-consumer" \
        "$BUILD_DIR" \
        "$BUILD_DIR/bounded_oracle.c" \
        "$BUILD_DIR/bounded_seed.c" \
        "emitted_c"
    echo "[self-host-driver-bootstrap] integrated seed bounded MIR consumer parity ok"
fi

if [[ "$FULL_FIXPOINT" != "1" ]]; then
    echo "[self-host-driver-bootstrap] bounded integrated bootstrap ok ($PART); full stage2/gen3 fixed point is explicit"
    exit 0
fi

# The complete-source MIR starts from the Pergyra-built seed. The native driver
# emits oracle evidence only; both artifacts must match. In the split jobs gen2
# consumes the seed MIR before the join compares it; the join's refusal still
# fails the fixed point.
if part_runs seed; then
    run_driver_mode_to_file \
        "full_mir_seed" "$BUILD_DIR/driver_seed.exe" \
        "--emit-mir-json-verified" \
        "$DRIVER_SOURCE" \
        "$BUILD_DIR/driver_source.mir.json" "--pressure-owned-full-fixpoint"
fi
if part_runs join; then
    [[ -s "$BUILD_DIR/driver_source.mir.json" ]] || {
        echo "[self-host-driver-bootstrap] join is missing the seed part's full-source MIR" >&2
        exit 1
    }
    run_driver_mode_to_file \
        "full_mir_oracle" "$BUILD_DIR/driver_oracle.exe" \
        "--emit-mir-json-verified" \
        "$DRIVER_SOURCE" \
        "$BUILD_DIR/driver_source.oracle.mir.json" "--pressure-owned-full-fixpoint"
    pgy_selfhost_compare_expected_text_artifact_file_with_owner \
        "self-host-driver-bootstrap:full-mir-producer" "$BUILD_DIR" \
        "$BUILD_DIR/driver_source.oracle.mir.json" \
        "$BUILD_DIR/driver_source.mir.json" "mir_json"
fi
if part_runs seed; then
    run_driver_mode_to_file \
        "gen2_emit" "$BUILD_DIR/driver_seed.exe" "--mir-json-backend=c" \
        "$BUILD_DIR/driver_source.mir.json" \
        "$BUILD_DIR/driver_gen2.c"
    compile_c "driver_gen2" "$BUILD_DIR/driver_gen2.c" "$BUILD_DIR/driver_gen2.exe"
    run_driver_mode_to_file \
        "bounded_gen2" "$BUILD_DIR/driver_gen2.exe" "--mir-json" \
        "$BUILD_DIR/bounded_seed.mir.json" \
        "$BUILD_DIR/bounded_gen2.c"
    pgy_selfhost_compare_expected_text_artifact_file_with_owner \
        "self-host-driver-bootstrap:generated-bounded-preflight" "$BUILD_DIR" \
        "$BUILD_DIR/bounded_seed.c" \
        "$BUILD_DIR/bounded_gen2.c" "emitted_c"
    echo "[self-host-driver-bootstrap] generated driver bounded MIR preflight ok"

    run_driver_mode_to_file \
        "gen3_emit" "$BUILD_DIR/driver_gen2.exe" "--mir-json-backend=c" \
        "$BUILD_DIR/driver_source.mir.json" \
        "$BUILD_DIR/driver_gen3.c"
    pgy_selfhost_compare_expected_text_artifact_file_with_owner \
        "self-host-driver-bootstrap:fixpoint" "$BUILD_DIR" \
        "$BUILD_DIR/driver_gen2.c" \
        "$BUILD_DIR/driver_gen3.c" "emitted_c"

    pgy_selfhost_driver_write_fixed_point_receipt "$ROOT_DIR" "$CODEGEN_BIN" "$BUILD_DIR/driver_gen2.c" "$BUILD_DIR/driver_gen3.c" "$BUILD_DIR/driver_gen2.exe" "$BUILD_DIR/driver_gen2.fixed-point.receipt"
fi
if [[ "$PART" == seed ]]; then
    pgy_selfhost_driver_part_save_profile_rows seed "$PROFILE_RECEIPT" || exit 1
    echo "[self-host-driver-bootstrap] seed part ok: gen2 == gen3 ($(wc -l < "$BUILD_DIR/driver_gen2.c") lines); the join compares the oracle"
    exit 0
fi
if [[ "$PART" == join ]]; then
    pgy_selfhost_driver_validate_fixed_point_receipt "$ROOT_DIR" "$CODEGEN_BIN" \
        "$BUILD_DIR/driver_gen2.c" "$BUILD_DIR/driver_gen3.c" "$BUILD_DIR/driver_gen2.exe" \
        "$BUILD_DIR/driver_gen2.fixed-point.receipt" || exit 1
    pgy_selfhost_driver_part_merge_profile_rows "$PROFILE_RECEIPT" oracle seed || exit 1
fi
pgy_selfhost_fixed_point_profile_finish "$ROOT_DIR" "$PGY" "$CODEGEN_BIN" "$CC" "$DRIVER_SOURCE" \
    "$BUILD_DIR/driver_gen2.fixed-point.receipt" "$DRIVER_SEED_C" "$BUILD_DIR/driver_oracle.c" "$BUILD_DIR/driver_source.mir.json" \
    "$BUILD_DIR/driver_source.oracle.mir.json" "$BUILD_DIR/driver_gen2.c" "$BUILD_DIR/driver_gen3.c" "$BUILD_DIR/driver_gen2.exe"
echo "[self-host-driver-bootstrap] integrated MIR-consumer fixpoint ok: gen2 == gen3 ($(wc -l < "$BUILD_DIR/driver_gen2.c") lines)"
