#!/usr/bin/env bash
# A whole rebind of an inout Array formal (`xs = Clone(xs)`, `xs = ys`,
# `xs = [7, 8, 9]`) writes a new value to the formal; it is not an indexed
# store. The indexed assignment fact owner
# (direct_mir_scalar_program_indexed_assignment_fact_owner.pgy) leaves it to
# the value-definition path instead of failing the routine's admission, so
# the installed driver compiles these routines on default C and LLVM and
# both print native C's stdout. The general route's C and LLVM also run
# under ASan with no memory error. A rebind of an inout Array<String> to
# another formal's storage shares that storage between two names of the
# caller, so no exit releases it. Growing it under one name and reading it
# under the other is refused by the general route's C and LLVM.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
pgy_prepend_windows_runtime_paths

LABEL="direct-mir-inout-formal-rebind"
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
export PGY_SELF_DRIVER_BIN="$DRIVER"
WORK_REL=".tmp/self_hosted/direct_mir_inout_formal_rebind"
WORK_DIR="$ROOT_DIR/$WORK_REL"
CC="${PGY_SELFHOST_CC:-gcc}"; CLANG="${PGY_SELFHOST_CLANG:-clang}"

fail() { echo "[$LABEL] $*" >&2; exit 1; }
pgy_require_runnable_binary_here "$LABEL" "$PGY" || exit 1
pgy_require_runnable_binary_here "$LABEL" "$DRIVER" || exit 1

rm -rf "$WORK_DIR"
mkdir -p "$WORK_DIR"

cat >"$WORK_DIR/rebind.pgy" <<'PGY'
func Touch(inout xs: Array<Int>) -> Int {
    xs = Clone(xs);
    ArrayPush(xs, 4);
    xs[0] = 9;
    return ArrayLength(xs);
}
func Take(inout xs: Array<Int>, ys: Array<Int>) -> Int {
    xs = ys;
    return ArrayLength(xs);
}
func Reset(inout xs: Array<Int>) -> Int {
    xs = [7, 8, 9];
    return ArrayLength(xs);
}
func Words(inout ws: Array<String>) -> Int {
    ws = Clone(ws);
    ArrayPush(ws, "z");
    return ArrayLength(ws);
}
func Main() -> Int {
    var a: Array<Int> = [1, 2];
    Log(Touch(a));
    Log(a[0]);
    Log(ArrayLength(a));
    var c: Array<Int> = [1];
    let d: Array<Int> = [5, 6, 7];
    Log(Take(c, d));
    Log(c[2]);
    var e: Array<Int> = [1, 2];
    Log(Reset(e));
    Log(e[2]);
    var w: Array<String> = ["p"];
    Log(Words(w));
    Log(ArrayLength(w));
    return 0;
}
PGY

cat >"$WORK_DIR/shared_grown.pgy" <<'PGY'
func Take(inout xs: Array<Int>, ys: Array<Int>) -> Int {
    xs = ys;
    return ArrayLength(xs);
}
func Main() -> Int {
    var a: Array<Int> = [1];
    let b: Array<Int> = [2, 3];
    Log(Take(a, b));
    ArrayPush(a, 5);
    Log(ArrayLength(a));
    Log(b[0]);
    return 0;
}
PGY

cat >"$WORK_DIR/shared_words.pgy" <<'PGY'
func Take(inout xs: Array<String>, ys: Array<String>) -> Int {
    xs = ys;
    return ArrayLength(xs);
}
func Main() -> Int {
    var a: Array<String> = ["p"];
    let b: Array<String> = ["q", "r"];
    Log(Take(a, b));
    Log(ArrayLength(a));
    Log(b[0]);
    return 0;
}
PGY

# compile NAME ROUTE BACKEND OUT: ROUTE native runs the in-process native
# pipeline, ROUTE default the installed self-host driver.
compile() {
    local name="$1" route="$2" backend="$3" out="$4" flags=()
    [[ "$route" == native ]] && flags=(--native-pipeline)
    (cd "$ROOT_DIR" && "$PGY" "$WORK_REL/$name.pgy" ${flags[@]+"${flags[@]}"} --backend="$backend" \
        -o "$WORK_REL/$out") >"$WORK_DIR/$out.log" 2>&1
}

"$CLANG" -DPGY_LLVM_ENABLED -I"$ROOT_DIR/src" -I"$ROOT_DIR/src/runtime" \
    -c "$ROOT_DIR/src/runtime/pgy_runtime_lib.c" -o "$WORK_DIR/runtime.o" 2>/dev/null ||
    fail "runtime object did not compile"

for name in rebind shared_words; do
compile "$name" native c "$name-native-c.exe" || fail "native C did not compile $name"
"$WORK_DIR/$name-native-c.exe" </dev/null | tr -d '\r' >"$WORK_DIR/$name-native-c.out" || fail "native C $name failed"
for leg in c llvm; do
    compile "$name" default "$leg" "$name-default-$leg.exe" ||
        { cat "$WORK_DIR/$name-default-$leg.exe.log" >&2; fail "default $leg refused $name"; }
    "$WORK_DIR/$name-default-$leg.exe" </dev/null | tr -d '\r' >"$WORK_DIR/$name-default-$leg.out" ||
        fail "default $leg $name failed"
    cmp -s "$WORK_DIR/$name-native-c.out" "$WORK_DIR/$name-default-$leg.out" ||
        { diff -u "$WORK_DIR/$name-native-c.out" "$WORK_DIR/$name-default-$leg.out" >&2 || true
          fail "default $leg $name runs unlike native C"; }
done
(cd "$ROOT_DIR" && "$DRIVER" --emit-mir-json-verified "$WORK_REL/$name.pgy" -o "$WORK_REL/$name.mir.json" &&
    "$DRIVER" --mir-json-backend=c "$WORK_REL/$name.mir.json" -o "$WORK_REL/$name-direct.c" &&
    "$DRIVER" --mir-json-backend=llvm "$WORK_REL/$name.mir.json" -o "$WORK_REL/$name-direct.ll") \
    >"$WORK_DIR/$name-direct.log" 2>&1 || { cat "$WORK_DIR/$name-direct.log" >&2; fail "general route did not emit $name"; }
! grep -Fq 'CODEGEN ERROR' "$WORK_DIR/$name-direct.c" "$WORK_DIR/$name-direct.ll" || fail "general route refused $name"
(cd "$ROOT_DIR" && "$CC" -x c -std=c11 -O0 -g -fsanitize=address,undefined -fno-omit-frame-pointer \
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
    ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 "$WORK_DIR/$name-$run.exe" </dev/null \
        2>"$WORK_DIR/$name-$run.err" | tr -d '\r' >"$WORK_DIR/$name-$run.out" || status=$?
    [[ "$status" == 0 ]] && ! grep -q 'ERROR: AddressSanitizer\|runtime error' "$WORK_DIR/$name-$run.err" ||
        { cat "$WORK_DIR/$name-$run.err" >&2; fail "$name failed under $run"; }
    cmp -s "$WORK_DIR/$name-native-c.out" "$WORK_DIR/$name-$run.out" || fail "$run $name runs unlike native C"
done
done

(cd "$ROOT_DIR" && "$DRIVER" --emit-mir-json-verified "$WORK_REL/shared_grown.pgy" -o "$WORK_REL/shared_grown.mir.json") \
    >"$WORK_DIR/shared_grown.log" 2>&1 || fail "the MIR producer refused shared_grown"
for leg in c llvm; do
    if (cd "$ROOT_DIR" && "$DRIVER" "--mir-json-backend=$leg" "$WORK_REL/shared_grown.mir.json" \
        -o "$WORK_REL/shared_grown.$leg") >"$WORK_DIR/shared_grown.$leg.log" 2>&1; then
        fail "general $leg admitted shared_grown"
    fi
    [[ ! -e "$WORK_DIR/shared_grown.$leg" ]] || fail "general $leg published shared_grown"
    grep -Fq 'storage is reached through a name after its backing was grown' "$WORK_DIR/shared_grown.$leg.log" ||
        { cat "$WORK_DIR/shared_grown.$leg.log" >&2; fail "general $leg refused shared_grown for another reason"; }
done
echo "[$LABEL] whole rebinds of inout Array formals run like native C on default C and LLVM and under ASan on the general route; a shared rebind grown under one name stays refused: PASS"
