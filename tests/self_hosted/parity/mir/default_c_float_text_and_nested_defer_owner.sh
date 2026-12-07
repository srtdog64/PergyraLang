#!/usr/bin/env bash
# Two wrong outputs of the default C route (MIR lowered back to source text
# and compiled by the AST C emitter), closed against native C.
#
# Float text: native stores Float as C float and prints Float and Double
# with "%g". The AST route declared Float as double and printed it through
# the Int formatter, so -3.5 printed as -3 and 1.1 + 2.2 kept double
# precision. The Float row of the ABI layout table now says float, and
# ToString of a Float or Double calls the floating text runtime.
#
# Nested defer: native runs a defer at routine exit only when its
# registration runs on every path to that exit (or on none). Native decides
# that on a CFG where a literal condition has one edge. This route cannot
# decide it for a defer inside a nested block; it ran every defer at exit,
# so a defer under a false condition ran. It now refuses a defer that is
# not a top-level statement of its routine: under a runtime condition and
# in a loop body. The self-host MIR folds a Bool literal condition as
# native does, so a defer under `if false` has no MIR and that program runs
# as on native. Top-level defers still run as on native.
set -euo pipefail

unset PGY_NATIVE_PIPELINE

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
pgy_prepend_windows_runtime_paths

LABEL="default-c-float-text-and-nested-defer"
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
WORK_REL=".tmp/self_hosted/default_c_float_text_and_nested_defer"
WORK_DIR="$ROOT_DIR/$WORK_REL"
CASES="tests/cases/backend_compare"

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

refused_nested_defer() {
    local name="$1" source="$2"
    if (cd "$ROOT_DIR" && PGY_SELF_DRIVER_BIN="$DRIVER" "$PGY" "$source" --backend=c -o "$WORK_REL/$name-default.exe") \
        >"$WORK_DIR/$name-default.log" 2>&1; then
        fail "default C admitted $name; a nested defer must be refused"
    fi
    grep -q "defer inside a nested block is outside the AST C route" "$WORK_DIR/$name-default.log" ||
        { tail -20 "$WORK_DIR/$name-default.log" >&2; fail "$name was refused for another reason"; }
}

for name in float_arith_chain float_to_string_precision long_unary_minus mixed_param_types; do
    run_pair "$name" "$CASES/$name/main.pgy" > /dev/null
done
out="$(run_pair float_unary_minus "$CASES/float_unary_minus/main.pgy" | tr '\n' ' ')"
[[ "$out" == "-3.5 -3 -4.5" ]] || fail "float_unary_minus printed '$out'"

mkdir -p "$WORK_DIR/runtime_branch_defer"
cat > "$WORK_DIR/runtime_branch_defer/main.pgy" <<'EOF'
func Main() -> Void {
    let skip: Bool = false;
    if skip {
        defer {
            Log(1);
        };
    }
    Log(2);
}
EOF
refused_nested_defer runtime_branch_defer "$WORK_REL/runtime_branch_defer/main.pgy"
refused_nested_defer loop_defer_continue_current "$CASES/loop_defer_continue_current/main.pgy"
[[ "$(run_pair branch_defer_skipped "$CASES/branch_defer_skipped/main.pgy")" == "2" ]] ||
    fail "branch_defer_skipped ran the defer under if false"

[[ "$(run_pair defer_scope_exit "$CASES/defer_scope_exit/main.pgy" | tr '\n' ' ')" == "2 1" ]] ||
    fail "defer_scope_exit did not run its defer at routine exit"
run_pair multi_defer_param_write "$CASES/multi_defer_param_write/main.pgy" > /dev/null

echo "[$LABEL] PASS: five Float/Double programs print as native C, nested defers are refused, a defer under if false is dropped as on native, top-level defers run at exit"
