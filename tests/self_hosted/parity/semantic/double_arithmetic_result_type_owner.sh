#!/usr/bin/env bash
# Arithmetic on Double values has a Double result, as native type_check
# gives it. The self-hosted operator verdict already admitted Double operands
# (SemanticArithmeticOperandType), but the graph result-type owner knew only
# Int, Long and Float, so `a * b`, `-a` or `one / three` over Doubles was
# typed Unknown and the let or call holding it was refused. The result-type
# owner now reads the verdict's operand rule
# (ast_expression_graph_scalar_shape_owner.pgy):
#   - Double products, quotients, sums, negations and an untyped let of one
#     compile and print the same output on native C/LLVM and default C.
#     Default LLVM has no general emitter row for Double values yet; it must
#     refuse such a program at codegen (CODEGEN ERROR), or print native's
#     output;
#   - a remainder of Doubles and a Double mixed with a Float literal stay
#     refused, as native refuses them.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
pgy_prepend_windows_runtime_paths

LABEL="double-arithmetic-result-type"
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
WORK_REL=".tmp/self_hosted/double_arithmetic_result_type"
WORK_DIR="$ROOT_DIR/$WORK_REL"

fail() { echo "[$LABEL] $*" >&2; exit 1; }
pgy_require_runnable_binary_here "$LABEL" "$PGY" || exit 1
pgy_require_runnable_binary_here "$LABEL" "$DRIVER" || exit 1

rm -rf "$WORK_DIR"
mkdir -p "$WORK_DIR"

cat > "$WORK_DIR/double_results.pgy" <<'PGY'
func Show(value: Double) -> String {
    return ToString(value);
}

func Main() -> Void {
    let a: Double = 2.5;
    let b: Double = 4.25;
    let product: Double = a * b;
    Log(ToString(product));
    let one: Double = 1.0;
    let three: Double = 3.0;
    Log(Show(one / three));
    let negated: Double = -a;
    Log(ToString(negated));
    let sum = a + a;
    Log(ToString(sum));
    Log(ToString(b - a));
}
PGY
cat > "$WORK_DIR/double_remainder.pgy" <<'PGY'
func Main() -> Void {
    let a: Double = 7.5;
    let b: Double = 2.0;
    let c: Double = a % b;
    Log(ToString(c));
}
PGY
cat > "$WORK_DIR/double_float_mix.pgy" <<'PGY'
func Main() -> Void {
    let a: Double = 2.5;
    let c: Double = a * 2.0;
    Log(ToString(c));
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

# output NAME LEG: run the artifact into NAME-LEG.out.
output() {
    "$WORK_DIR/$1-$2.exe" </dev/null 2>&1 | tr -d '\r' >"$WORK_DIR/$1-$2.out" ||
        fail "$2 $1 exited non-zero"
}

# admitted NAME: native C and LLVM print the same output, default C prints
# it too, and default LLVM prints it or refuses at codegen.
admitted() {
    local name="$1" leg
    for leg in native-c native-llvm default-c; do
        build "$name" "$leg" || { cat "$WORK_DIR/$name-$leg.log" >&2; fail "$leg refused $name"; }
        output "$name" "$leg"
    done
    [[ -s "$WORK_DIR/$name-native-c.out" ]] || fail "native-c $name printed nothing"
    for leg in native-llvm default-c; do
        cmp -s "$WORK_DIR/$name-native-c.out" "$WORK_DIR/$name-$leg.out" ||
            fail "$leg $name printed $(tr '\n' ' ' <"$WORK_DIR/$name-$leg.out")"
    done
    if build "$name" default-llvm; then
        output "$name" default-llvm
        cmp -s "$WORK_DIR/$name-native-c.out" "$WORK_DIR/$name-default-llvm.out" ||
            fail "default-llvm $name printed $(tr '\n' ' ' <"$WORK_DIR/$name-default-llvm.out")"
        return
    fi
    [[ ! -e "$WORK_DIR/$name-default-llvm.exe" ]] ||
        fail "default-llvm published an artifact for refused $name"
    tr -d '\r' <"$WORK_DIR/$name-default-llvm.log" | grep -q '^CODEGEN ERROR: ' ||
        { cat "$WORK_DIR/$name-default-llvm.log" >&2; fail "default-llvm refused $name before codegen"; }
}

# refused NAME CODE: refused on native C and on default C and LLVM, the
# default legs with CODE, and no artifact on any leg.
refused() {
    local name="$1" code="$2" leg
    for leg in native-c default-c default-llvm; do
        if build "$name" "$leg"; then fail "$leg accepted $name"; fi
        [[ ! -e "$WORK_DIR/$name-$leg.exe" ]] || fail "$leg published an artifact for $name"
        [[ "$leg" != native-c ]] || continue
        tr -d '\r' <"$WORK_DIR/$name-$leg.log" | grep -Fxq "Code: $code" ||
            { cat "$WORK_DIR/$name-$leg.log" >&2; fail "$leg refused $name without code $code"; }
    done
}

admitted double_results
refused double_remainder modulo_operand_not_integer
refused double_float_mix binop_type_mismatch

echo "[$LABEL] Double arithmetic admitted on native C/LLVM and default C (default LLVM equal or refused at codegen), Double remainder and Double/Float mix refused on native C and default C/LLVM: PASS"
