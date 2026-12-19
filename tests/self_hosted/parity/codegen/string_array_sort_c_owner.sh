#!/usr/bin/env bash
# ArraySort of an Array<String> sorts in place by strcmp on native C and
# LLVM. The self-host C codegen emitted every ArraySort as the Array<Int>
# sort, so default C handed a String array to pgy_ai_sort and the C
# compiler refused the artifact:
#
#     var box: Box = Box(["pear", "apple", "fig"]);
#     ArraySort(box.names);   // pgy_ai_sort(box.names): incompatible type
#
# The codegen picks the sort by the argument's collection kind
# (CollectionRuntimeCArrayTransformFn): Array<Int> by value, Array<String> in
# strcmp's unsigned-byte order, and any other kind is refused. The general
# MIR route resolves the same Array<String> sort through the
# array-string.sort-data ABI row and emits pgy_as_sort / pgy_array_sort_String.
#   - two sorts of an Array<String> record member failed the C compile before;
#   - the sort of an Array<Int> record member was admitted before.
# Each program prints native C's output on native LLVM and default C, and
# default C runs clean under AddressSanitizer. The local Array<String> program
# also runs on default LLVM (the general MIR route's array-string.sort-data
# row); the record-member programs are not general-route admitted yet.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
pgy_prepend_windows_runtime_paths

LABEL="string-array-sort-c"
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
CC="${PGY_SELFHOST_CC:-gcc}"
WORK_REL=".tmp/self_hosted/string_array_sort_c"
WORK_DIR="$ROOT_DIR/$WORK_REL"

fail() { echo "[$LABEL] $*" >&2; exit 1; }
pgy_require_runnable_binary_here "$LABEL" "$PGY" || exit 1
pgy_require_runnable_binary_here "$LABEL" "$DRIVER" || exit 1
command -v "$CC" >/dev/null 2>&1 || fail "missing C compiler: $CC"

rm -rf "$WORK_DIR"
mkdir -p "$WORK_DIR"

PRELUDE='struct Box {
    names: Array<String>;
    items: Array<Int>;
}
'
program() { printf '%s\n%s\n' "$PRELUDE" "$(cat)" >"$WORK_DIR/$1.pgy"; }

program member_names_sorted <<'PGY'
func Main() -> Void {
    var box: Box = Box(["pear", "apple", "fig", "Banana"], [3, 1, 2]);
    ArraySort(box.names);
    Log(box.names[0]);
    Log(box.names[1]);
    Log(box.names[3]);
    Log(ArrayLength(box.names));
}
PGY
program member_names_sorted_then_read <<'PGY'
func First(box: Box) -> String {
    return box.names[0];
}

func Main() -> Void {
    var box: Box = Box(["kiwi", "date", "kiwi", "apple"], []);
    ArraySort(box.names);
    Log(First(box));
    Log(box.names[2]);
    Log(box.names[3]);
}
PGY
program member_items_sorted <<'PGY'
func Main() -> Void {
    var box: Box = Box(["one"], [3, 1, 2]);
    ArraySort(box.items);
    Log(box.items[0]);
    Log(box.items[2]);
}
PGY
program local_names_sorted <<'PGY'
func Main() -> Void {
    var names: Array<String> = ["pear", "apple", "fig", "Banana"];
    ArraySort(names);
    Log(names[0]);
    Log(names[1]);
    Log(names[3]);
    Log(ArrayLength(names));
}
PGY

program string_order_compare <<'PGY'
func Main() -> Void {
    let a: String = "apple";
    let b: String = "banana";
    Log(ToString(a < b));
    Log(ToString(a <= b));
    Log(ToString(a > b));
    Log(ToString(a >= b));
    Log(ToString(a == b));
    Log(ToString(a != b));
    Log(ToString("" < "a"));
    Log(ToString("ab" < "abc"));
    Log(ToString("abc" < "ab"));
    Log(ToString("Z" < "a"));
    Log(ToString("a" < "a"));
    Log(ToString("a" <= "a"));
    Log(ToString("b" >= "a"));
    Log(ToString("b" > "a"));
}
PGY

program diag_let_mismatch <<'PGY'
func Main() -> Void {
    let x: Int = "text";
    Log(f"x={x}");
}
PGY

program diag_condition_cascade <<'PGY'
func Main() -> Void {
    if 1 + "x" {
        Log("x");
    }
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

# same_as_native NAME LEG OUT: OUT holds what LEG printed; it must be native C's.
same_as_native() {
    local name="$1" leg="$2" out="$3"
    cmp -s "$WORK_DIR/$name-native-c.out" "$out" || {
        diff "$WORK_DIR/$name-native-c.out" "$out" >&2 || true
        fail "$leg $name differs from native C"
    }
}

# matches_native NAME: native C's output, printed again by native LLVM and
# default C, and by default C built from its emitted C under ASan.
matches_native() {
    local name="$1" legs="${2:-native-c native-llvm default-c}" leg
    for leg in $legs; do
        build "$name" "$leg" || { cat "$WORK_DIR/$name-$leg.log" >&2; fail "$leg refused $name"; }
        "$WORK_DIR/$name-$leg.exe" </dev/null 2>&1 | tr -d '\r' >"$WORK_DIR/$name-$leg.out" ||
            fail "$leg $name exited non-zero"
        if [[ "$leg" == native-c ]]; then
            [[ -s "$WORK_DIR/$name-$leg.out" ]] || fail "native-c $name printed nothing"
            continue
        fi
        same_as_native "$name" "$leg" "$WORK_DIR/$name-$leg.out"
    done
    (cd "$ROOT_DIR" && env -u PGY_NATIVE_PIPELINE PGY_SELF_DRIVER_BIN="$DRIVER" \
        "$PGY" "$WORK_REL/$name.pgy" --backend=c --emit-c -o "$WORK_REL/$name.c") \
        >"$WORK_DIR/$name-emit-c.log" 2>&1 ||
        { cat "$WORK_DIR/$name-emit-c.log" >&2; fail "default-c refused to emit C for $name"; }
    "$CC" -x c -std=c11 -g -O0 -fsanitize=address,undefined -fno-omit-frame-pointer \
        -I"$ROOT_DIR/src" -I"$ROOT_DIR/src/runtime" -pthread "$WORK_DIR/$name.c" -lm \
        -o "$WORK_DIR/$name-asan.exe" 2>"$WORK_DIR/$name-asan.cc.err" ||
        { cat "$WORK_DIR/$name-asan.cc.err" >&2; fail "emitted C for $name did not compile"; }
    # Handed-off storage is kept, not released (decision 2026-11-15), so
    # leaks are not checked; an invalid access or double free fails.
    ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 "$WORK_DIR/$name-asan.exe" </dev/null \
        2>"$WORK_DIR/$name-asan.err" | tr -d '\r' >"$WORK_DIR/$name-asan.out" ||
        { cat "$WORK_DIR/$name-asan.err" >&2; fail "default-c $name failed under ASan"; }
    same_as_native "$name" default-c-asan "$WORK_DIR/$name-asan.out"
}

for name in member_names_sorted member_names_sorted_then_read member_items_sorted; do
    matches_native "$name" "native-c native-llvm default-c default-llvm"
done
matches_native local_names_sorted "native-c native-llvm default-c default-llvm"
matches_native string_order_compare "native-c native-llvm default-c default-llvm"

diag_check() {
    local name="$1" expected="$2"
    (cd "$ROOT_DIR" && env -u PGY_NATIVE_PIPELINE "$PGY" "$WORK_REL/$name.pgy" \
        --native-pipeline --backend=c -o "$WORK_REL/$name.exe") \
        >"$WORK_DIR/$name.diag" 2>&1 && fail "$name was accepted"
    [[ "$(grep -c '^\[ERROR\]' "$WORK_DIR/$name.diag")" == "1" ]] ||
        { cat "$WORK_DIR/$name.diag" >&2; fail "$name did not emit exactly one error"; }
    grep -Fq "$expected" "$WORK_DIR/$name.diag" ||
        { cat "$WORK_DIR/$name.diag" >&2; fail "$name lost its diagnostic position"; }
}
diag_check diag_let_mismatch "[ERROR] 7:9 - Type mismatch"
diag_check diag_condition_cascade "[ERROR] 7:10 - Type mismatch in binary operation"

echo "[$LABEL] String sort and ordering comparisons print native C's output on native" \
    "LLVM and default C/LLVM; default C clean under ASan; one positioned error per bad expression: PASS"
