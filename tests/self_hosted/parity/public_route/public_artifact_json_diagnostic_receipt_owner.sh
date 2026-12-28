#!/usr/bin/env bash
# JSON-selected source artifacts execute one installed Pergyra producer. C
# owns only bounded process capture and opaque receipt relay.

set -euo pipefail

# Isolate ordinary controls from ambient diagnostic and native-route flags.
unset PGY_DEBUG_SELFHOST_DIAGNOSTIC_RECEIPT PGY_NATIVE_PIPELINE

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
pgy_prepend_windows_runtime_paths

PGY="${PGY_BIN:-$ROOT_DIR/bin/pgy}"
SELF_DRIVER="${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}"
WORK_REL=".tmp/self_hosted/public_artifact_json_diagnostic_receipt"
WORK_DIR="$ROOT_DIR/$WORK_REL"
INVALID_REL="$WORK_REL/undefined_function.pgy"
VALID_REL="examples/hello.pgy"
FIXTURE="$ROOT_DIR/tests/self_hosted/parity/fixture/malformed_public_diagnostic_self_host_driver.c"

fail() {
    echo "[self-host-public-artifact-json-diagnostic] $*" >&2
    exit 1
}

require_text() {
    grep -Fq -- "$2" "$1" || fail "missing ${1#"$ROOT_DIR/"}: $2"
}

if [[ "$PGY" != *.exe ]] && pgy_binary_expects_windows_paths "${PGY}.exe"; then
    PGY="${PGY}.exe"
fi
if [[ "$SELF_DRIVER" != *.exe ]] && pgy_binary_expects_windows_paths "${SELF_DRIVER}.exe"; then
    SELF_DRIVER="${SELF_DRIVER}.exe"
fi
[[ -x "$PGY" ]] || fail "public launcher is missing: $PGY"
[[ -x "$SELF_DRIVER" ]] || fail "installed self-host driver is missing: $SELF_DRIVER"

mkdir -p "$WORK_DIR"
rm -f "$WORK_DIR"/*
cat >"$ROOT_DIR/$INVALID_REL" <<'PGY_SOURCE'
func Main() -> Void {
    MissingSourceMirSurface();
}
PGY_SOURCE

for backend in c llvm; do
    valid_artifact="$WORK_REL/valid-$backend.bin"
    (cd "$ROOT_DIR" && env -u PGY_NATIVE_PIPELINE \
        PGY_SELF_DRIVER_BIN="$SELF_DRIVER" \
        "$PGY" --error-format=json --backend="$backend" \
        "$VALID_REL" -o "$valid_artifact") \
        >"$WORK_DIR/valid-$backend.out" \
        2>"$WORK_DIR/valid-$backend.err" ||
        fail "valid JSON-selected $backend artifact failed"
    [[ -s "$ROOT_DIR/$valid_artifact" ]] ||
        fail "valid JSON-selected $backend artifact is missing"
    ! grep -Eq 'pgy\.selfhost\.public-diagnostic|"severity":"error"' \
        "$WORK_DIR/valid-$backend.err" ||
        fail "valid JSON-selected $backend artifact emitted a public diagnostic"

    set +e
    (cd "$ROOT_DIR" && env -u PGY_NATIVE_PIPELINE \
        PGY_SELF_DRIVER_BIN="$SELF_DRIVER" PGY_DEBUG_PIPELINE_TIMING=1 \
        "$PGY" --error-format=json --backend="$backend" \
        "$INVALID_REL" -o "$WORK_REL/invalid-$backend.bin") \
        >"$WORK_DIR/invalid-$backend.out" \
        2>"$WORK_DIR/invalid-$backend.err"
    invalid_rc=$?
    set -e
    [[ "$invalid_rc" -ne 0 && ! -s "$WORK_DIR/invalid-$backend.out" ]] ||
        fail "invalid $backend request did not fail on stderr only"
    [[ ! -e "$WORK_DIR/invalid-$backend.bin" ]] ||
        fail "invalid $backend request published an artifact"
    for fact in \
        '"severity":"error"' \
        '"stage":"semantic"' \
        '"layer":"type"' \
        '"code":"PGY_SEM_UNDEFINED_SYMBOL"' \
        '"cause_ir":"semantic:symbol:undefined"' \
        '"fix_source":"import-or-declare-symbol"'; do
        require_text "$WORK_DIR/invalid-$backend.err" "$fact"
    done
    ! grep -Fq 'pgy.selfhost.public-diagnostic.v1' \
        "$WORK_DIR/invalid-$backend.err" || fail "$backend leaked wire marker"
    ! grep -Fq '[pipeline timing]' "$WORK_DIR/invalid-$backend.err" ||
        fail "$backend retried the native pipeline"
done

malformed_driver="$WORK_DIR/malformed-self-driver"
[[ "$PGY" == *.exe ]] && malformed_driver="$malformed_driver.exe"
"${CC:-cc}" -std=c11 -Wall -Wextra -Werror "$FIXTURE" -o "$malformed_driver"
for mode in malformed missing crosswired; do
    set +e
    (cd "$ROOT_DIR" && PGY_PUBLIC_DIAG_FIXTURE_MODE="$mode" \
        PGY_DEBUG_PIPELINE_TIMING=1 PGY_SELF_DRIVER_BIN="$malformed_driver" \
        "$PGY" --error-format=json --backend=c "$VALID_REL" \
        -o "$WORK_REL/$mode.bin") \
        >"$WORK_DIR/$mode.out" 2>"$WORK_DIR/$mode.err"
    mode_rc=$?
    set -e
    [[ "$mode_rc" -ne 0 && ! -s "$WORK_DIR/$mode.out" ]] ||
        fail "$mode receipt was accepted or leaked to stdout"
    [[ ! -e "$WORK_DIR/$mode.bin" ]] || fail "$mode published an artifact"
    ! grep -Eq 'pgy\.selfhost\.|\[\{' "$WORK_DIR/$mode.err" ||
        fail "$mode leaked a partial child payload"
    ! grep -Fq '[pipeline timing]' "$WORK_DIR/$mode.err" ||
        fail "$mode retried the native pipeline"
    ! grep -Fq 'malformed-receipt-evidence' "$WORK_DIR/$mode.err" ||
        fail "$mode logged evidence without explicit opt-in"
done
require_text "$WORK_DIR/malformed.err" 'self-host JSON diagnostic receipt is malformed'
require_text "$WORK_DIR/crosswired.err" 'self-host JSON diagnostic receipt is malformed'
require_text "$WORK_DIR/missing.err" 'without a JSON diagnostic receipt'


# The old malformed/crosswired/missing probes above remain ordinary output.
# Separately opt in to bounded evidence from a deliberately oversized invalid
# receipt; the child exit is not reinterpreted as the public exit.
set +e
(cd "$ROOT_DIR" && env -u PGY_NATIVE_PIPELINE PGY_PUBLIC_DIAG_FIXTURE_MODE=malformed-large \
    PGY_DEBUG_SELFHOST_DIAGNOSTIC_RECEIPT=1 PGY_SELF_DRIVER_BIN="$malformed_driver" \
    "$PGY" --error-format=json --backend=c "$VALID_REL" \
    -o "$WORK_REL/debug-malformed.bin") \
    >"$WORK_DIR/debug-malformed.out" 2>"$WORK_DIR/debug-malformed.err"
debug_rc=$?
set -e
[[ "$debug_rc" == 1 && ! -s "$WORK_DIR/debug-malformed.out" &&
   ! -e "$WORK_DIR/debug-malformed.bin" ]] || fail "debug evidence changed malformed refusal"
require_text "$WORK_DIR/debug-malformed.err" 'self-host JSON diagnostic receipt is malformed'
expected_hex="$(printf '78%.0s' {1..4096})"
grep -Fxq "pgy: malformed-receipt-evidence phase=artifact-json child_rc=7 stdout_bytes=5000 stdout_fnv1a64=5d45fa080be4e345 prefix_bytes=4096 stdout_prefix_hex=$expected_hex" \
    "$WORK_DIR/debug-malformed.err" || fail "debug malformed evidence was missing or unbounded"
[[ "$(grep -Fc 'malformed-receipt-evidence' "$WORK_DIR/debug-malformed.err")" == 1 ]] ||
    fail "debug malformed evidence was duplicated"
! grep -Eq 'pgy\.selfhost\.|\[\{' "$WORK_DIR/debug-malformed.err" || fail "debug relayed malformed payload"


# Only the literal opt-in "1" may disclose a bounded inert representation.
for flag in 0 true 1; do
    set +e
    (cd "$ROOT_DIR" && env -u PGY_NATIVE_PIPELINE \
        PGY_DEBUG_SELFHOST_DIAGNOSTIC_RECEIPT="$flag" \
        PGY_PUBLIC_DIAG_FIXTURE_MODE=malformed-inert \
        PGY_SELF_DRIVER_BIN="$malformed_driver" \
        "$PGY" --error-format=json --backend=c "$VALID_REL" \
        -o "$WORK_REL/debug-inert-$flag.bin") \
        >"$WORK_DIR/debug-inert-$flag.out" 2>"$WORK_DIR/debug-inert-$flag.err"
    inert_rc=$?
    set -e
    [[ "$inert_rc" == 1 && ! -s "$WORK_DIR/debug-inert-$flag.out" &&
       ! -e "$WORK_DIR/debug-inert-$flag.bin" ]] || fail "inert evidence changed refusal"
    require_text "$WORK_DIR/debug-inert-$flag.err" 'self-host JSON diagnostic receipt is malformed'
    ! grep -aEq 'pgy\.selfhost\.|\[\{' "$WORK_DIR/debug-inert-$flag.err" ||
        fail "inert fixture leaked raw wire bytes"
    ! grep -aFq $'\x1b' "$WORK_DIR/debug-inert-$flag.err" ||
        fail "inert fixture leaked an ANSI escape"
    if [[ "$flag" == 1 ]]; then
        grep -aFxq 'pgy: malformed-receipt-evidence phase=artifact-json child_rc=7 stdout_bytes=21 stdout_fnv1a64=ceecbab9b8552d60 prefix_bytes=21 stdout_prefix_hex=1b5b33316d007067792e73656c66686f73742e5b7b' \
            "$WORK_DIR/debug-inert-$flag.err" || fail "inert bytes were not preserved in hex"
        [[ "$(grep -acF 'malformed-receipt-evidence' "$WORK_DIR/debug-inert-$flag.err")" == 1 ]] ||
            fail "inert evidence was duplicated"
    else
        ! grep -aFq 'malformed-receipt-evidence' "$WORK_DIR/debug-inert-$flag.err" ||
            fail "non-opt-in flag exposed evidence"
    fi
done

for backend in c llvm; do
    debug_artifact="$WORK_REL/debug-valid-$backend.bin"
    (cd "$ROOT_DIR" && env -u PGY_NATIVE_PIPELINE \
        PGY_DEBUG_SELFHOST_DIAGNOSTIC_RECEIPT=1 PGY_SELF_DRIVER_BIN="$SELF_DRIVER" \
        "$PGY" --error-format=json --backend="$backend" "$VALID_REL" -o "$debug_artifact") \
        >"$WORK_DIR/debug-valid-$backend.out" 2>"$WORK_DIR/debug-valid-$backend.err" ||
        fail "opt-in changed valid $backend artifact admission"
    [[ -s "$ROOT_DIR/$debug_artifact" ]] || fail "opt-in valid $backend artifact missing"
    ! grep -Fq 'malformed-receipt-evidence' "$WORK_DIR/debug-valid-$backend.err" ||
        fail "opt-in logged a successful $backend artifact"
done

set +e
(cd "$ROOT_DIR" && env -u PGY_NATIVE_PIPELINE \
    PGY_DEBUG_SELFHOST_DIAGNOSTIC_RECEIPT=1 PGY_SELF_DRIVER_BIN="$SELF_DRIVER" \
    "$PGY" --error-format=json --backend=c "$INVALID_REL" \
    -o "$WORK_REL/debug-valid-receipt.bin") \
    >"$WORK_DIR/debug-valid-receipt.out" 2>"$WORK_DIR/debug-valid-receipt.err"
debug_valid_rc=$?
set -e
[[ "$debug_valid_rc" -ne 0 && ! -s "$WORK_DIR/debug-valid-receipt.out" &&
   ! -e "$WORK_DIR/debug-valid-receipt.bin" ]] || fail "debug flag changed admitted refusal"
require_text "$WORK_DIR/debug-valid-receipt.err" '"code":"PGY_SEM_UNDEFINED_SYMBOL"'
! grep -Fq 'malformed-receipt-evidence' "$WORK_DIR/debug-valid-receipt.err" || fail "debug logged admitted receipt"

echo "[self-host-public-artifact-json-diagnostic] C/LLVM success, exact Pergyra failure identity, and fail-closed wire: PASS"
