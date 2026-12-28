#!/usr/bin/env bash
# A call argument or constructor field takes native's scalar widening: an Int
# value fills a Long slot and a Float value a Double slot, whatever
# expression produced it (native type_is_assignable). The self-hosted graph
# verdicts admitted only an Int literal into a Long slot and refused every
# other widening as call_arg_type_mismatch, while the text call checker
# already widened. All three graph consumers now read the one rule
# (ExpressionAssignableTo in expr_type_owner.pgy):
#   - an Int variable, expression or call result passed to a Long parameter,
#     method parameter or struct field, and a Float literal or variable
#     passed to a Double parameter, compile and print the same
#     output on native C/LLVM and default C/LLVM;
#   - a narrowing (Long to Int, Double to Float) and an incompatible value
#     stay refused, naming the argument's type, as native refuses them.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
pgy_prepend_windows_runtime_paths

LABEL="call-scalar-widening-argument"
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
WORK_REL=".tmp/self_hosted/call_scalar_widening_argument"
WORK_DIR="$ROOT_DIR/$WORK_REL"

fail() { echo "[$LABEL] $*" >&2; exit 1; }
pgy_require_runnable_binary_here "$LABEL" "$PGY" || exit 1
pgy_require_runnable_binary_here "$LABEL" "$DRIVER" || exit 1

rm -rf "$WORK_DIR"
mkdir -p "$WORK_DIR"

cat > "$WORK_DIR/long_arguments.pgy" <<'PGY'
struct Total {
    sum: Long;
}

class Acc {
    func Add(self, value: Long) -> Long {
        return value + 1L;
    }
}

func Twice(value: Long) -> Long {
    return value + value;
}

func Count() -> Int {
    return 3;
}

func Main() -> Void {
    let n: Int = 4;
    Log(Twice(n) == 8L);
    Log(Twice(n + 1) == 10L);
    Log(Twice(Count()) == 6L);
    Log(Twice(-2) == -4L);
    let total: Total = Total(n);
    Log(total.sum == 4L);
    let acc: Acc = Acc();
    Log(acc.Add(n) == 5L);
}
PGY
# A Float value in a Double struct field is left out: native LLVM refuses
# that construction ("aggregate construction type mismatch").
cat > "$WORK_DIR/double_arguments.pgy" <<'PGY'
func Same(value: Double) -> Double {
    return value;
}

func Gap(a: Double, b: Double) -> Double {
    return a - b;
}

func Main() -> Void {
    let f: Float = 2.5;
    let d: Double = 2.5;
    Log(Same(f) == d);
    Log(Same(2.5) == d);
    let gap: Double = 3.25;
    Log(Gap(5.5, 2.25) == gap);
}
PGY
cat > "$WORK_DIR/mixed_arguments.pgy" <<'PGY'
func Mixed(a: Long, b: Int, c: Double) -> Bool {
    return a == -2147483648L && b == (-2147483647 - 1) && c == 2.5;
}
func Main() -> Void {
    let n: Int = -2147483647 - 1;
    let f: Float = 2.5;
    Log(Mixed(n, n, f));
}
PGY
cat > "$WORK_DIR/long_to_int.pgy" <<'PGY'
func Echo(value: Int) -> Int {
    return value;
}

func Main() -> Void {
    let wide: Long = 4L;
    Log(Echo(wide));
}
PGY
cat > "$WORK_DIR/double_to_float_field.pgy" <<'PGY'
struct Cell {
    value: Float;
}

func Main() -> Void {
    let wide: Double = 2.5;
    let cell: Cell = Cell(wide);
    Log(cell.value > 1.0);
}
PGY
cat > "$WORK_DIR/string_to_long.pgy" <<'PGY'
func Twice(value: Long) -> Long {
    return value + value;
}

func Main() -> Void {
    Log(Twice("four") == 8L);
}
PGY

flags_for() {
    case "$1" in
        native-c) flags=(--native-pipeline --backend=c) ;;
        native-llvm) flags=(--native-pipeline --backend=llvm) ;;
        default-c) flags=(--backend=c) ;;
        default-llvm) flags=(--backend=llvm) ;;
    esac
}

# build NAME LEG: compile NAME on LEG; the exit status is the compiler's.
build() {
    local name="$1" leg="$2"
    flags_for "$leg"
    (cd "$ROOT_DIR" && env -u PGY_NATIVE_PIPELINE PGY_SELF_DRIVER_BIN="$DRIVER" \
        "$PGY" "$WORK_REL/$name.pgy" "${flags[@]}" -o "$WORK_REL/$name-$leg.exe") \
        >"$WORK_DIR/$name-$leg.log" 2>&1
}

# runs_equal NAME LEG: the artifact prints NAME's expected output.
runs_equal() {
    local name="$1" leg="$2"
    "$WORK_DIR/$name-$leg.exe" </dev/null 2>&1 | tr -d '\r' >"$WORK_DIR/$name-$leg.out" ||
        fail "$leg $name exited non-zero"
    cmp -s "$WORK_DIR/$name.expected" "$WORK_DIR/$name-$leg.out" ||
        fail "$leg $name printed $(tr '\n' ' ' <"$WORK_DIR/$name-$leg.out")"
}

# admitted NAME LINES: compiles and prints LINES lines of `true` on native
# C/LLVM and default C/LLVM.
admitted() {
    local name="$1" lines="$2" leg
    printf 'true\n%.0s' $(seq "$lines") >"$WORK_DIR/$name.expected"
    for leg in native-c native-llvm default-c default-llvm; do
        build "$name" "$leg" || { cat "$WORK_DIR/$name-$leg.log" >&2; fail "$leg refused $name"; }
        runs_equal "$name" "$leg"
    done
}

# refused NAME ACTUAL: refused on native C and on default C and LLVM, the
# default legs as call_arg_type_mismatch naming ACTUAL, with no artifact.
refused() {
    local name="$1" actual="$2" leg
    for leg in native-c default-c default-llvm; do
        if build "$name" "$leg"; then fail "$leg accepted $name"; fi
        [[ ! -e "$WORK_DIR/$name-$leg.exe" ]] || fail "$leg published an artifact for $name"
        [[ "$leg" != native-c ]] || continue
        tr -d '\r' <"$WORK_DIR/$name-$leg.log" | grep -Fxq "Code: call_arg_type_mismatch" ||
            { cat "$WORK_DIR/$name-$leg.log" >&2; fail "$leg refused $name without call_arg_type_mismatch"; }
        tr -d '\r' <"$WORK_DIR/$name-$leg.log" | grep -Fxq -- "- actual: $actual" ||
            { cat "$WORK_DIR/$name-$leg.log" >&2; fail "$leg refused $name without actual $actual"; }
    done
}

# Exercise the same production authority on unique/shared/invalid DAG edges.
printf 'true\n%.0s' $(seq 5) >"$WORK_DIR/edge.expected"
for leg in native-c native-llvm; do
    flags_for "$leg"
    (cd "$ROOT_DIR" && env -u PGY_NATIVE_PIPELINE PGY_SELF_DRIVER_BIN="$DRIVER" \
        "$PGY" "tests/self_hosted/fixtures/scalar_call_value_widening_edge_probe.pgy" \
        "${flags[@]}" -o "$WORK_REL/edge-$leg.exe") >"$WORK_DIR/edge-$leg.log" 2>&1 ||
        { cat "$WORK_DIR/edge-$leg.log" >&2; fail "$leg argument edge probe refused"; }
    runs_equal edge "$leg"
done
admitted long_arguments 6
admitted double_arguments 3
admitted mixed_arguments 1
refused long_to_int Long
refused double_to_float_field Double
refused string_to_long String

echo "[$LABEL] 3 widening programs admitted on native and default C/LLVM, 3 narrowing or incompatible programs refused on native C and default C/LLVM: PASS"
