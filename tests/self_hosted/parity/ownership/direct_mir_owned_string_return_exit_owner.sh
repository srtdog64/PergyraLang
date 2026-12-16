#!/usr/bin/env bash
# A String local that a routine returns unchanged at some exits is released
# at its other exits (owned_string_return_exit_owner.pgy), and a fresh String
# written by Print is released after the write. The released program runs on
# the general route's C and LLVM under ASan with leak detection and prints
# native's stdout. A mixed result is read through a local: its provenance
# is not Owned, so an observer may not free it directly. In the kept
# program each returned local also escapes another way (an alias, a call
# argument, a record field), so it stays unreleased: both legs must run it
# like native with no use after free.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
pgy_prepend_windows_runtime_paths

LABEL="direct-mir-owned-string-return-exit"
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
WORK_REL=".tmp/self_hosted/direct_mir_owned_string_return_exit"
WORK_DIR="$ROOT_DIR/$WORK_REL"
CC="${PGY_SELFHOST_CC:-gcc}"; CLANG="${PGY_SELFHOST_CLANG:-clang}"

fail() { echo "[$LABEL] $*" >&2; exit 1; }
pgy_require_runnable_binary_here "$LABEL" "$PGY" || exit 1
pgy_require_runnable_binary_here "$LABEL" "$DRIVER" || exit 1

rm -rf "$WORK_DIR"
mkdir -p "$WORK_DIR"

# Each returned local is read only, so the exits that do not return it free
# it; an owned call result read by StringLength is freed after the read.
cat >"$WORK_DIR/released.pgy" <<'PGY'
func Make(n: Int) -> String {
    return Concat("m", ToString(n));
}

func Trim(text: String) -> String {
    if StringLength(text) > 1 { return Substring(text, 1, 1); }
    return text;
}

func Use(flag: Bool, n: Int) -> String {
    let t: String = Make(n);
    if flag { return t; }
    return Concat(t, "!");
}

func Mixed(flag: Bool, text: String) -> String {
    let t: String = Trim(text);
    if flag { return t; }
    return Concat(t, "?");
}

func Looped(limit: Int) -> String {
    var i: Int = 0;
    while i < limit {
        let t: String = Make(i);
        if StringLength(t) > 2 { return t; }
        i = i + 1;
    }
    return "none";
}

func EarlyExit(flag: Bool, n: Int) -> String {
    if n < 0 { return "negative"; }
    let t: String = Make(n);
    if flag { return t; }
    Print(Concat("p ", t));
    Log(Concat("seen ", t));
    return Concat(t, "!");
}

func Main() -> Int {
    var total: Int = 0;
    var round: Int = 0;
    while round < 12 {
        let even: Bool = round % 2 == 0;
        Print(ToString(round));
        total = total + StringLength(Use(even, round));
        let mixed: String = Mixed(even, "xyz");
        total = total + StringLength(mixed);
        total = total + StringLength(Looped(round));
        total = total + StringLength(EarlyExit(even, round - 3));
        round = round + 1;
    }
    Print(ToString(total));
    return 0;
}
PGY

# Each returned local also escapes, so no exit may free it.
cat >"$WORK_DIR/kept.pgy" <<'PGY'
struct Box {
    text: String;
    n: Int;
}

func Make(n: Int) -> String {
    return Concat("k", ToString(n));
}

func Pick(a: String, b: String, first: Bool) -> String {
    if first { return a; }
    return b;
}

func Aliased(flag: Bool, n: Int) -> String {
    let t: String = Make(n);
    if flag { return t; }
    let u: String = t;
    return u;
}

func Passed(flag: Bool, n: Int) -> String {
    let t: String = Make(n);
    if flag { return t; }
    return Pick(t, "other", n % 2 == 0);
}

func Boxed(flag: Bool, n: Int) -> Box {
    let t: String = Make(n);
    if flag { return Box(t, 1); }
    return Box(Concat(t, "?"), 2);
}

func Main() -> Int {
    var round: Int = 0;
    while round < 8 {
        let even: Bool = round % 2 == 0;
        Print(Aliased(even, round));
        Print(Passed(even, round));
        let box: Box = Boxed(even, round);
        Print(box.text);
        round = round + 1;
    }
    return 0;
}
PGY

"$CLANG" -DPGY_LLVM_ENABLED -I"$ROOT_DIR/src" -I"$ROOT_DIR/src/runtime" \
    -c "$ROOT_DIR/src/runtime/pgy_runtime_lib.c" -o "$WORK_DIR/runtime.o" 2>/dev/null ||
    fail "runtime object did not compile"

# expect_native NAME LEAKS: native C and LLVM print one stdout; both general
# legs print it under ASan, with leak detection when LEAKS is 1.
expect_native() {
    local name="$1" leaks="$2" leg run status
    for leg in c llvm; do
        (cd "$ROOT_DIR" && "$PGY" "$WORK_REL/$name.pgy" --native-pipeline --backend=$leg \
            -o "$WORK_REL/$name-native-$leg.exe") >"$WORK_DIR/$name-native-$leg.log" 2>&1 ||
            fail "native $leg did not compile $name"
        "$WORK_DIR/$name-native-$leg.exe" </dev/null | tr -d '\r' >"$WORK_DIR/$name-native-$leg.out" ||
            fail "native $leg $name failed"
    done
    cmp -s "$WORK_DIR/$name-native-c.out" "$WORK_DIR/$name-native-llvm.out" || fail "native C and LLVM differ on $name"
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
        ASAN_OPTIONS=detect_leaks=$leaks:halt_on_error=1 "$WORK_DIR/$name-$run.exe" </dev/null \
            2>"$WORK_DIR/$name-$run.err" | tr -d '\r' >"$WORK_DIR/$name-$run.out" || status=$?
        [[ "$status" == 0 ]] && ! grep -q 'ERROR: \(Address\|Leak\)Sanitizer' "$WORK_DIR/$name-$run.err" ||
            { cat "$WORK_DIR/$name-$run.err" >&2; fail "$name failed under $run"; }
        cmp -s "$WORK_DIR/$name-native-c.out" "$WORK_DIR/$name-$run.out" ||
            { diff -u "$WORK_DIR/$name-native-c.out" "$WORK_DIR/$name-$run.out" >&2 || true
              fail "$run $name runs unlike native"; }
    done
}

expect_native released 1
expect_native kept 0
echo "[$LABEL] returned String locals and Print text are freed at the other exits on general C and LLVM with no leak; escaping locals stay live with no use after free: PASS"
