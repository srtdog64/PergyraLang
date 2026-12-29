#!/usr/bin/env bash
# The general direct-MIR route emits Float and Double values: literals,
# + - * / and unary -, the six comparisons, compound assignment, formals and
# results, ToString, `as` casts between Float and Int or Long, the Float
# runtime functions (Sqrt, Pow ... Log2, ToFloat) and Abs, Min, Max and Clamp,
# and Float and Double record fields. ToFloat of a fresh String frees it.
# Float-to-Double value boundaries preserve f32 rounding before f64 use.
# Float is f32 on both native backends, so the general LLVM route keeps it
# in an f32 register and the general C route writes a literal as native C
# does, the cast of its double value; 16777217 then rounds to 16777216 on
# every leg, and adding 1 to 16777216 leaves it unchanged. Both natives round
# a decimal literal to Float where a Double is expected, so a Double literal
# holds the widened f32 value on every leg. A whole literal where a Long is
# expected is a Long literal, as on both natives.
# Each positive runs on native C/LLVM, the default C/LLVM routes and the
# general emitter's C backend with the same stdout, and the general
# emitter's C and LLVM run under ASan with leak detection and must not leak.
# Compound assignment runs on every leg but
# default C, whose MIR-to-AST round trip refuses a floating compound
# assignment. Native C writes Clamp as its Int runtime function, so the
# Clamp operands here are whole where both natives agree, and default C's
# round trip writes Clamp with no declaration, so the Clamp program skips
# that leg. Float and Double locals carried around a loop or joined after a
# branch are memory locals on both general backends. Native LLVM refuses a
# record whose Double field is built from a decimal literal (it types the
# literal Float there), so the Double record program skips that leg.
# Native C and LLVM disagree on `!=` of a NaN (C true, LLVM false), so no
# program here compares a NaN.
# The negative: a Float beyond Int's range converted with `as Int` stops
# with the checked runtime's panic on native C/LLVM, default LLVM and the
# general C, after the output before it; default C's round trip drops the
# buffered output at the panic, so it is not a leg here.
# The refused neighbour runs on native LLVM and stays refused by the
# default LLVM route with a CODEGEN ERROR naming what it cannot prove: which
# of two names of one Array<Float> buffer releases it.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
source "$ROOT_DIR/tests/self_hosted/parity/linked_runtime_compile_profile_owner.sh"
pgy_selfhost_select_linked_runtime_compile_profile
pgy_prepend_windows_runtime_paths

LABEL="direct-mir-general-route-floating-value"
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
WORK_REL=".tmp/self_hosted/direct_mir_general_route_floating_value"
WORK_DIR="$ROOT_DIR/$WORK_REL"
CC="${PGY_SELFHOST_CC:-gcc}"
CLANG="${PGY_SELFHOST_CLANG:-clang}"
LEGS=(native-c native-llvm default-c default-llvm direct-c)

fail() { echo "[$LABEL] $*" >&2; exit 1; }
pgy_require_runnable_binary_here "$LABEL" "$PGY" || exit 1
pgy_require_runnable_binary_here "$LABEL" "$DRIVER" || exit 1
command -v "$CLANG" >/dev/null 2>&1 || fail "missing LLVM compiler: $CLANG"

rm -rf "$WORK_DIR"
mkdir -p "$WORK_DIR"
# The general LLVM leg links the Float runtime functions of the runtime.
runtime_object="$WORK_DIR/pgy-runtime-lib.o"
"$CLANG" "${PGY_SELFHOST_RUNTIME_C_COMPILE_FLAGS[@]}" -I"$ROOT_DIR/src" -I"$ROOT_DIR/src/runtime" \
    -c "$ROOT_DIR/src/runtime/pgy_runtime_lib.c" -o "$runtime_object" >"$WORK_DIR/runtime.log" 2>&1 ||
    { cat "$WORK_DIR/runtime.log" >&2; fail "LLVM runtime object did not compile"; }

cat >"$WORK_DIR/float_ops.pgy" <<'PGY'
func Scale(x: Float, k: Float) -> Float {
    return x * k - 0.5;
}

func Sign(x: Float) -> Int {
    if x < 0.0 { return -1; }
    if x == 0.0 { return 0; }
    return 1;
}

func Main() -> Void {
    let big: Float = 16777217.0;
    Log(big);
    var acc: Float = 16777216.0;
    acc = acc + 1.0;
    Log(acc);
    Log(Scale(3.0, 2.5));
    Log(-Scale(1.0, 1.0));
    Log(Sign(-2.5));
    Log(Sign(0.0));
    let third: Float = 1.0 / 3.0;
    Log(Sign(third));
    Log(third);
    if third != 0.5 && third <= 0.34 && third > 0.33 { Log("third"); }
    if third * 3.0 >= 1.0 { Log("whole"); }
    let zero: Float = 0.0;
    Log(1.0 / zero);
    Log(-(1.0 / zero));
}
PGY

cat >"$WORK_DIR/float_compound.pgy" <<'PGY'
func Main() -> Void {
    var step: Float = 16777216.0;
    step += 1.0;
    Log(step);
    step -= 0.25;
    step *= 2.0;
    step /= 4.0;
    Log(step);
}
PGY

cat >"$WORK_DIR/double_values.pgy" <<'PGY'
func Scale(x: Double, y: Double) -> Double {
    return x * y;
}

func Main() -> Void {
    let d: Double = 2.5;
    let e: Double = 0.1;
    Log(d);
    Log(Scale(d, e));
    Log(ToString(e));
    Log(d > e);
    Log(-d);
    Log(ToString(Scale(d, 4.0)));
}
PGY

cat >"$WORK_DIR/double_compound.pgy" <<'PGY'
func Main() -> Void {
    var acc: Double = 1.0;
    let d: Double = 2.5;
    let tenth: Double = 0.1;
    let three: Double = 3.0;
    acc += d;
    acc *= tenth;
    acc -= d;
    acc /= three;
    Log(acc);
}
PGY

cat >"$WORK_DIR/float_cast.pgy" <<'PGY'
func Main() -> Void {
    let f: Float = 7.8;
    Log(f as Int);
    let n: Int = 7;
    Log(n as Float);
    let big: Long = 5000000000L;
    Log(big as Float);
    Log(f as Long);
    let neg: Float = -2.7;
    Log(neg as Int);
    let sum: Int = (n as Float + f) as Int;
    Log(sum);
}
PGY

cat >"$WORK_DIR/float_text.pgy" <<'PGY'
func Label(x: Float) -> String {
    return "x=" + ToString(x);
}

func Main() -> Void {
    let x: Float = 2.5;
    Log(ToString(x));
    let big: Float = 16777216.0;
    Log(ToString(big));
    let tenth: Float = 0.1;
    Log(ToString(tenth));
    let z: Float = 0.0 * -1.0;
    Log(ToString(z));
    let text: String = ToString(x / 4.0);
    Log(text);
    Log(Label(x));
}
PGY

cat >"$WORK_DIR/float_math.pgy" <<'PGY'
func Hyp(a: Float, b: Float) -> Float {
    return Sqrt(a * a + b * b);
}

func Main() -> Void {
    let x: Float = 2.0;
    Log(Sqrt(x));
    Log(Pow(x, 10.0));
    Log(Floor(3.7));
    Log(Ceil(-3.2));
    Log(Round(2.5));
    Log(Sin(0.5));
    Log(Cos(0.5));
    Log(Tan(0.5));
    Log(Asin(0.5));
    Log(Acos(0.5));
    Log(Atan(1.0));
    Log(Atan2(1.0, -1.0));
    Log(Exp(1.0));
    Log(MathLog(10.0));
    Log(Log10(1000.0));
    Log(Log2(8.0));
    Log(Hyp(3.0, 4.0));
    let mixed: Float = Floor(x / 3.0) + Ceil(x / 3.0);
    Log(mixed);
    Log(ToString(Sqrt(2.0)));
}
PGY

cat >"$WORK_DIR/float_select.pgy" <<'PGY'
func Spread(a: Double, b: Double) -> Double {
    return Max(a, b) - Min(a, b);
}

func Main() -> Void {
    let x: Float = -3.75;
    Log(Abs(x));
    Log(Abs(2.5));
    Log(Min(1.5, 2.5));
    Log(Max(1.5, 2.5));
    Log(Min(Max(x, -1.0), Abs(x)));
    let d: Double = 2.5;
    let e: Double = -1.5;
    Log(Abs(e));
    Log(Spread(d, e));
    Log(ToString(Max(d, e)));
}
PGY

cat >"$WORK_DIR/float_clamp.pgy" <<'PGY'
func Limit(v: Double, lo: Double, hi: Double) -> Double {
    return Clamp(v, lo, hi);
}

func Main() -> Void {
    Log(ToString(Clamp(5.75, 1.0, 3.0)));
    Log(ToString(Clamp(0.5, 1.0, 3.0)));
    Log(ToString(Clamp(2.0, 1.0, 3.0)));
    let lo: Double = 1.0;
    let hi: Double = 4.0;
    let v: Double = 6.0;
    Log(ToString(Limit(v, lo, hi)));
}
PGY

cat >"$WORK_DIR/float_loop.pgy" <<'PGY'
func Halve(x: Float) -> Float {
    var y: Float = x;
    var steps: Int = 0;
    while y > 1.0 {
        y = y / 2.0;
        steps = steps + 1;
    }
    Log(steps);
    return y;
}

func Main() -> Void {
    var x: Float = 0.0;
    var n: Int = 0;
    while x < 1.0 {
        x = x + 0.25;
        n = n + 1;
    }
    Log(n);
    Log(x);
    let k: Double = 2.5;
    var d: Double = 1.0;
    var i: Int = 0;
    while i < 3 {
        d = d * k;
        i = i + 1;
    }
    Log(d);
    var s: Float = 1.0;
    if n > 3 { s = 2.0; } else { s = 3.0; }
    Log(s);
    Log(Halve(10.0));
}
PGY

cat >"$WORK_DIR/float_parse.pgy" <<'PGY'
func Parse(text: String) -> Float {
    return ToFloat(text);
}

func Main() -> Void {
    Log(ToFloat("6.5"));
    Log(Round(ToFloat("2.6")));
    let digits: String = "0.125";
    Log(Parse(digits) * 8.0);
    Log(ToFloat("2" + ".75"));
    Log(ToFloat("junk"));
    let whole: String = "3";
    Log(ToFloat(whole + ".5"));
    Log(ToFloat("1" + "e2") + 1.0);
}
PGY

cat >"$WORK_DIR/float_cast_range.pgy" <<'PGY'
func Main() -> Void {
    let big: Float = 3000000000.0;
    Log(1);
    Log(big as Int);
    Log(2);
}
PGY

cat >"$WORK_DIR/float_array.pgy" <<'PGY'
func Main() -> Void {
    let xs: Array<Float> = [1.5, 2.25, -0.5];
    Log(xs[1]);
    Log(ArrayLength(xs));
}
PGY

cat >"$WORK_DIR/float_array_two_holders.pgy" <<'PGY'
func Main() -> Void {
    var xs: Array<Float> = [1.5, 2.25];
    let kept: Array<Float> = xs;
    xs = [];
    ArrayPush(xs, 0.5);
    Log(kept[1]);
    Log(ArrayLength(xs));
}
PGY

cat >"$WORK_DIR/float_record.pgy" <<'PGY'
struct Sample {
    weight: Float;
    count: Int;
}

func Scale(s: Sample, k: Float) -> Sample {
    return Sample { weight: s.weight * k, count: s.count + 1 };
}

func Main() -> Void {
    var s: Sample = Sample { weight: 1.5, count: 0 };
    s = Scale(s, 2.0);
    Log(s.weight);
    Log(s.count);
    s.weight = s.weight + 0.25;
    Log(ToString(s.weight));
    let u: Sample = Sample { weight: -1.0, count: 7 };
    Log(u.weight + s.weight);
}
PGY

cat >"$WORK_DIR/double_record.pgy" <<'PGY'
struct Account {
    total: Double;
    rate: Double;
}

func Grow(a: Account) -> Account {
    return Account { total: a.total * a.rate, rate: a.rate };
}

func Main() -> Void {
    let start: Double = 100.0;
    var a: Account = Account { total: start, rate: 1.5 };
    a = Grow(a);
    Log(a.total);
    let b: Account = Account { total: 0.25, rate: -2.0 };
    Log(b.total * b.rate);
}
PGY

cat >"$WORK_DIR/long_literal.pgy" <<'PGY'
func Twice(x: Long) -> Long {
    return x * 2L;
}

func Main() -> Void {
    let n: Long = 5;
    Log(n);
    Log(Twice(7));
    var t: Long = 10L;
    t = -3;
    Log(t);
}
PGY

cat >"$WORK_DIR/float_option.pgy" <<'PGY'
func Half(x: Float) -> Option<Float> {
    if x < 0.0 { return None(); }
    return Some(x / 2.0);
}

func Main() -> Void {
    let h: Option<Float> = Half(3.0);
    if IsSome(h) { Log(UnwrapOption(h)); }
}
PGY

leg_flags() {
    case "$1" in
        native-c) echo "--native-pipeline --backend=c" ;;
        native-llvm) echo "--native-pipeline --backend=llvm" ;;
        default-c) echo "--backend=c" ;;
        default-llvm) echo "--backend=llvm" ;;
        *) fail "unknown leg $1" ;;
    esac
}

# compile NAME LEG: builds WORK_DIR/NAME-LEG.exe, returns the compiler status.
# The direct-c leg is the general emitter's C backend: the self-host MIR of
# NAME projected with --mir-json-backend=c and built with the C compiler.
compile() {
    local name="$1" leg="$2" status=0
    if [[ "$leg" == direct-c ]]; then
        (cd "$ROOT_DIR" && "$DRIVER" --emit-mir-json-verified "$WORK_REL/$name.pgy" \
                -o "$WORK_REL/$name.mir.json" &&
            "$DRIVER" --mir-json-backend=c "$WORK_REL/$name.mir.json" \
                -o "$WORK_REL/$name-direct.c" &&
            ! grep -Fq 'CODEGEN ERROR' "$WORK_REL/$name-direct.c" &&
            "$CC" -std=c11 -D_POSIX_C_SOURCE=200809L -Isrc -Isrc/runtime -pthread \
                "$WORK_REL/$name-direct.c" -o "$WORK_REL/$name-$leg.exe" -lm) \
            >"$WORK_DIR/$name-$leg.compile.log" 2>&1 || status=$?
        return "$status"
    fi
    # shellcheck disable=SC2046
    (cd "$ROOT_DIR" && PGY_SELF_DRIVER_BIN="$DRIVER" \
        "$PGY" "$WORK_REL/$name.pgy" $(leg_flags "$leg") \
        -o "$WORK_REL/$name-$leg.exe") \
        >"$WORK_DIR/$name-$leg.compile.log" 2>&1 || status=$?
    return "$status"
}

# expect_run NAME STDOUT [LEG...]: every leg (default: all five) prints
# STDOUT and exits 0, and the general emitter's C and LLVM print it under
# ASan with leak detection and leak nothing.
expect_run() {
    local name="$1" expected_out="$2" leg status
    shift 2
    local legs=("${LEGS[@]}")
    [[ "$#" -eq 0 ]] || legs=("$@")
    if [[ -n "$expected_out" ]]; then printf '%s\n' "$expected_out" >"$WORK_DIR/$name.expected";
    else : >"$WORK_DIR/$name.expected"; fi
    for leg in "${legs[@]}"; do
        compile "$name" "$leg" ||
            { cat "$WORK_DIR/$name-$leg.compile.log" >&2; fail "$leg did not compile $name"; }
        status=0
        "$WORK_DIR/$name-$leg.exe" >"$WORK_DIR/$name-$leg.out" \
            2>"$WORK_DIR/$name-$leg.err" </dev/null || status=$?
        [[ "$status" == 0 ]] || fail "$leg $name exited $status"
        tr -d '\r' <"$WORK_DIR/$name-$leg.out" >"$WORK_DIR/$name-$leg.out.lf"
        cmp -s "$WORK_DIR/$name.expected" "$WORK_DIR/$name-$leg.out.lf" ||
            { diff -u "$WORK_DIR/$name.expected" "$WORK_DIR/$name-$leg.out.lf" >&2 || true
              fail "$leg $name printed other output"; }
    done
    status=0
    (cd "$ROOT_DIR" && "$CC" -x c -std=c11 -O0 -g -fsanitize=address -fno-omit-frame-pointer \
        -D_POSIX_C_SOURCE=200809L -Isrc -Isrc/runtime -pthread "$WORK_REL/$name-direct.c" \
        -o "$WORK_REL/$name-asan.exe" -lm) >"$WORK_DIR/$name-asan.compile.log" 2>&1 ||
        { cat "$WORK_DIR/$name-asan.compile.log" >&2; fail "$name did not compile with ASan"; }
    (cd "$ROOT_DIR" && "$DRIVER" --mir-json-backend=llvm "$WORK_REL/$name.mir.json" -o "$WORK_REL/$name-direct.ll" &&
        ! grep -Fq 'CODEGEN ERROR' "$WORK_REL/$name-direct.ll") >"$WORK_DIR/$name-llvm.project.log" 2>&1 ||
        { cat "$WORK_DIR/$name-llvm.project.log" >&2; fail "$name: general LLVM projection refused"; }
    sed -E 's/^(define [^{]*\))([^{]*)\{[[:space:]]*$/\1\2 sanitize_address {/' \
        "$WORK_DIR/$name-direct.ll" >"$WORK_DIR/$name-llvm-asan.ll"
    "$CLANG" -g -O0 -fsanitize=address -x ir "$WORK_DIR/$name-llvm-asan.ll" -x none "$runtime_object" -pthread -lm \
        -o "$WORK_DIR/$name-llvm-asan.exe" >"$WORK_DIR/$name-llvm-asan.compile.log" 2>&1 ||
        { cat "$WORK_DIR/$name-llvm-asan.compile.log" >&2; fail "$name: general LLVM did not compile with ASan"; }
    local run
    for run in asan llvm-asan; do
        status=0
        ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 LSAN_OPTIONS=use_stacks=0:use_registers=0 \
            "$WORK_DIR/$name-$run.exe" </dev/null \
            2>"$WORK_DIR/$name-$run.err" | tr -d '\r' >"$WORK_DIR/$name-$run.out" || status=$?
        [[ "$status" == 0 ]] || { cat "$WORK_DIR/$name-$run.err" >&2; fail "$name failed under $run"; }
        cmp -s "$WORK_DIR/$name.expected" "$WORK_DIR/$name-$run.out" || fail "$name printed other output under $run"
    done
}

# expect_panic NAME STDOUT REASON LEG...: each leg prints STDOUT, then stops
# with a nonzero exit and a runtime panic naming REASON.
expect_panic() {
    local name="$1" expected_out="$2" reason="$3" leg status
    shift 3
    printf '%s\n' "$expected_out" >"$WORK_DIR/$name.expected"
    for leg in "$@"; do
        compile "$name" "$leg" ||
            { cat "$WORK_DIR/$name-$leg.compile.log" >&2; fail "$leg did not compile $name"; }
        status=0
        "$WORK_DIR/$name-$leg.exe" >"$WORK_DIR/$name-$leg.out" \
            2>"$WORK_DIR/$name-$leg.err" </dev/null || status=$?
        [[ "$status" != 0 ]] || fail "$leg $name ran past the out-of-range conversion"
        tr -d '\r' <"$WORK_DIR/$name-$leg.out" >"$WORK_DIR/$name-$leg.out.lf"
        cmp -s "$WORK_DIR/$name.expected" "$WORK_DIR/$name-$leg.out.lf" ||
            fail "$leg $name printed other output before the panic"
        cat "$WORK_DIR/$name-$leg.out" "$WORK_DIR/$name-$leg.err" | grep -Fq "$reason" ||
            fail "$leg $name stopped without the $reason panic"
    done
}

# expect_named_refusal NAME NATIVE_STDOUT REASON: native LLVM runs NAME, and
# the default LLVM route refuses it with a CODEGEN ERROR naming REASON and
# writes no program.
expect_named_refusal() {
    local name="$1" native_out="$2" reason="$3"
    compile "$name" native-llvm ||
        { cat "$WORK_DIR/$name-native-llvm.compile.log" >&2; fail "native LLVM refused $name"; }
    "$WORK_DIR/$name-native-llvm.exe" </dev/null | tr -d '\r' >"$WORK_DIR/$name-native-llvm.out" ||
        fail "native LLVM $name failed"
    printf '%s\n' "$native_out" | cmp -s - "$WORK_DIR/$name-native-llvm.out" ||
        fail "native LLVM $name printed other output"
    if compile "$name" default-llvm; then
        fail "default LLVM admitted $name"
    fi
    [[ ! -e "$WORK_DIR/$name-default-llvm.exe" ]] ||
        fail "default LLVM wrote a program for refused $name"
    grep -F "CODEGEN ERROR" "$WORK_DIR/$name-default-llvm.compile.log" | grep -Fq "$reason" ||
        { cat "$WORK_DIR/$name-default-llvm.compile.log" >&2
          fail "default LLVM refused $name without naming $reason"; }
}

expect_run float_ops $'16777216.000000\n16777216.000000\n7.000000\n-0.500000\n-1\n0\n1\n0.333333\nthird\nwhole\ninf\n-inf'
expect_run float_compound $'16777216.000000\n8388608.000000' native-c native-llvm default-llvm direct-c
expect_run double_values $'2.500000\n0.250000\n0.1\ntrue\n-2.500000\n10'
expect_run double_compound '-0.716667' native-c native-llvm default-llvm direct-c
expect_run float_cast $'7\n7.000000\n5000000000.000000\n7\n-2\n14'
expect_run float_text $'2.5\n1.67772e+07\n0.1\n-0\n0.625\nx=2.5'
expect_run float_math $'1.414214\n1024.000000\n3.000000\n-3.000000\n3.000000\n0.479426\n0.877583\n0.546302\n0.523599\n1.047198\n0.785398\n2.356194\n2.718282\n2.302585\n3.000000\n3.000000\n5.000000\n1.000000\n1.41421'
expect_run float_select $'3.750000\n2.500000\n1.500000\n2.500000\n-1.000000\n1.500000\n4.000000\n2.5'
expect_run float_clamp $'3\n1\n2\n4' native-c native-llvm default-llvm direct-c
expect_run float_loop $'4\n1.000000\n15.625000\n2.000000\n4\n0.625000'
expect_run float_parse $'6.500000\n3.000000\n1.000000\n2.750000\n0.000000\n3.500000\n101.000000'
expect_run float_record $'3.000000\n1\n3.25\n2.250000'
expect_run double_record $'150.000000\n-0.500000' native-c default-c default-llvm direct-c
expect_run long_literal $'5\n14\n-3'
expect_run float_option '1.500000'
expect_run float_array $'2.250000\n3'

# The original corpus refusal and observable f32 -> f64 probe are both
# required. Each expect_run executes both native oracles first.
cp "$ROOT_DIR/src/self_hosted/semantic/fixture/valid_float_arith.pgy" "$WORK_DIR/float_widen_original.pgy"
cp "$ROOT_DIR/tests/self_hosted/parity/fixture/floating_value_widening/probes.pgy" "$WORK_DIR/float_widen_probes.pgy"
expect_run float_widen_original ''
expect_run float_widen_probes $'true\ntrue\ntrue\ntrue\ntrue\ntrue\ntrue\ntrue\ntrue\ntrue'

bash "$ROOT_DIR/tests/self_hosted/parity/direct_mir/direct_mir_float_widening_controls.sh" \
    "$ROOT_DIR" "$WORK_REL" "$DRIVER"

expect_panic float_cast_range '1' 'float-to-int conversion out of range' native-c native-llvm default-llvm direct-c

expect_named_refusal float_array_two_holders $'2.250000\n1' 'floating array has no exclusive local retirement'

echo "[$LABEL] 18 programs equal on their legs and leak-free under ASan on general C and LLVM; out-of-range Float as Int panics on 4 legs; 1 neighbour refused by name: PASS"
