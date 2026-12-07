#!/usr/bin/env bash
# A Slot program on the default C route. The Slot runtime preamble includes
# pgy_runtime.h, which defines pgy_bool_to_string, pgy_print, pgy_log_bool
# and the pgy_log macro. The AST C emitter defined the first three again,
# and the preamble removed the pgy_log macro although only a machine-layer
# program defines its own pgy_log, so the C compile failed. The program
# emitter now takes both answers from runtime_header_ownership_owner.pgy.
# This gate checks that the default C route runs the program and prints what
# native C prints.
set -euo pipefail

unset PGY_NATIVE_PIPELINE

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
pgy_prepend_windows_runtime_paths

LABEL="default-c-slot-runtime-header-text"
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
WORK_REL=".tmp/self_hosted/default_c_slot_runtime_header_text"
WORK_DIR="$ROOT_DIR/$WORK_REL"
SOURCE="tests/self_hosted/fixtures/slot_log_text.pgy"

fail() { echo "[$LABEL] $*" >&2; exit 1; }
pgy_require_runnable_binary_here "$LABEL" "$PGY" || exit 1
pgy_require_runnable_binary_here "$LABEL" "$DRIVER" || exit 1
rm -rf "$WORK_DIR"
mkdir -p "$WORK_DIR"

(cd "$ROOT_DIR" && "$PGY" "$SOURCE" --native-pipeline --backend=c -o "$WORK_REL/native.exe") \
    >"$WORK_DIR/native.log" 2>&1 || { tail -20 "$WORK_DIR/native.log" >&2; fail "native C refused the program"; }
(cd "$ROOT_DIR" && PGY_SELF_DRIVER_BIN="$DRIVER" "$PGY" "$SOURCE" --backend=c -o "$WORK_REL/default.exe") \
    >"$WORK_DIR/default.log" 2>&1 || { tail -20 "$WORK_DIR/default.log" >&2; fail "default C refused the program"; }
[[ -x "$WORK_DIR/default.exe" ]] || fail "default C left no binary"
native="$("$WORK_DIR/native.exe" < /dev/null | tr -d '\r' | tr '\n' ' ')"
default="$("$WORK_DIR/default.exe" < /dev/null | tr -d '\r' | tr '\n' ' ')"
[[ "$native" == "slot:12 true false " ]] || fail "native C printed '$native'"
[[ "$default" == "$native" ]] || fail "default C printed '$default', native C '$native'"

echo "[$LABEL] PASS: a Slot program logs a String and a Bool and prints on default C as on native C"
