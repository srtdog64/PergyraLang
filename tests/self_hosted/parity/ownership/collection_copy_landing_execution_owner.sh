#!/usr/bin/env bash
# Copy-landed collection fixtures are runtime positives (decision
# 2026-10-23): each compiles on native and the default C route and prints its
# declared output and status with no ASan or UBSan error. LeakSanitizer is
# on: each program's leak is listed with its exact size and any other leak
# fails. Default LLVM runs eleven of them the same way; the other four are
# refused by the direct MIR sharing guard because the self-host front end
# lands no Clone for them (the record hand-off gap), and this gate fails if
# one of them is admitted so that it moves to the runtime rows. The
# original-index variants read the element the landed Clone kept out of
# range, so every route stops at the index check.
set -euo pipefail
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
source "$ROOT_DIR/tests/self_hosted/parity/linked_runtime_compile_profile_owner.sh"
pgy_selfhost_select_linked_runtime_compile_profile
pgy_prepend_windows_runtime_paths

LABEL="collection-copy-landing-execution"
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
CC="${PGY_SELFHOST_CC:-gcc}"
CLANG="${PGY_SELFHOST_CLANG:-clang}"
FIXTURES="tests/self_hosted/parity/fixture/collection_field_lifetime"
WORK_REL=".tmp/self_hosted/collection_copy_landing_execution"
WORK_DIR="$ROOT_DIR/$WORK_REL"

fail() { echo "[$LABEL] $*" >&2; exit 1; }
pgy_require_runnable_binary_here "$LABEL" "$PGY" || exit 1
pgy_require_runnable_binary_here "$LABEL" "$DRIVER" || exit 1
command -v "$CC" >/dev/null 2>&1 || fail "missing C compiler: $CC"
command -v "$CLANG" >/dev/null 2>&1 || fail "missing LLVM compiler: $CLANG"
mkdir -p "$WORK_DIR"
rm -rf "${WORK_DIR:?}"/*
runtime_object="$WORK_DIR/pgy-runtime-lib.o"
"$CLANG" "${PGY_SELFHOST_RUNTIME_C_COMPILE_FLAGS[@]}" -I"$ROOT_DIR/src" -I"$ROOT_DIR/src/runtime" \
    -c "$ROOT_DIR/src/runtime/pgy_runtime_lib.c" -o "$runtime_object" >"$WORK_DIR/runtime.log" 2>&1 ||
    { cat "$WORK_DIR/runtime.log" >&2; fail "runtime object did not compile"; }

# name|status|stdout lines joined by '/'|default C leak|default LLVM leak, or
# refused:<reason>. A leak is LeakSanitizer's summary; '-' is none.
CASES=(
    "exclusive_branch_loop_return_landed_positive|1||106 byte(s) leaked in 7 allocation(s).|32 byte(s) leaked in 1 allocation(s)."
    "exclusive_copy_landing_call_crossed_landed_positive|0|4|94 byte(s) leaked in 6 allocation(s).|refused:cleanup refuses storage another holder still has"
    "exclusive_copy_landing_same_field_landed_positive|0|5|127 byte(s) leaked in 7 allocation(s).|refused:cleanup refuses storage another holder still has"
    "exclusive_copy_landing_whole_result_landed_positive|0|3|92 byte(s) leaked in 5 allocation(s).|refused:cleanup refuses storage another holder still has"
    "exclusive_inout_repeat_shared_alias_landed_positive|5|x|106 byte(s) leaked in 7 allocation(s).|refused:return handoff has no exclusive exit recipe"
    "exclusive_nested_copy_grown_read_landed_positive|0|5|88 byte(s) leaked in 4 allocation(s).|52 byte(s) leaked in 3 allocation(s)."
    "exclusive_nested_copy_prefix_read_landed_positive|0|5|88 byte(s) leaked in 4 allocation(s).|52 byte(s) leaked in 3 allocation(s)."
    "exclusive_return_after_growth_landed_positive|1||106 byte(s) leaked in 7 allocation(s).|32 byte(s) leaked in 1 allocation(s)."
    "exclusive_return_loop_after_growth_landed_positive|1||72 byte(s) leaked in 6 allocation(s).|32 byte(s) leaked in 1 allocation(s)."
    "exclusive_scalar_set_holder_growth_landed_positive|0|a/3|110 byte(s) leaked in 7 allocation(s).|70 byte(s) leaked in 5 allocation(s)."
    "indexed_string_fresh_borrowed_element_landed_positive|0|true|41 byte(s) leaked in 2 allocation(s).|41 byte(s) leaked in 2 allocation(s)."
    "owned_element_literal_escape_landed_positive|2||3 byte(s) leaked in 1 allocation(s).|3 byte(s) leaked in 1 allocation(s)."
    "owned_element_push_escape_landed_positive|2||3 byte(s) leaked in 1 allocation(s).|3 byte(s) leaked in 1 allocation(s)."
    "map_payload_clone_string_positive|3||284 byte(s) leaked in 6 allocation(s).|-"
    "exclusive_scalar_set_holder_positive|0|a/3|142 byte(s) leaked in 8 allocation(s).|68 byte(s) leaked in 4 allocation(s)."
    "exclusive_nested_copy_grown_read_original_index_panic|134||-|-"
    "exclusive_nested_copy_prefix_read_original_index_panic|134||-|-"
)

# run_sanitized LEG EXE LEAK: run under ASan and UBSan with leak detection
# (exit status kept); compare LeakSanitizer's summary with LEAK.
run_sanitized() {
    local leg="$1" exe="$2" expected_leak="$3" status=0 leak
    ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 LSAN_OPTIONS=use_stacks=0:use_registers=0:exitcode=0 \
        timeout 30 "$exe" </dev/null >"$WORK_DIR/$leg.raw" 2>"$WORK_DIR/$leg.err" || status=$?
    tr -d '\r' <"$WORK_DIR/$leg.raw" >"$WORK_DIR/$leg.out"
    printf '%s\n' "$status" >"$WORK_DIR/$leg.status"
    ! grep -Eq 'ERROR: AddressSanitizer|runtime error:' "$WORK_DIR/$leg.err" ||
        { cat "$WORK_DIR/$leg.err" >&2; fail "$leg reported a memory error"; }
    leak="$(grep -E '^SUMMARY: AddressSanitizer: [0-9]+ byte' "$WORK_DIR/$leg.err" |
        sed -E 's/^SUMMARY: AddressSanitizer: //' || true)"
    [[ -n "$leak" ]] || leak=-
    [[ "$leak" == "$expected_leak" ]] || fail "$leg leak '$leak' differs from the listed '$expected_leak'"
}

check_leg() {
    local leg="$1" status="$2"
    cmp -s "$WORK_DIR/expected.out" "$WORK_DIR/$leg.out" ||
        { diff "$WORK_DIR/expected.out" "$WORK_DIR/$leg.out" >&2 || true; fail "$leg printed other output"; }
    [[ "$(cat "$WORK_DIR/$leg.status")" == "$status" ]] ||
        fail "$leg exited $(cat "$WORK_DIR/$leg.status"), expected $status"
}

llvm_runs=0
for row in "${CASES[@]}"; do
    IFS='|' read -r name status declared c_leak llvm_leak <<<"$row"
    source="$FIXTURES/$name.pgy"
    printf '%s' "$declared" | tr '/' '\n' >"$WORK_DIR/expected.out"
    [[ -z "$declared" ]] || printf '\n' >>"$WORK_DIR/expected.out"
    for backend in c llvm; do
        (cd "$ROOT_DIR" && env -u PGY_NATIVE_PIPELINE "$PGY" --native-pipeline "$source" \
            "--backend=$backend" -o "$WORK_REL/$name-native-$backend.exe") >"$WORK_DIR/$name-native-$backend.log" 2>&1 ||
            { cat "$WORK_DIR/$name-native-$backend.log" >&2; fail "native $backend refused $name"; }
        status_native=0
        timeout 30 "$WORK_DIR/$name-native-$backend.exe" </dev/null >"$WORK_DIR/$name-native-$backend.raw" 2>/dev/null ||
            status_native=$?
        tr -d '\r' <"$WORK_DIR/$name-native-$backend.raw" >"$WORK_DIR/$name-native-$backend.out"
        printf '%s\n' "$status_native" >"$WORK_DIR/$name-native-$backend.status"
        check_leg "$name-native-$backend" "$status"
    done
    (cd "$ROOT_DIR" && env -u PGY_NATIVE_PIPELINE PGY_SELF_DRIVER_BIN="$DRIVER" "$PGY" "$source" \
        --emit-c -o "$WORK_REL/$name-default.c") >"$WORK_DIR/$name-default-c.log" 2>&1 ||
        { cat "$WORK_DIR/$name-default-c.log" >&2; fail "default C refused $name"; }
    "$CC" -x c -std=c11 -O0 -g -fsanitize=address,undefined -fno-omit-frame-pointer \
        -D_POSIX_C_SOURCE=200809L -I"$ROOT_DIR/src" -I"$ROOT_DIR/src/runtime" -pthread \
        "$WORK_DIR/$name-default.c" -o "$WORK_DIR/$name-default-c.exe" -lm >"$WORK_DIR/$name-default-c.cc" 2>&1 ||
        { cat "$WORK_DIR/$name-default-c.cc" >&2; fail "default C artifact for $name did not compile"; }
    run_sanitized "$name-default-c" "$WORK_DIR/$name-default-c.exe" "$c_leak"
    check_leg "$name-default-c" "$status"
    llvm_status=0
    (cd "$ROOT_DIR" && env -u PGY_NATIVE_PIPELINE PGY_SELF_DRIVER_BIN="$DRIVER" "$PGY" "$source" \
        --backend=llvm --emit-llvm -o "$WORK_REL/$name-default.ll") >"$WORK_DIR/$name-default-llvm.log" 2>&1 ||
        llvm_status=$?
    if [[ "$llvm_leak" == refused:* ]]; then
        [[ "$llvm_status" != 0 ]] || fail "default LLVM admitted $name: move it to the runtime rows"
        grep -Fq "${llvm_leak#refused:}" "$WORK_DIR/$name-default-llvm.log" ||
            { tail -3 "$WORK_DIR/$name-default-llvm.log" >&2; fail "default LLVM refused $name for another reason"; }
        continue
    fi
    [[ "$llvm_status" == 0 ]] || { tail -3 "$WORK_DIR/$name-default-llvm.log" >&2; fail "default LLVM refused $name"; }
    sed -E 's/^(define [^{]*\))([^{]*)\{[[:space:]]*$/\1\2 sanitize_address {/' \
        "$WORK_DIR/$name-default.ll" >"$WORK_DIR/$name-default.asan.ll"
    "$CLANG" -g -O0 -fsanitize=address -x ir "$WORK_DIR/$name-default.asan.ll" -x none "$runtime_object" \
        -pthread -lm -o "$WORK_DIR/$name-default-llvm.exe" >"$WORK_DIR/$name-default-llvm.cc" 2>&1 ||
        { cat "$WORK_DIR/$name-default-llvm.cc" >&2; fail "default LLVM artifact for $name did not compile"; }
    run_sanitized "$name-default-llvm" "$WORK_DIR/$name-default-llvm.exe" "$llvm_leak"
    check_leg "$name-default-llvm" "$status"
    llvm_runs=$((llvm_runs + 1))
done

echo "[$LABEL] PASS: ${#CASES[@]} programs equal to native on default C and $llvm_runs on default LLVM under ASan, leaks listed; 4 LLVM sharing-guard refusals"
