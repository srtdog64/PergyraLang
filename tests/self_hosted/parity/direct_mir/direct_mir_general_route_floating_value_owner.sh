#!/usr/bin/env bash
# The general direct-MIR route emits Float values: literals, + - * / and
# unary -, the six comparisons, compound assignment, formals and results.
# Float is f32 on both native backends, so the general LLVM route keeps it
# in an f32 register and the general C route writes a literal as native C
# does, the cast of its double value; 16777217 then rounds to 16777216 on
# every leg, and adding 1 to 16777216 leaves it unchanged. The general LLVM
# route refused every Float operator before.
# Each positive runs on native C/LLVM, the default C/LLVM routes and the
# general emitter's C backend with the same stdout, and the general
# emitter's C runs under ASan. Compound assignment runs on every leg but
# default C, whose MIR-to-AST round trip refuses a Float compound assignment.
# Native C and LLVM disagree on `!=` of a NaN (C true, LLVM false), so no
# program here compares a NaN.
# Each negative neighbour runs on native LLVM and stays refused by the
# default LLVM route with a CODEGEN ERROR naming what it does not emit: a
# Double local and ToString of a Float.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
pgy_prepend_windows_runtime_paths

LABEL="direct-mir-general-route-floating-value"
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
WORK_REL=".tmp/self_hosted/direct_mir_general_route_floating_value"
WORK_DIR="$ROOT_DIR/$WORK_REL"
CC="${PGY_SELFHOST_CC:-gcc}"
LEGS=(native-c native-llvm default-c default-llvm direct-c)

fail() { echo "[$LABEL] $*" >&2; exit 1; }
pgy_require_runnable_binary_here "$LABEL" "$PGY" || exit 1
pgy_require_runnable_binary_here "$LABEL" "$DRIVER" || exit 1

rm -rf "$WORK_DIR"
mkdir -p "$WORK_DIR"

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

cat >"$WORK_DIR/double_local.pgy" <<'PGY'
func Main() -> Void {
    let d: Double = 2.5;
    Log(d);
}
PGY

cat >"$WORK_DIR/float_text.pgy" <<'PGY'
func Main() -> Void {
    let x: Float = 2.5;
    Log(ToString(x));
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
# STDOUT and exits 0, and the general emitter's C prints it under ASan.
expect_run() {
    local name="$1" expected_out="$2" leg status
    shift 2
    local legs=("${LEGS[@]}")
    [[ "$#" -eq 0 ]] || legs=("$@")
    printf '%s\n' "$expected_out" >"$WORK_DIR/$name.expected"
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
    ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 "$WORK_DIR/$name-asan.exe" </dev/null \
        2>"$WORK_DIR/$name-asan.err" | tr -d '\r' >"$WORK_DIR/$name-asan.out" || status=$?
    [[ "$status" == 0 ]] || { cat "$WORK_DIR/$name-asan.err" >&2; fail "$name failed under ASan"; }
    cmp -s "$WORK_DIR/$name.expected" "$WORK_DIR/$name-asan.out" || fail "$name printed other output under ASan"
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

expect_named_refusal double_local '2.500000' 'local=d type=Double'
expect_named_refusal float_text '2.5' 'stage=builtin-call'

echo "[$LABEL] 2 Float programs equal on their legs and under ASan; 2 neighbours refused by name: PASS"
