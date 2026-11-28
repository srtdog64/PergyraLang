#!/usr/bin/env bash
# A for-each over an Array parameter on the default C route. That route
# lowers MIR back to source text (mir_lower) and rebuilds the loop header
# from the iterable's source type. The type used to come from the routine's
# source locals only, so a parameter iterable had no type: the header became
# a range `for v in values..values` and the occurrence admission refused it.
# mir_lower now takes a parameter iterable's type from the routine's params
# row named by the binding identity on the loop's expr0 graph leaf
# (iteration_iterable_type_owner.pgy). This gate checks that the default C
# route runs the program and prints what native C prints, and that a second
# shape from the corpus (a for-each over an Array parameter with a match)
# does the same.
set -euo pipefail

unset PGY_NATIVE_PIPELINE

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
pgy_prepend_windows_runtime_paths

LABEL="default-c-parameter-foreach"
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
WORK_REL=".tmp/self_hosted/default_c_parameter_foreach"
WORK_DIR="$ROOT_DIR/$WORK_REL"

fail() { echo "[$LABEL] $*" >&2; exit 1; }
pgy_require_runnable_binary_here "$LABEL" "$PGY" || exit 1
pgy_require_runnable_binary_here "$LABEL" "$DRIVER" || exit 1
rm -rf "$WORK_DIR"
mkdir -p "$WORK_DIR"

run_pair() {
    local name="$1" source="$2" native default
    (cd "$ROOT_DIR" && "$PGY" "$source" --native-pipeline --backend=c -o "$WORK_REL/$name-native.exe") \
        >"$WORK_DIR/$name-native.log" 2>&1 || { tail -20 "$WORK_DIR/$name-native.log" >&2; fail "native C refused $name"; }
    (cd "$ROOT_DIR" && PGY_SELF_DRIVER_BIN="$DRIVER" "$PGY" "$source" --backend=c -o "$WORK_REL/$name-default.exe") \
        >"$WORK_DIR/$name-default.log" 2>&1 || { tail -20 "$WORK_DIR/$name-default.log" >&2; fail "default C refused $name"; }
    [[ -x "$WORK_DIR/$name-default.exe" ]] || fail "default C left no binary for $name"
    native="$("$WORK_DIR/$name-native.exe" < /dev/null | tr -d '\r')"
    default="$("$WORK_DIR/$name-default.exe" < /dev/null | tr -d '\r')"
    [[ "$default" == "$native" ]] || fail "$name: default C printed '$default', native C '$native'"
    printf '%s' "$native"
}

out="$(run_pair parameters tests/self_hosted/fixtures/foreach_array_parameter.pgy | tr '\n' ' ')"
[[ "$out" == "12 5 9 6" ]] || fail "foreach_array_parameter printed '$out'"
run_pair match_classify tests/cases/backend_compare/for_in_match_classify/main.pgy > /dev/null

echo "[$LABEL] PASS: for-each over own, by-value and ref Array parameters and a corpus match walk run on default C as on native C"
