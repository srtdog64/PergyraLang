#!/usr/bin/env bash
# A String result that borrows a formal is valid only while the actual
# argument is. direct_mir_scalar_program_string_result_lending_owner.pgy
# records which formal a lent result borrows and maps it through each call:
# a caller that passes a formal of its own lends that formal in turn, and one
# that passes its own record or Array and returns the result is unproved.
# Each positive pushes lent, mixed or owned call results into an Array<String>
# and prints native's stdout on the general route's C and LLVM under ASan
# (the original of a copied mixed result leaks as on native, so leaks are not
# checked here). Each negative returns a borrow of a local that is released
# when its routine exits; native runs it, and both general legs refuse the
# push of that result at readiness 26 and write no program.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
pgy_prepend_windows_runtime_paths

LABEL="direct-mir-string-result-lending"
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
WORK_REL=".tmp/self_hosted/direct_mir_string_result_lending"
WORK_DIR="$ROOT_DIR/$WORK_REL"
CC="${PGY_SELFHOST_CC:-gcc}"; CLANG="${PGY_SELFHOST_CLANG:-clang}"

fail() { echo "[$LABEL] $*" >&2; exit 1; }
pgy_require_runnable_binary_here "$LABEL" "$PGY" || exit 1
pgy_require_runnable_binary_here "$LABEL" "$DRIVER" || exit 1

rm -rf "$WORK_DIR"
mkdir -p "$WORK_DIR"

# An element and a field of a readonly ref record formal are lent; a
# self-recursive Concat is owned.
cat >"$WORK_DIR/ref_formal_paths.pgy" <<'PGY'
struct Table {
    names: Array<String>;
    title: String;
}

func NameAt(ref table: Table, i: Int) -> String {
    if i < 0 || i >= ArrayLength(table.names) { return ""; }
    return table.names[i];
}

func TitleOf(ref table: Table) -> String {
    return table.title;
}

func Depth(text: String, n: Int) -> String {
    if n <= 0 { return Concat(text, "."); }
    return Depth(text, n - 1);
}

func Collect(ref table: Table, seed: Int) -> Int {
    var out: Array<String> = [];
    ArrayPush(out, NameAt(table, 1));
    ArrayPush(out, NameAt(table, 7));
    ArrayPush(out, TitleOf(table));
    ArrayPush(out, Depth("ab", 3));
    var total: Int = seed;
    var i: Int = 0;
    while i < ArrayLength(out) {
        total = total + StringLength(out[i]);
        i = i + 1;
    }
    return total;
}

func Main() -> Int {
    let table: Table = Table(["zero", "one", "two"], "Title");
    var sum: Int = 0;
    var round: Int = 0;
    while round < 10 {
        sum = sum + Collect(table, round);
        round = round + 1;
    }
    Print(ToString(sum));
    return 0;
}
PGY

# A self-call passes the same formal on, so the routine still lends it.
cat >"$WORK_DIR/self_call_passes_formal.pgy" <<'PGY'
struct Table {
    names: Array<String>;
    title: String;
}

func Walk(ref table: Table, i: Int) -> String {
    if i <= 0 { return table.names[0]; }
    return Walk(table, i - 1);
}

func Main() -> Int {
    var names: Array<String> = [];
    ArrayPush(names, Concat("a", "b"));
    let table: Table = Table(names, "T");
    var total: Int = 0;
    var round: Int = 0;
    while round < 10 {
        var out: Array<String> = [];
        ArrayPush(out, Walk(table, round));
        var i: Int = 0;
        while i < ArrayLength(out) {
            total = total + StringLength(out[i]);
            i = i + 1;
        }
        round = round + 1;
    }
    Print(ToString(total));
    return 0;
}
PGY

# The payload of an Option<String> result is traced through Some and the
# local that holds it; a local with several definitions joins them.
cat >"$WORK_DIR/option_payload_and_joined_local.pgy" <<'PGY'
func FieldOpt(text: String, key: String) -> Option<String> {
    let at: Int = StringIndexOf(text, key);
    if at < 0 { return None(); }
    return Some(Substring(text, at, StringLength(key)));
}

func FieldAt(text: String, key: String) -> String {
    let value: Option<String> = FieldOpt(text, key);
    if !IsSome(value) { return ""; }
    return UnwrapOption(value);
}

func Joined(parts: Array<String>) -> String {
    var out: String = "";
    var i: Int = 0;
    while i < ArrayLength(parts) {
        if i > 0 { out = Concat(out, ","); }
        out = Concat(out, parts[i]);
        i = i + 1;
    }
    return out;
}

func Collect(seed: Int) -> Int {
    var names: Array<String> = [];
    ArrayPush(names, FieldAt("alpha beta", "beta"));
    ArrayPush(names, FieldAt("alpha beta", "gamma"));
    ArrayPush(names, Joined(["a", "b", "c"]));
    var total: Int = seed;
    var i: Int = 0;
    while i < ArrayLength(names) {
        total = total + StringLength(names[i]);
        i = i + 1;
    }
    return total;
}

func Main() -> Int {
    var sum: Int = 0;
    var round: Int = 0;
    while round < 20 {
        sum = sum + Collect(round);
        round = round + 1;
    }
    Print(ToString(sum));
    return 0;
}
PGY

# local_lender NAME LENDER BODY: Make builds a record local, borrows from it
# through LENDER's formal in BODY and returns the borrow; Main pushes it.
local_lender() {
    local name="$1" lender="$2" body="$3"
    cat >"$WORK_DIR/$name.pgy" <<PGY
struct Table {
    names: Array<String>;
    title: String;
}

$lender

func Make(n: Int) -> String {
    var names: Array<String> = [];
    ArrayPush(names, Concat("x", ToString(n)));
    let table: Table = Table(names, "T");
$body
}

func Main() -> Int {
    var total: Int = 0;
    var round: Int = 0;
    while round < 10 {
        var out: Array<String> = [];
        ArrayPush(out, Make(round));
        ArrayPush(out, Make(round + 100));
        var i: Int = 0;
        while i < ArrayLength(out) {
            total = total + StringLength(out[i]);
            i = i + 1;
        }
        round = round + 1;
    }
    Print(ToString(total));
    return 0;
}
PGY
}

option_lender='func NameOpt(ref table: Table, i: Int) -> Option<String> {
    if i < 0 || i >= ArrayLength(table.names) { return None; }
    return Some(table.names[i]);
}'
local_lender option_payload_of_local "$option_lender" '    return UnwrapOption(NameOpt(table, 0));'
local_lender option_local_of_local "$option_lender" '    let value: Option<String> = NameOpt(table, 0);
    if !IsSome(value) { return "-"; }
    return UnwrapOption(value);'
local_lender value_formal_field_of_local 'func NameAt(table: Table, i: Int) -> String {
    return table.names[i];
}' '    return NameAt(table, 0);'

# A self-call passes a local the routine releases where the formal was lent.
cat >"$WORK_DIR/self_call_passes_local.pgy" <<'PGY'
struct Table {
    names: Array<String>;
    title: String;
}

func Bad(ref table: Table, i: Int) -> String {
    if i <= 0 { return table.names[0]; }
    var names: Array<String> = [];
    ArrayPush(names, Concat("z", ToString(i)));
    let held: Table = Table(names, "L");
    return Bad(held, i - 1);
}

func Main() -> Int {
    var names: Array<String> = [];
    ArrayPush(names, Concat("a", "b"));
    let table: Table = Table(names, "T");
    var total: Int = 0;
    var round: Int = 0;
    while round < 10 {
        var out: Array<String> = [];
        ArrayPush(out, Bad(table, round));
        var i: Int = 0;
        while i < ArrayLength(out) {
            total = total + StringLength(out[i]);
            i = i + 1;
        }
        round = round + 1;
    }
    Print(ToString(total));
    return 0;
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

# expect_same NAME: both general legs print native's stdout under ASan.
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
        ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 "$WORK_DIR/$name-$run.exe" </dev/null \
            2>"$WORK_DIR/$name-$run.err" | tr -d '\r' >"$WORK_DIR/$name-$run.out" || status=$?
        [[ "$status" == 0 ]] && ! grep -q 'ERROR: AddressSanitizer' "$WORK_DIR/$name-$run.err" ||
            { cat "$WORK_DIR/$name-$run.err" >&2; fail "$name failed under $run"; }
        cmp -s "$WORK_DIR/$name-native.out" "$WORK_DIR/$name-$run.out" ||
            { diff -u "$WORK_DIR/$name-native.out" "$WORK_DIR/$name-$run.out" >&2 || true
              fail "$run $name runs unlike native"; }
    done
}

# expect_refused NAME: native runs NAME, and both general legs refuse the
# push of the unproved result and write no program.
expect_refused() {
    local name="$1" leg
    native_stdout "$name"
    (cd "$ROOT_DIR" && "$DRIVER" --emit-mir-json-verified "$WORK_REL/$name.pgy" -o "$WORK_REL/$name.mir.json") \
        >"$WORK_DIR/$name-mir.log" 2>&1 || fail "self-host front end did not emit MIR for $name"
    for leg in c llvm; do
        rm -f "$WORK_DIR/$name-direct.$leg"
        if (cd "$ROOT_DIR" && "$DRIVER" --mir-json-backend=$leg "$WORK_REL/$name.mir.json" \
                -o "$WORK_REL/$name-direct.$leg") >"$WORK_DIR/$name-$leg.log" 2>&1; then
            fail "general $leg admitted $name"
        fi
        grep -Fq "program_readiness=26 failed=program-extension" "$WORK_DIR/$name-$leg.log" ||
            { cat "$WORK_DIR/$name-$leg.log" >&2; fail "general $leg refused $name for another reason"; }
        [[ ! -s "$WORK_DIR/$name-direct.$leg" ]] || fail "general $leg wrote a program for refused $name"
    done
}

expect_same ref_formal_paths
expect_same self_call_passes_formal
expect_same option_payload_and_joined_local
expect_refused option_payload_of_local
expect_refused option_local_of_local
expect_refused value_formal_field_of_local
expect_refused self_call_passes_local
echo "[$LABEL] 3 programs push lent, mixed and owned results on general C and LLVM like native under ASan; 4 borrows of a released local are refused at readiness 26: PASS"
