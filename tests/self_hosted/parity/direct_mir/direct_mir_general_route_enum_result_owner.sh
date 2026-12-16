#!/usr/bin/env bash
# A Result<P, E> whose error E is a payload-free enum is one by-value tagged
# value on the general route: a routine may take it as a value formal, match
# a formal or a local on Ok and Err, return from every arm, and build it with
# a bare variant name as the Err argument, the constructor's expected Result
# type (from its own call argument or the routine result) naming the enum.
# An Option<Int> is matched the same way: on a formal, and with every arm
# returning so the routine needs no return after the match.
# Each positive program prints native's stdout on the general emitter's C and
# LLVM under ASan with leak detection. A Result whose error is a String has
# no release plan on this route and is refused, with no program written.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
pgy_prepend_windows_runtime_paths

LABEL="direct-mir-general-route-enum-result"
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
WORK_REL=".tmp/self_hosted/direct_mir_general_route_enum_result"
WORK_DIR="$ROOT_DIR/$WORK_REL"
CC="${PGY_SELFHOST_CC:-gcc}"; CLANG="${PGY_SELFHOST_CLANG:-clang}"

fail() { echo "[$LABEL] $*" >&2; exit 1; }
pgy_require_runnable_binary_here "$LABEL" "$PGY" || exit 1
pgy_require_runnable_binary_here "$LABEL" "$DRIVER" || exit 1

rm -rf "$WORK_DIR"
mkdir -p "$WORK_DIR"
CASES="$ROOT_DIR/tests/cases/backend_compare"
cp "$CASES/result_basic_chain/main.pgy" "$WORK_DIR/chain.pgy"
cp "$CASES/result_err_enum_nested_match/main.pgy" "$WORK_DIR/nested_match.pgy"
cp "$CASES/option_returned_from_match/main.pgy" "$WORK_DIR/option_formal.pgy"
cp "$CASES/method_returning_option/main.pgy" "$WORK_DIR/option_arms_return.pgy"

# Every arm returns; the Ok payload feeds a call; a bare variant fills Err
# both at a return and as the argument of a call taking the Result.
cat >"$WORK_DIR/arms_return.pgy" <<'PGY'
enum DivErr { DivByZero, Overflow }

func SafeDiv(a: Int, b: Int) -> Result<Int, DivErr> {
    if b == 0 { return Err(DivByZero); }
    return Ok(a / b);
}

func Twice(a: Int) -> Int { return a * 2; }

func Next(a: Int, b: Int) -> Result<Int, DivErr> {
    match SafeDiv(a, b) {
        case Ok(x): return Ok(Twice(x) + 1);
        case Err(e): return Err(e);
    }
}

func Tag(r: Result<Int, DivErr>) -> Int {
    match r {
        case Ok(v): return v;
        case Err(e):
            match e {
                case DivByZero: return -1;
                case Overflow: return -2;
            }
    }
}

func Main() -> Void {
    Log(Tag(Next(10, 2)));
    Log(Tag(Next(10, 0)));
    Log(Tag(Err(Overflow)));
    Log(Tag(Ok(7)));
}
PGY

# A Result with a String error passed by value.
cat >"$WORK_DIR/string_error.pgy" <<'PGY'
func Check(n: Int) -> Result<Int, String> {
    if n < 0 { return Err("negative"); }
    return Ok(n);
}

func Show(r: Result<Int, String>) -> Int {
    if IsOk(r) { return Unwrap(r); }
    return -1;
}

func Main() -> Void {
    Log(Show(Check(3)));
    Log(Show(Check(-3)));
}
PGY

"$CLANG" -DPGY_LLVM_ENABLED -I"$ROOT_DIR/src" -I"$ROOT_DIR/src/runtime" \
    -c "$ROOT_DIR/src/runtime/pgy_runtime_lib.c" -o "$WORK_DIR/runtime.o" 2>/dev/null ||
    fail "runtime object did not compile"

# native_stdout NAME: native C and LLVM print one stdout, kept as NAME-native.out.
native_stdout() {
    local name="$1" leg
    for leg in c llvm; do
        (cd "$ROOT_DIR" && "$PGY" "$WORK_REL/$name.pgy" --native-pipeline --backend=$leg \
            -o "$WORK_REL/$name-native-$leg.exe") >"$WORK_DIR/$name-native-$leg.log" 2>&1 ||
            fail "native $leg did not compile $name"
        "$WORK_DIR/$name-native-$leg.exe" </dev/null | tr -d '\r' >"$WORK_DIR/$name-native-$leg.out" ||
            fail "native $leg $name failed"
    done
    cmp -s "$WORK_DIR/$name-native-c.out" "$WORK_DIR/$name-native-llvm.out" || fail "native C and LLVM differ on $name"
    cp "$WORK_DIR/$name-native-c.out" "$WORK_DIR/$name-native.out"
}

# expect_same NAME: both general legs print native's stdout under ASan with
# leak detection, and leak nothing.
expect_same() {
    local name="$1" run status
    native_stdout "$name"
    (cd "$ROOT_DIR" && "$DRIVER" --emit-mir-json-verified "$WORK_REL/$name.pgy" -o "$WORK_REL/$name.mir.json" &&
        "$DRIVER" --mir-json-backend=c "$WORK_REL/$name.mir.json" -o "$WORK_REL/$name-direct.c" &&
        "$DRIVER" --mir-json-backend=llvm "$WORK_REL/$name.mir.json" -o "$WORK_REL/$name-direct.ll") \
        >"$WORK_DIR/$name-direct.log" 2>&1 || { cat "$WORK_DIR/$name-direct.log" >&2; fail "general route did not emit $name"; }
    ! grep -Fq 'CODEGEN ERROR' "$WORK_DIR/$name-direct.c" "$WORK_DIR/$name-direct.ll" || fail "general route refused $name"
    (cd "$ROOT_DIR" && "$CC" -x c -std=c11 -O0 -g -fsanitize=address -fno-omit-frame-pointer \
        -D_POSIX_C_SOURCE=200809L -Isrc -Isrc/runtime -pthread "$WORK_REL/$name-direct.c" \
        -o "$WORK_REL/$name-c-asan.exe" -lm) >"$WORK_DIR/$name-c-asan.compile.log" 2>&1 ||
        fail "general C of $name did not compile"
    sed -E 's/^(define [^{]*\))([^{]*)\{[[:space:]]*$/\1\2 sanitize_address {/' \
        "$WORK_DIR/$name-direct.ll" >"$WORK_DIR/$name-llvm-asan.ll"
    "$CLANG" -g -O0 -fsanitize=address -x ir "$WORK_DIR/$name-llvm-asan.ll" -x none "$WORK_DIR/runtime.o" -pthread -lm \
        -o "$WORK_DIR/$name-llvm-asan.exe" >"$WORK_DIR/$name-llvm-asan.compile.log" 2>&1 ||
        fail "general LLVM of $name did not compile with ASan"
    for run in c-asan llvm-asan; do
        status=0
        ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 LSAN_OPTIONS=use_stacks=0:use_registers=0 \
            "$WORK_DIR/$name-$run.exe" </dev/null \
            2>"$WORK_DIR/$name-$run.err" | tr -d '\r' >"$WORK_DIR/$name-$run.out" || status=$?
        [[ "$status" == 0 ]] && ! grep -q 'ERROR: \(AddressSanitizer\|LeakSanitizer\)' "$WORK_DIR/$name-$run.err" ||
            { cat "$WORK_DIR/$name-$run.err" >&2; fail "$name failed or leaked under $run"; }
        cmp -s "$WORK_DIR/$name-native.out" "$WORK_DIR/$name-$run.out" ||
            { diff -u "$WORK_DIR/$name-native.out" "$WORK_DIR/$name-$run.out" >&2 || true
              fail "$run $name runs unlike native"; }
    done
}

# expect_refused NAME REASON: native runs NAME, and both general legs refuse
# it with a CODEGEN ERROR naming REASON and write no program.
expect_refused() {
    local name="$1" reason="$2" leg
    native_stdout "$name"
    (cd "$ROOT_DIR" && "$DRIVER" --emit-mir-json-verified "$WORK_REL/$name.pgy" -o "$WORK_REL/$name.mir.json") \
        >"$WORK_DIR/$name-mir.log" 2>&1 || fail "self-host front end did not emit MIR for $name"
    for leg in c llvm; do
        rm -f "$WORK_DIR/$name-direct.$leg"
        if (cd "$ROOT_DIR" && "$DRIVER" --mir-json-backend=$leg "$WORK_REL/$name.mir.json" \
                -o "$WORK_REL/$name-direct.$leg") >"$WORK_DIR/$name-$leg.log" 2>&1; then
            fail "general $leg admitted $name"
        fi
        grep -Fq "CODEGEN ERROR: $reason" "$WORK_DIR/$name-$leg.log" ||
            { cat "$WORK_DIR/$name-$leg.log" >&2; fail "general $leg refused $name for another reason"; }
        [[ ! -s "$WORK_DIR/$name-direct.$leg" ]] || fail "general $leg wrote a program for refused $name"
    done
}

expect_same chain
expect_same nested_match
expect_same arms_return
expect_same option_formal
expect_same option_arms_return
expect_refused string_error \
    'direct MIR scalar CFG program expression admission is invalid: stage=admitted-type node=11 row=1 source=AST_CALL'
echo "[$LABEL] 3 programs pass and match a Result with an enum error and 2 match an Option<Int> on general C and LLVM under ASan without a leak; a String error stays refused: PASS"
