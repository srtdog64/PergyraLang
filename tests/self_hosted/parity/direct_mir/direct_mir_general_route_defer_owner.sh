#!/usr/bin/env bash
# A `defer` body on the general route runs at every exit its registration
# reaches: after the return value is computed, before copy-out and cleanup,
# the last registered defer first and the parts of one defer in order. It
# reads parameters and locals as they are at that exit.
# Each positive program prints native's stdout on the general emitter's C and
# LLVM under ASan with leak detection. A defer inside a loop, one that
# reaches a call that ends the process and one that assigns a local are
# refused on both legs with no program written. Native runs each of them.
# What a body may read is the subject of direct_mir_deferred_read_owner.sh.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
pgy_prepend_windows_runtime_paths

LABEL="direct-mir-general-route-defer"
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
WORK_REL=".tmp/self_hosted/direct_mir_general_route_defer"
WORK_DIR="$ROOT_DIR/$WORK_REL"
CC="${PGY_SELFHOST_CC:-gcc}"; CLANG="${PGY_SELFHOST_CLANG:-clang}"

fail() { echo "[$LABEL] $*" >&2; exit 1; }
pgy_require_runnable_binary_here "$LABEL" "$PGY" || exit 1
pgy_require_runnable_binary_here "$LABEL" "$DRIVER" || exit 1

rm -rf "$WORK_DIR"
mkdir -p "$WORK_DIR"
cp "$ROOT_DIR/src/self_hosted/codegen/fixture/defer_scope.pgy" "$WORK_DIR/scope.pgy"
cp "$ROOT_DIR/src/self_hosted/mir_lower/fixture/defer_direct_call.pgy" "$WORK_DIR/direct_call.pgy"
cp "$ROOT_DIR/tests/cases/backend_compare/branch_defer_scope/main.pgy" "$WORK_DIR/branch_scope.pgy"
cp "$ROOT_DIR/tests/cases/function_param_flow_summary/defer_multipart_mutable_exit_valid.pgy" "$WORK_DIR/multipart.pgy"
cp "$ROOT_DIR/tests/cases/backend_compare/loop_defer_continue_current/main.pgy" "$WORK_DIR/loop.pgy"
cp "$ROOT_DIR/examples/defer_test.pgy" "$WORK_DIR/example.pgy"

# The return value's call logs before the deferred body does.
cat >"$WORK_DIR/return_first.pgy" <<'PGY'
func Note(n: Int) -> Int {
    Log(n * 10);
    return n;
}

func Early(x: Int) -> Int {
    defer { Log(x); };
    return Note(x + 1);
}

func Main() -> Void {
    Log(Early(4));
}
PGY

# The last registered defer runs first; one defer's parts run in order.
cat >"$WORK_DIR/lifo_parts.pgy" <<'PGY'
func Main() -> Void {
    defer { Log(1); };
    defer {
        Log(2);
        Log(3);
    };
    Log(0);
}
PGY

# Two returns follow the registration of the second defer, three that of the
# first.
cat >"$WORK_DIR/two_exits.pgy" <<'PGY'
func Pick(n: Int) -> Int {
    defer { Log(9); };
    if n > 5 { return 1; }
    defer {
        Log(7);
        Log(8);
    };
    if n > 0 { return 2; }
    return 3;
}

func Main() -> Void {
    Log(Pick(6));
    Log(Pick(1));
    Log(Pick(0));
}
PGY

# One of the two exits ends the process.
cat >"$WORK_DIR/process_exit.pgy" <<'PGY'
func Pick(n: Int) -> Int {
    defer { Log(9); };
    if n > 0 { Exit(3); }
    return 2;
}

func Main() -> Void {
    Log(Pick(0));
}
PGY

# A String formal is read at the exit as a borrowed value.
cat >"$WORK_DIR/string_formal.pgy" <<'PGY'
func Close(label: String) -> Void {
    defer { Log(label); };
    Log("work");
}

func Main() -> Void {
    Close("done");
}
PGY

# The body writes the local it then reads.
cat >"$WORK_DIR/assigns.pgy" <<'PGY'
func Main() -> Void {
    var n: Int = 1;
    defer { n = n + 1; Log(n); };
    n = 6;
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

# expect_same NAME EXPECTED: native prints EXPECTED (lines joined by spaces),
# and both general legs print the same under ASan with leak detection.
expect_same() {
    local name="$1" expected="$2" run status
    native_stdout "$name"
    [[ "$(tr '\n' ' ' <"$WORK_DIR/$name-native.out" | sed 's/ $//')" == "$expected" ]] ||
        fail "native printed '$(tr '\n' ' ' <"$WORK_DIR/$name-native.out")' for $name, not '$expected'"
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

# expect_refused NAME STAGE: native runs NAME, and both general legs refuse
# it at routine admission STAGE and write no program.
expect_refused() {
    local name="$1" stage="$2" leg
    native_stdout "$name"
    (cd "$ROOT_DIR" && "$DRIVER" --emit-mir-json-verified "$WORK_REL/$name.pgy" -o "$WORK_REL/$name.mir.json") \
        >"$WORK_DIR/$name-mir.log" 2>&1 || fail "self-host front end did not emit MIR for $name"
    for leg in c llvm; do
        rm -f "$WORK_DIR/$name-direct.$leg"
        if (cd "$ROOT_DIR" && "$DRIVER" --mir-json-backend=$leg "$WORK_REL/$name.mir.json" \
                -o "$WORK_REL/$name-direct.$leg") >"$WORK_DIR/$name-$leg.log" 2>&1; then
            fail "general $leg admitted $name"
        fi
        grep -Fq "stage=$stage " "$WORK_DIR/$name-$leg.log" ||
            { cat "$WORK_DIR/$name-$leg.log" >&2; fail "general $leg refused $name for another reason"; }
        [[ ! -s "$WORK_DIR/$name-direct.$leg" ]] || fail "general $leg wrote a program for refused $name"
    done
}

expect_same scope "enter work cleanup 7 middle last"
expect_same direct_call "work done"
expect_same branch_scope "2 1"
expect_same example "entering working exiting"
expect_same return_first "50 4 5"
expect_same lifo_parts "0 2 3 1"
expect_same multipart "2 3 7"
expect_same string_formal "work done"
expect_same two_exits "9 1 7 8 9 2 7 8 9 3"
expect_refused loop defer_exit
expect_refused process_exit defer_exit
expect_refused assigns defer_body

echo "[$LABEL] PASS: 9 programs run their defers at the routine exits on general C and LLVM as native does; a defer in a loop, one reaching a process exit and one assigning a local are refused"
