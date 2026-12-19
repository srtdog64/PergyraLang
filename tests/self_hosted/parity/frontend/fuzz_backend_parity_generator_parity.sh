#!/usr/bin/env bash
# Pergyra-origin backend parity fuzz smoke.
#
# The generator is written in Pergyra. This script is only the driver:
#   1. compile the generator through C;
#   2. when LLVM is available, compile it through LLVM too;
#   3. assert both generator binaries emit the same manifest and sources;
#   4. optionally compile/run generated cases on four legs -- the native
#      pipeline and the installed self-host driver (the default route), each
#      on C and LLVM -- and compare observable stdout/stderr/exit;
#   5. with the oracle on Linux, also build the C that the native and the
#      default route emit under ASan and UBSan and require the same run.
#
# Every compile goes through the default route unless the leg names the
# native pipeline, so the generator itself is compiled by the self-host
# driver on C and LLVM.

set -euo pipefail

if ! command -v dirname >/dev/null 2>&1 \
    || ! command -v pwd >/dev/null 2>&1; then
    PATH="/usr/bin:/bin:$PATH"
    export PATH
fi

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
source "$ROOT_DIR/tests/self_hosted/parity/llvm_leg_helpers.sh"
pgy_prepend_windows_runtime_paths

PGY="${PGY_BIN:-$ROOT_DIR/bin/pgy}"
PGY="$(pgy_path_for_bash_tool "$PGY")"
if [[ "$PGY" != *.exe ]] && pgy_binary_expects_windows_paths "${PGY}.exe"; then
    PGY="${PGY}.exe"
fi
PGY_EXPLICIT=0
[[ -n "${PGY_BIN:-}" ]] && PGY_EXPLICIT=1

if [[ ! -x "$PGY" ]]; then
    if [[ "$PGY_EXPLICIT" -eq 0 ]]; then
        echo "[self-host-parity:fuzz-generator] SKIP missing compiler binary: $PGY"
        exit 0
    fi
    echo "[self-host-parity:fuzz-generator] missing compiler binary: $PGY" >&2
    exit 1
fi
pgy_reject_wsl_windows_pgy_parity_mix "self-host-parity:fuzz-generator" "$PGY"

SEED="${PGY_FUZZ_SEED:-1001}"
COUNT="${PGY_FUZZ_COUNT:-8}"
RUN_ORACLE="${PGY_FUZZ_BACKEND_RUN_ORACLE:-0}"
RUN_TIMEOUT_SECONDS="${PGY_FUZZ_RUN_TIMEOUT_SECONDS:-30}"
LEGS=(native-c native-llvm default-c default-llvm)
# Sanitizer legs run by default on Linux; MinGW ships no libasan. Leak
# detection stays off: both C routes still leak intermediate Strings (the
# Concat and ToString results inside Log(Concat(.., ToString(..)))), and
# LeakSanitizer drops buffered stdout when it reports.
SANITIZE="${PGY_FUZZ_SANITIZE:-}"
if [[ -z "$SANITIZE" ]]; then
    case "$(uname -s 2>/dev/null || echo unknown)" in
        Linux) SANITIZE=1 ;;
        *) SANITIZE=0 ;;
    esac
fi
SANITIZE_CC="${PGY_FUZZ_SANITIZE_CC:-gcc}"

WORK_ROOT="$ROOT_DIR/.tmp/self_hosted"
mkdir -p "$WORK_ROOT"
HARNESS_PATHS_DIR="$WORK_ROOT/fuzz_backend_generator_paths"
HARNESS_PATHS_FILE="$HARNESS_PATHS_DIR/fuzz_backend_generator_harness_paths.txt"
mkdir -p "$HARNESS_PATHS_DIR"
pgy_selfhost_read_test_harness_manifest \
    "self-host-parity:fuzz-generator" \
    "$HARNESS_PATHS_DIR" \
    "fuzz-backend-generator-paths" \
    "$HARNESS_PATHS_FILE"

harness_paths=()
while IFS= read -r line; do
    [[ -n "$line" ]] || continue
    harness_paths+=("$line")
done <"$HARNESS_PATHS_FILE"
if [[ "${#harness_paths[@]}" -ne 1 ]]; then
    echo "[self-host-parity:fuzz-generator] TestHarness manifest expected 1 path, got ${#harness_paths[@]}" >&2
    exit 1
fi

TOOL_SOURCE="$ROOT_DIR/${harness_paths[0]}"
if [[ ! -f "$TOOL_SOURCE" ]]; then
    echo "[self-host-parity:fuzz-generator] missing generator source: $TOOL_SOURCE" >&2
    exit 1
fi

WORK_DIR="$(mktemp -d "$WORK_ROOT/fuzz_backend_parity.XXXXXX")"
WORK_REL="${WORK_DIR#"$ROOT_DIR"/}"

cleanup() {
    local rc=$?
    if [[ "$rc" -eq 0 && "${PGY_FUZZ_KEEP_DIR:-0}" != "1" ]]; then
        rm -rf "$WORK_DIR"
    else
        echo "[self-host-parity:fuzz-generator] preserved work dir: $WORK_DIR" >&2
    fi
}
trap cleanup EXIT

resolve_native_bin() {
    local path="$1"
    if [[ -x "$path" ]]; then
        printf '%s\n' "$path"
    elif [[ "$path" != *.exe && -x "${path}.exe" ]]; then
        printf '%s.exe\n' "$path"
    else
        printf '%s\n' "$path"
    fi
}

run_native_capture() {
    local cwd="$1"
    local out="$2"
    local err="$3"
    local bin="$4"
    shift 4

    local use_windows_bridge=0
    case "$(uname -s 2>/dev/null || echo unknown)" in
        MINGW*|MSYS*|CYGWIN*)
            if pgy_binary_expects_windows_paths "$bin" \
                && command -v cmd.exe >/dev/null 2>&1; then
                use_windows_bridge=1
            fi
            ;;
    esac

    if [[ "$use_windows_bridge" -eq 0 ]] && pgy_binary_is_runnable_here "$bin"; then
        if command -v timeout >/dev/null 2>&1; then
            (cd "$cwd" && timeout "$RUN_TIMEOUT_SECONDS"s "$bin" "$@" >"$out" 2>"$err")
        else
            (cd "$cwd" && "$bin" "$@" >"$out" 2>"$err")
        fi
        return $?
    fi

    case "$(uname -s 2>/dev/null || echo unknown)" in
        MINGW*|MSYS*|CYGWIN*) ;;
        *) return 127 ;;
    esac
    command -v cmd.exe >/dev/null 2>&1 || return 127

    local cwd_native
    local bin_native
    local out_native
    local err_native
    local args_cmd=""
    local arg

    cwd_native="$(pgy_path_for_windows_tool "$cwd")"
    bin_native="$(pgy_path_for_windows_tool "$bin")"
    out_native="$(pgy_path_for_windows_tool "$out")"
    err_native="$(pgy_path_for_windows_tool "$err")"
    for arg in "$@"; do
        local escaped_arg="${arg//\"/\\\"}"
        args_cmd="${args_cmd} \"${escaped_arg}\""
    done

    cmd.exe //d //c "cd /d \"${cwd_native}\" && \"${bin_native}\"${args_cmd} > \"${out_native}\" 2> \"${err_native}\""
}

# compile_leg SOURCE LEG OUT LOG [--emit-c]: a native-* leg runs the
# in-process native pipeline, a default-* leg the installed self-host driver.
compile_leg() {
    local source="$1"
    local leg="$2"
    local out="$3"
    local log="$4"
    shift 4
    local route=()

    [[ "$leg" == native-* ]] && route=(--native-pipeline)
    (cd "$ROOT_DIR" && "$PGY" \
        "$(pgy_path_for_compiler "$PGY" "$source")" \
        ${route[@]+"${route[@]}"} --backend="${leg#*-}" "$@" \
        -o "$(pgy_path_for_compiler "$PGY" "$out")") >"$log" 2>&1
}

assert_file_equal() {
    local label="$1"
    local left="$2"
    local right="$3"

    pgy_selfhost_compare_expected_text_artifact_file_with_owner \
        "self-host-parity:fuzz-generator:$label" \
        "$WORK_DIR" \
        "$left" \
        "$right" \
        "emitted_self_hosted"
}

normalize_output() {
    local input="$1"
    local output="$2"
    tr -d '\r' <"$input" >"$output"
}

run_generator() {
    local label="$1"
    local bin="$2"
    local corpus_rel="$3"
    local stdout_file="$4"
    local stderr_file="$5"
    local rc

    mkdir -p "$ROOT_DIR/$corpus_rel"
    set +e
    run_native_capture "$ROOT_DIR" "$stdout_file" "$stderr_file" "$bin" \
        "$SEED" "$COUNT" "$corpus_rel"
    rc=$?
    set -e
    if [[ "$rc" -ne 0 ]]; then
        echo "[self-host-parity:fuzz-generator] $label generator failed rc=$rc" >&2
        cat "$stdout_file" "$stderr_file" >&2
        exit 1
    fi
    if ! grep -Fq '"schema":"pgy.selfhost.backend-parity-fuzz-generator.v1"' "$stdout_file" \
        || ! grep -Fq '"ok":true' "$stdout_file"; then
        echo "[self-host-parity:fuzz-generator] $label generator schema/ok missing" >&2
        cat "$stdout_file" >&2
        exit 1
    fi
}

# run_backend_case INDEX SOURCE: every leg compiles the case, exits 0 and
# prints what the native C leg prints.
run_backend_case() {
    local index="$1"
    local source="$2"
    local case_base="$WORK_DIR/case_${index}"
    local leg
    local bin
    local rc

    for leg in "${LEGS[@]}"; do
        bin="$case_base.$leg.bin"
        if ! compile_leg "$source" "$leg" "$bin" "$case_base.$leg.compile.log"; then
            echo "[self-host-parity:fuzz-generator] generated case $index failed $leg compile" >&2
            cat "$case_base.$leg.compile.log" >&2
            exit 1
        fi
        bin="$(resolve_native_bin "$bin")"
        set +e
        run_native_capture "$ROOT_DIR" "$case_base.$leg.stdout" "$case_base.$leg.stderr" "$bin"
        rc=$?
        set -e
        if [[ "$rc" -ne 0 ]]; then
            echo "[self-host-parity:fuzz-generator] generated case $index $leg exited rc=$rc" >&2
            cat "$case_base.$leg.stdout" "$case_base.$leg.stderr" >&2 || true
            exit 1
        fi
        normalize_output "$case_base.$leg.stdout" "$case_base.$leg.stdout.norm"
        normalize_output "$case_base.$leg.stderr" "$case_base.$leg.stderr.norm"
        [[ "$leg" == native-c ]] && continue
        assert_file_equal "generated case $index $leg stdout" \
            "$case_base.native-c.stdout.norm" "$case_base.$leg.stdout.norm"
        assert_file_equal "generated case $index $leg stderr" \
            "$case_base.native-c.stderr.norm" "$case_base.$leg.stderr.norm"
    done
    [[ "$SANITIZE" == "1" ]] || return 0
    for leg in native-c default-c; do
        run_sanitized_leg "$index" "$source" "$leg"
    done
}

# run_sanitized_leg INDEX SOURCE LEG: the C that LEG emits, built with ASan
# and UBSan under the emitted-C arithmetic flags, exits 0 and prints what the
# native C leg prints.
run_sanitized_leg() {
    local index="$1"
    local source="$2"
    local leg="$3"
    local base="$WORK_DIR/case_${index}.$leg.san"
    local rc

    if ! compile_leg "$source" "$leg" "$base.c" "$base.emit.log" --emit-c; then
        echo "[self-host-parity:fuzz-generator] generated case $index $leg did not emit C" >&2
        cat "$base.emit.log" >&2
        exit 1
    fi
    if ! (cd "$ROOT_DIR" && "$SANITIZE_CC" -x c -std=c11 -O1 -g -fno-omit-frame-pointer \
            -fsanitize=address,undefined -fno-sanitize-recover=undefined \
            -fwrapv -fno-strict-aliasing -D_POSIX_C_SOURCE=200809L -D_XOPEN_SOURCE=700 \
            -Isrc -Isrc/runtime -pthread "$base.c" -o "$base.bin" -lm) >"$base.cc.log" 2>&1; then
        echo "[self-host-parity:fuzz-generator] generated case $index $leg C did not build with ASan+UBSan" >&2
        cat "$base.cc.log" >&2
        exit 1
    fi
    set +e
    (export ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1
     run_native_capture "$ROOT_DIR" "$base.stdout" "$base.stderr" "$base.bin")
    rc=$?
    set -e
    if [[ "$rc" -ne 0 ]]; then
        echo "[self-host-parity:fuzz-generator] generated case $index $leg failed under ASan+UBSan rc=$rc" >&2
        cat "$base.stderr" >&2 || true
        exit 1
    fi
    normalize_output "$base.stdout" "$base.stdout.norm"
    assert_file_equal "generated case $index $leg sanitized stdout" \
        "$WORK_DIR/case_${index}.native-c.stdout.norm" "$base.stdout.norm"
}

C_GEN="$WORK_DIR/backend_parity_generator_c"
LLVM_GEN="$WORK_DIR/backend_parity_generator_llvm"

if ! compile_leg "$TOOL_SOURCE" default-c "$C_GEN" "$WORK_DIR/generator_c.compile.log"; then
    echo "[self-host-parity:fuzz-generator] C generator compile failed" >&2
    cat "$WORK_DIR/generator_c.compile.log" >&2
    exit 1
fi
C_GEN="$(resolve_native_bin "$C_GEN")"

LLVM_AVAILABLE=1
if ! compile_leg "$TOOL_SOURCE" default-llvm "$LLVM_GEN" "$WORK_DIR/generator_llvm.compile.log"; then
    LLVM_AVAILABLE=0
fi

C_CORPUS_REL="$WORK_REL/corpus_c"
run_generator "c" "$C_GEN" "$C_CORPUS_REL" \
    "$WORK_DIR/generator_c.stdout" "$WORK_DIR/generator_c.stderr"

if [[ "$LLVM_AVAILABLE" -eq 0 ]]; then
    echo "[self-host-parity:fuzz-generator] SKIP LLVM leg unavailable; C generator ok (seed=$SEED count=$COUNT)"
    exit 0
fi

LLVM_GEN="$(resolve_native_bin "$LLVM_GEN")"
LLVM_CORPUS_REL="$WORK_REL/corpus_llvm"
run_generator "llvm" "$LLVM_GEN" "$LLVM_CORPUS_REL" \
    "$WORK_DIR/generator_llvm.stdout" "$WORK_DIR/generator_llvm.stderr"

assert_file_equal "generator stdout" "$WORK_DIR/generator_c.stdout" "$WORK_DIR/generator_llvm.stdout"
assert_file_equal "generator stderr" "$WORK_DIR/generator_c.stderr" "$WORK_DIR/generator_llvm.stderr"
assert_file_equal "manifest" \
    "$ROOT_DIR/$C_CORPUS_REL/manifest.jsonl" \
    "$ROOT_DIR/$LLVM_CORPUS_REL/manifest.jsonl"

for ((i = 0; i < COUNT; i++)); do
    assert_file_equal "generated f${i}.pgy" \
        "$ROOT_DIR/$C_CORPUS_REL/f${i}.pgy" \
        "$ROOT_DIR/$LLVM_CORPUS_REL/f${i}.pgy"
done

if [[ "$RUN_ORACLE" == "1" ]]; then
    for ((i = 0; i < COUNT; i++)); do
        run_backend_case "$i" "$ROOT_DIR/$C_CORPUS_REL/f${i}.pgy"
    done
    sanitized="ASan+UBSan native/default C"
    [[ "$SANITIZE" == "1" ]] || sanitized="sanitizer legs off (PGY_FUZZ_SANITIZE=$SANITIZE)"
    echo "[self-host-parity:fuzz-generator] generator + generated oracle ok on native/default C/LLVM, $sanitized (seed=$SEED count=$COUNT)"
else
    echo "[self-host-parity:fuzz-generator] generator parity ok (seed=$SEED count=$COUNT)"
fi
