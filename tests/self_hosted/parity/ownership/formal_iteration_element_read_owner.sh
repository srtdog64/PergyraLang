#!/usr/bin/env bash
# `for x in ns` over an Array<String> formal reads each element into its
# binding, as `let x = ns[i]` does (ast_collection_formal_use_owner.pgy), and
# the binding's text is followed like an index read of that formal
# (ast_string_formal_source_text_containment_owner.pgy). A caller that
# passes an owned call result, its clone or a literal keeps its ownership
# row, so the installed driver compiles the iterating program on default C
# and LLVM, both print native C's stdout, and default C runs clean under
# ASan and UBSan. A callee that also grows the formal it iterates keeps the
# blocked formal effect and still compiles. A loop binding that leaves
# through a result the caller reads after dropping the elements, an
# iterated formal the callee replaces an element of, an async callee, and a
# caller that iterates after dropping the elements stay refused on both
# legs; the old blocked effect admitted the last one, which native refuses.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
pgy_prepend_windows_runtime_paths

LABEL="formal-iteration-element-read"
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
export PGY_SELF_DRIVER_BIN="$DRIVER"
WORK_REL=".tmp/self_hosted/formal_iteration_element_read"
WORK_DIR="$ROOT_DIR/$WORK_REL"
CC="${PGY_SELFHOST_CC:-gcc}"

fail() { echo "[$LABEL] $*" >&2; exit 1; }
pgy_require_runnable_binary_here "$LABEL" "$PGY" || exit 1
pgy_require_runnable_binary_here "$LABEL" "$DRIVER" || exit 1

rm -rf "$WORK_DIR"
mkdir -p "$WORK_DIR"

# By-value, inout and ref formals iterated by callers holding an owned call
# result, its clone and a literal. LastOf returns its loop binding to a
# caller holding a literal, as PickText returns values[0].
cat >"$WORK_DIR/iterated.pgy" <<'PGY'
func Names(n: Int) -> Array<String> {
    var out: Array<String> = [];
    var i: Int = 0;
    while i < n {
        ArrayPush(out, Concat("n", ToString(i)));
        i = i + 1;
    }
    return out;
}
func JoinAll(ns: Array<String>) -> String {
    var s: String = "";
    for x in ns {
        s = Concat(s, x);
    }
    return s;
}
func Widths(inout ns: Array<String>) -> Int {
    var total: Int = 0;
    for x in ns {
        total = total + StringLength(x);
    }
    return total;
}
func Longest(ref ns: Array<String>) -> Int {
    var best: Int = 0;
    for x in ns {
        if StringLength(x) > best {
            best = StringLength(x);
        }
    }
    return best;
}
func LastOf(ns: Array<String>) -> String {
    var last: String = "";
    for x in ns {
        last = x;
    }
    return last;
}
func Main() -> Int {
    var n1: Array<String> = Names(3);
    var n2: Array<String> = Clone(n1);
    let lit: Array<String> = ["a", "bc"];
    var round: Int = 0;
    while round < 3 {
        Log(JoinAll(n1));
        Log(JoinAll(n2));
        Log(Widths(n1));
        Log(Longest(n2));
        round = round + 1;
    }
    Log(JoinAll(lit));
    let last: String = LastOf(lit);
    Log(last);
    return 0;
}
PGY

# The callee grows the formal it iterates.
cat >"$WORK_DIR/grown.pgy" <<'PGY'
func Grow(inout values: Array<String>) -> Int {
    for x in values {
        ArrayPush(values, Concat(x, "."));
        if ArrayLength(values) > 3 {
            return ArrayLength(values);
        }
    }
    return ArrayLength(values);
}
func Main() -> Void {
    var values: Array<String> = [];
    ArrayPush(values, Concat("a", "b"));
    Log(Grow(values));
}
PGY

# The loop binding leaves through the result; the caller drops the elements
# and then reads it.
cat >"$WORK_DIR/escape_drop.pgy" <<'PGY'
func LastOf(values: Array<String>) -> String {
    var last: String = "";
    for x in values {
        last = x;
    }
    return last;
}
func Main() -> Void {
    var values: Array<String> = [];
    ArrayPushOwnedString(values, Concat("a", "b"));
    let text: String = LastOf(values);
    ArrayDropOwnedStrings(values);
    Log(text);
}
PGY

# The loop binding enters a record the caller reads after the drop.
cat >"$WORK_DIR/escape_record.pgy" <<'PGY'
struct Expr {
    valid: Bool;
    text: String;
}
func FirstOf(values: Array<String>) -> Expr {
    var operands: Array<String> = [];
    for x in values {
        ArrayPush(operands, x);
    }
    return Expr(true, operands[0]);
}
func Main() -> Int {
    var names: Array<String> = [];
    ArrayPushOwnedString(names, Concat("a", "b"));
    let expr: Expr = FirstOf(names);
    ArrayDropOwnedStrings(names);
    return StringLength(expr.text);
}
PGY

# The callee replaces an element of the formal it iterates.
cat >"$WORK_DIR/changed.pgy" <<'PGY'
func PickAndReplace(inout values: Array<String>) -> String {
    ArraySet(values, 0, "replacement");
    var last: String = "";
    for x in values {
        last = x;
    }
    return last;
}
func Main() -> Void {
    var values: Array<String> = ["a"];
    let text: String = PickAndReplace(values);
    Log(text);
}
PGY

# The iteration runs in an async callee.
cat >"$WORK_DIR/deferred.pgy" <<'PGY'
async func AsyncIteration(values: Array<String>) -> Int {
    var total: Int = 0;
    for x in values {
        total = total + StringLength(x);
    }
    return total;
}
func Main() -> Void {
    let values: Array<String> = ["deferred"];
    Log(AsyncIteration(values));
}
PGY

# The caller drops the elements and then passes the array to an iteration.
cat >"$WORK_DIR/dropped.pgy" <<'PGY'
func Matches(values: Array<String>) -> Bool {
    for x in values {
        if x == "copied" {
            return true;
        }
    }
    return false;
}
func Main() -> Void {
    var values: Array<String> = [];
    ArrayPushOwnedString(values, "copied");
    ArrayDropOwnedStrings(values);
    Log(Matches(values));
}
PGY

# compile NAME ROUTE BACKEND OUT [FLAG...]: ROUTE native runs the in-process
# native pipeline, ROUTE default the installed self-host driver.
compile() {
    local name="$1" route="$2" backend="$3" out="$4"
    shift 4
    local flags=()
    [[ "$route" == native ]] && flags=(--native-pipeline)
    (cd "$ROOT_DIR" && "$PGY" "$WORK_REL/$name.pgy" ${flags[@]+"${flags[@]}"} --backend="$backend" "$@" \
        -o "$WORK_REL/$out") >"$WORK_DIR/$out.log" 2>&1
}

expect_native() {
    local name="$1" leg status
    compile "$name" native c "$name-native-c.exe" || { cat "$WORK_DIR/$name-native-c.exe.log" >&2; fail "native C did not compile $name"; }
    "$WORK_DIR/$name-native-c.exe" </dev/null | tr -d '\r' >"$WORK_DIR/$name-native-c.out" ||
        fail "native C $name failed"
    for leg in c llvm; do
        compile "$name" default "$leg" "$name-default-$leg.exe" ||
            { cat "$WORK_DIR/$name-default-$leg.exe.log" >&2; fail "default $leg refused $name"; }
        "$WORK_DIR/$name-default-$leg.exe" </dev/null | tr -d '\r' >"$WORK_DIR/$name-default-$leg.out" ||
            fail "default $leg $name failed"
        cmp -s "$WORK_DIR/$name-native-c.out" "$WORK_DIR/$name-default-$leg.out" ||
            { diff -u "$WORK_DIR/$name-native-c.out" "$WORK_DIR/$name-default-$leg.out" >&2 || true
              fail "default $leg $name runs unlike native C"; }
    done
    compile "$name" default c "$name-default.c" --emit-c ||
        { cat "$WORK_DIR/$name-default.c.log" >&2; fail "default C did not emit $name"; }
    (cd "$ROOT_DIR" && "$CC" -x c -std=c11 -O1 -g -fno-omit-frame-pointer \
        -fsanitize=address,undefined -fno-sanitize-recover=undefined -fwrapv -fno-strict-aliasing \
        -D_POSIX_C_SOURCE=200809L -D_XOPEN_SOURCE=700 -Isrc -Isrc/runtime -pthread \
        "$WORK_REL/$name-default.c" -o "$WORK_REL/$name-default-san.exe" -lm) \
        >"$WORK_DIR/$name-default-san.compile.log" 2>&1 || fail "default C of $name did not build with ASan+UBSan"
    status=0
    ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
        "$WORK_DIR/$name-default-san.exe" </dev/null 2>"$WORK_DIR/$name-default-san.err" |
        tr -d '\r' >"$WORK_DIR/$name-default-san.out" || status=$?
    [[ "$status" == 0 ]] || { cat "$WORK_DIR/$name-default-san.err" >&2; fail "default C $name failed under ASan+UBSan"; }
    cmp -s "$WORK_DIR/$name-native-c.out" "$WORK_DIR/$name-default-san.out" ||
        fail "sanitized default C $name runs unlike native C"
}

expect_refused() {
    local name="$1" leg
    for leg in c llvm; do
        if compile "$name" default "$leg" "$name-default-$leg.exe"; then
            fail "default $leg admitted $name"
        fi
        grep -Fxq 'Code: borrow_boundary_escape' "$WORK_DIR/$name-default-$leg.exe.log" ||
            { cat "$WORK_DIR/$name-default-$leg.exe.log" >&2; fail "default $leg refused $name for another reason"; }
    done
}

expect_native iterated
expect_native grown
expect_refused escape_drop
expect_refused escape_record
expect_refused changed
expect_refused deferred
expect_refused dropped
echo "[$LABEL] iterated String-array formals keep the caller's ownership row on default C and LLVM; escaping, changed, async and after-drop iterations stay refused: PASS"
