#!/usr/bin/env bash
# A growth (ArrayPush, ArrayPop) through a member path of a local retires
# the buffer every name of that storage holds. When the local was defined as
# a copy the exclusive analysis does not follow, the other name keeps the
# old buffer, so the self-host refused the growth whether or not that name
# was read again:
#
#     var held: Array<Inner> = [outer.inner];
#     var first: Inner = held[0];
#     ArrayPush(first.items, 9);   // unproved_exclusive_member_mutation
#
# Native lands a copy and admits it. The plan now lands a compiler Clone at
# each such copy site that defines the local before the growth, or at the
# value that defines it when no copy site does
# (ast_collection_exclusive_growth_definition_copy_owner.pgy); the next
# analysis reads the landed copy as a fresh value, and the local grows a copy
# of its own.
#   - four growths through a member path of a local defined as such a copy
#     (an element of an array that holds a member, an Option payload) were
#     refused before;
#   - copy_of_copy_grown, call_result_grown, fresh_root_grown and
#     fresh_root_popped were admitted before.
# Each program prints native C's output on native LLVM and default C, and
# default C runs clean under AddressSanitizer. Default LLVM refuses every
# growth through a nested member path, a fresh root's included (direct MIR
# scalar CFG verified plan identity), so it is not a leg here.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
pgy_prepend_windows_runtime_paths

LABEL="growth-definition-copy"
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
CC="${PGY_SELFHOST_CC:-gcc}"
WORK_REL=".tmp/self_hosted/growth_definition_copy"
WORK_DIR="$ROOT_DIR/$WORK_REL"

fail() { echo "[$LABEL] $*" >&2; exit 1; }
pgy_require_runnable_binary_here "$LABEL" "$PGY" || exit 1
pgy_require_runnable_binary_here "$LABEL" "$DRIVER" || exit 1
command -v "$CC" >/dev/null 2>&1 || fail "missing C compiler: $CC"

rm -rf "$WORK_DIR"
mkdir -p "$WORK_DIR"

PRELUDE='struct Inner {
    items: Array<Int>;
}

struct Outer {
    inner: Inner;
    count: Int;
}
'
program() { printf '%s\n%s\n' "$PRELUDE" "$(cat)" >"$WORK_DIR/$1.pgy"; }

program pushed_element_alias_grown <<'PGY'
func Main() -> Void {
    let outer: Outer = Outer(Inner([1, 2]), 0);
    var held: Array<Inner> = [];
    ArrayPush(held, outer.inner);
    var first: Inner = held[0];
    ArrayPush(first.items, 9);
    ArrayPush(first.items, 8);
    Log(ArrayLength(first.items));
    Log(ArrayLength(outer.inner.items));
    Log(outer.inner.items[1]);
}
PGY
program literal_element_alias_grown <<'PGY'
func Main() -> Void {
    let outer: Outer = Outer(Inner([1, 2]), 0);
    let held: Array<Inner> = [outer.inner];
    var first: Inner = held[0];
    ArrayPush(first.items, 9);
    Log(ArrayLength(first.items));
    Log(ArrayLength(outer.inner.items));
}
PGY
program copy_of_copy_grown <<'PGY'
func Main() -> Void {
    let outer: Outer = Outer(Inner([1, 2]), 0);
    let first: Inner = outer.inner;
    var second: Inner = first;
    ArrayPush(second.items, 9);
    Log(ArrayLength(second.items));
    Log(ArrayLength(first.items));
    Log(ArrayLength(outer.inner.items));
}
PGY
program option_payload_grown <<'PGY'
struct Box {
    inner: Option<Inner>;
}

func Grow(box: Box) -> Int {
    var inner: Inner = UnwrapOption(box.inner);
    ArrayPush(inner.items, 9);
    ArrayPush(inner.items, 8);
    return ArrayLength(inner.items);
}

func Main() -> Void {
    let box: Box = Box(Some(Inner([1, 2])));
    Log(Grow(box));
    let inner: Inner = UnwrapOption(box.inner);
    Log(ArrayLength(inner.items));
}
PGY
program call_result_grown <<'PGY'
func Pass(inner: Inner) -> Inner {
    return inner;
}

func Main() -> Void {
    let outer: Outer = Outer(Inner([1, 2]), 0);
    var first: Inner = Pass(outer.inner);
    ArrayPush(first.items, 9);
    Log(ArrayLength(first.items));
    Log(ArrayLength(outer.inner.items));
}
PGY
program element_alias_popped <<'PGY'
func Main() -> Void {
    let outer: Outer = Outer(Inner([1, 2, 3]), 0);
    let held: Array<Inner> = [outer.inner];
    var first: Inner = held[0];
    ArrayPop(first.items);
    Log(ArrayLength(first.items));
    Log(ArrayLength(outer.inner.items));
}
PGY
program fresh_root_grown <<'PGY'
func Main() -> Void {
    var outer: Outer = Outer(Inner([1, 2]), 0);
    ArrayPush(outer.inner.items, 9);
    Log(ArrayLength(outer.inner.items));
}
PGY
program fresh_root_popped <<'PGY'
func Main() -> Void {
    var outer: Outer = Outer(Inner([1, 2]), 0);
    ArrayPop(outer.inner.items);
    Log(ArrayLength(outer.inner.items));
}
PGY

flags_for() {
    case "$1" in
        native-c) flags=(--native-pipeline --backend=c) ;;
        native-llvm) flags=(--native-pipeline --backend=llvm) ;;
        default-c) flags=(--backend=c) ;;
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
    local name="$1" leg
    for leg in native-c native-llvm default-c; do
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

for name in pushed_element_alias_grown literal_element_alias_grown option_payload_grown element_alias_popped \
    copy_of_copy_grown call_result_grown fresh_root_grown fresh_root_popped; do
    matches_native "$name"
done

echo "[$LABEL] 4 growths through a member path of a local defined as a copy and 4 controls" \
    "print native C's output on native LLVM and default C, default C clean under ASan: PASS"
