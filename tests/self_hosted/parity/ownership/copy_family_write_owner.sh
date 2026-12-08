#!/usr/bin/env bash
# A local Array given to a record (a constructor input, or a callee that
# returns it in a record) and read again shares its storage with the
# record's field on the self-host routes: native copies it there (the call
# hand-off rule's CLONE_ARGUMENT), the self-host hands it off. A local
# aliased from that field and written in place then changed the first
# local too:
#
#     let held: Holder = Holder(rows);
#     var inner: Array<String> = held.rows;
#     ArraySet(inner, 0, "x");
#     Log(rows[0]);   // native: a; default C and LLVM printed x
#
# The Clone selection for a write followed one copy edge only (held.rows ->
# inner) and saw no later read of `held`. It now follows the storage family
# along earlier copy sites by field
# (ast_collection_exclusive_copy_family_owner.pgy) and lands the Clone at
# the alias when any binding of the family is read after the write.
#   - five writes through an alias of such a field printed the written value
#     on default C and LLVM before;
#   - alias_write_holder_read (the record itself read again, one edge) and
#     other_field_alias_write (the local went into another field) are
#     controls that passed before.
# Each program prints native C's output on native LLVM and default C/LLVM,
# and default C runs clean under AddressSanitizer.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
pgy_prepend_windows_runtime_paths

LABEL="copy-family-write"
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
CC="${PGY_SELFHOST_CC:-gcc}"
WORK_REL=".tmp/self_hosted/copy_family_write"
WORK_DIR="$ROOT_DIR/$WORK_REL"

fail() { echo "[$LABEL] $*" >&2; exit 1; }
pgy_require_runnable_binary_here "$LABEL" "$PGY" || exit 1
pgy_require_runnable_binary_here "$LABEL" "$DRIVER" || exit 1
command -v "$CC" >/dev/null 2>&1 || fail "missing C compiler: $CC"

rm -rf "$WORK_DIR"
mkdir -p "$WORK_DIR"

HOLDER='struct Holder {
    rows: Array<String>;
}

func Wrap(rows: Array<String>) -> Holder {
    return Holder(rows);
}
'
program() { printf '%s\n%s\n' "$HOLDER" "$(cat)" >"$WORK_DIR/$1.pgy"; }

program alias_write_record_from_keeping_callee <<'PGY'
func Main() -> Void {
    var rows: Array<String> = ["a", "b"];
    let held: Holder = Wrap(rows);
    var inner: Array<String> = held.rows;
    ArraySet(inner, 0, "x");
    Log(inner[0]);
    Log(rows[0]);
}
PGY
program alias_write_record_from_constructor <<'PGY'
func Main() -> Void {
    var rows: Array<String> = ["a", "b"];
    let held: Holder = Holder(rows);
    var inner: Array<String> = held.rows;
    ArraySet(inner, 0, "x");
    Log(inner[0]);
    Log(rows[0]);
}
PGY
program alias_write_through_record_copy <<'PGY'
func Main() -> Void {
    var rows: Array<String> = ["a", "b"];
    let held: Holder = Wrap(rows);
    let copy: Holder = held;
    var inner: Array<String> = copy.rows;
    ArraySet(inner, 0, "x");
    Log(inner[0]);
    Log(rows[0]);
}
PGY
program alias_index_assign_record_from_constructor <<'PGY'
func Main() -> Void {
    var rows: Array<String> = ["a", "b"];
    let held: Holder = Holder(rows);
    var inner: Array<String> = held.rows;
    inner[0] = "x";
    Log(inner[0]);
    Log(rows[0]);
}
PGY
program alias_write_holder_read <<'PGY'
func Main() -> Void {
    var rows: Array<String> = ["a", "b"];
    let held: Holder = Wrap(rows);
    var inner: Array<String> = held.rows;
    ArraySet(inner, 0, "x");
    Log(inner[0]);
    Log(held.rows[0]);
}
PGY
# Programs over their own records: Int elements, and a local given to one
# field while an alias of the other field is written.
cat >"$WORK_DIR/int_alias_write_record_from_keeping_callee.pgy" <<'PGY'
struct Counts {
    values: Array<Int>;
}

func Keep(values: Array<Int>) -> Counts {
    return Counts(values);
}

func Main() -> Void {
    var values: Array<Int> = [1, 2];
    let held: Counts = Keep(values);
    var inner: Array<Int> = held.values;
    ArraySet(inner, 0, 9);
    Log(inner[0]);
    Log(values[0]);
}
PGY
cat >"$WORK_DIR/other_field_alias_write.pgy" <<'PGY'
struct Pair {
    first: Array<String>;
    second: Array<String>;
}

func Main() -> Void {
    var rows: Array<String> = ["a", "b"];
    let pair: Pair = Pair(rows, ["p", "q"]);
    var inner: Array<String> = pair.second;
    ArraySet(inner, 0, "x");
    Log(inner[0]);
    Log(rows[0]);
    Log(pair.first[1]);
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
# default C/LLVM, and by default C built from its emitted C under ASan.
matches_native() {
    local name="$1" leg
    for leg in native-c native-llvm default-c default-llvm; do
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

for name in alias_write_record_from_keeping_callee alias_write_record_from_constructor \
    alias_write_through_record_copy alias_index_assign_record_from_constructor \
    int_alias_write_record_from_keeping_callee alias_write_holder_read \
    other_field_alias_write; do
    matches_native "$name"
done

echo "[$LABEL] 5 writes through an alias of a record field that shares a local read later and 2 controls print native C's output on native LLVM and default C/LLVM, default C clean under ASan: PASS"
