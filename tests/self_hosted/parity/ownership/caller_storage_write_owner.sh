#!/usr/bin/env bash
# A `ref` or `inout` Array formal names the caller's storage. Kept in a
# record and written through that record, it changed the caller's Array on
# the self-host routes:
#
#     func Put(ref xs: Array<Int>) -> Int {
#         var b: Box = Box(xs, 1);
#         b.xs[0] = 9;
#         return b.xs[0];
#     }
#     // caller: Put(xs); Log(xs[0]);   native: 1; default C and LLVM: 9
#
# The Clone selection for a write asked only whether a later statement of
# the routine read the other holder, and the caller's read after the return
# was not one. The caller storage owners
# (ast_collection_exclusive_caller_storage_owner.pgy and
# ast_collection_exclusive_handed_storage_owner.pgy) count that read, follow
# the storage through moves, stores, elements, call results and loop passes,
# and land the Clone where the record or the output takes the storage.
#
# Every program states its output, and each leg must print it: native C and
# LLVM, default C and LLVM, and default C built from its emitted C under
# AddressSanitizer. Two controls change the caller's Array through the
# `inout` formal itself and must keep doing so. The third gives outputs
# numbers of the caller's record, which share no storage and take no Clone.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
pgy_prepend_windows_runtime_paths

LABEL="caller-storage-write"
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
CC="${PGY_SELFHOST_CC:-gcc}"
JOBS="${PGY_GATE_JOBS:-4}"
WORK_REL=".tmp/self_hosted/caller_storage_write"
WORK_DIR="$ROOT_DIR/$WORK_REL"

fail() { echo "[$LABEL] $*" >&2; exit 1; }
pgy_require_runnable_binary_here "$LABEL" "$PGY" || exit 1
pgy_require_runnable_binary_here "$LABEL" "$DRIVER" || exit 1
command -v "$CC" >/dev/null 2>&1 || fail "missing C compiler: $CC"

rm -rf "$WORK_DIR"
mkdir -p "$WORK_DIR"

RECORDS='struct Box {
    xs: Array<Int>;
    n: Int;
}

struct Out {
    b: Box;
    k: Int;
}
'
CALLER='
func Main() -> Void {
    var xs: Array<Int> = [1];
    Log(Put(xs));
    Log(xs[0]);
    Log(ArrayLength(xs));
}
'
OUTPUT_CALLER='
func Main() -> Void {
    var xs: Array<Int> = [1];
    var b: Box = Box([5], 0);
    Put(xs, b);
    b.xs[0] = 9;
    Log(xs[0]);
    Log(b.xs[0]);
}
'
# program NAME MAIN LINE...: the records, stdin and MAIN; LINEs are the output.
program() {
    local name="$1" main="$2"
    shift 2
    printf '%s\n%s\n%s' "$RECORDS" "$(cat)" "$main" >"$WORK_DIR/$name.pgy"
    printf '%s\n' "$@" >"$WORK_DIR/$name.expected"
    names+=("$name")
}
names=()

program ref_record_index_assign "$CALLER" 9 1 1 <<'PGY'
func Put(ref xs: Array<Int>) -> Int {
    var b: Box = Box(xs, 1);
    b.xs[0] = 9;
    return b.xs[0];
}
PGY
program inout_record_index_assign "$CALLER" 9 1 1 <<'PGY'
func Put(inout xs: Array<Int>) -> Int {
    var b: Box = Box(xs, 1);
    b.xs[0] = 9;
    return b.xs[0];
}
PGY
program ref_record_push "$CALLER" 2 1 1 <<'PGY'
func Put(ref xs: Array<Int>) -> Int {
    var b: Box = Box(xs, 1);
    ArrayPush(b.xs, 9);
    return ArrayLength(b.xs);
}
PGY
program ref_moved_between_records "$CALLER" 9 1 1 <<'PGY'
func Put(ref xs: Array<Int>) -> Int {
    let b: Box = Box(xs, 1);
    var o: Out = Out(b, 2);
    o.b.xs[0] = 9;
    return o.b.xs[0];
}
PGY
program inout_stored_into_member "$CALLER" 9 1 1 <<'PGY'
func Put(inout xs: Array<Int>) -> Int {
    var b: Box = Box([5], 1);
    b.xs = xs;
    b.xs[0] = 9;
    return b.xs[0];
}
PGY
program inout_written_after_record "$CALLER" 1 9 1 <<'PGY'
func Put(inout xs: Array<Int>) -> Int {
    let b: Box = Box(xs, 1);
    xs[0] = 9;
    return b.xs[0];
}
PGY
program element_of_array_record "$CALLER" 9 1 1 <<'PGY'
func Put(ref xs: Array<Int>) -> Int {
    var kept: Array<Box> = [];
    ArrayPush(kept, Box(xs, 1));
    var b: Box = kept[0];
    b.xs[0] = 9;
    return b.xs[0];
}
PGY
program call_result_holds_ref "$CALLER" 9 1 1 <<'PGY'
func Same(ref xs: Array<Int>) -> Box {
    return Box(xs, 1);
}

func Put(ref xs: Array<Int>) -> Int {
    var b: Box = Same(xs);
    b.xs[0] = 9;
    return b.xs[0];
}
PGY
program output_takes_ref "$OUTPUT_CALLER" 1 9 <<'PGY'
func Put(ref xs: Array<Int>, inout b: Box) -> Void {
    b.xs = xs;
}
PGY
program output_takes_ref_in_record "$OUTPUT_CALLER" 1 9 <<'PGY'
func Put(ref xs: Array<Int>, inout b: Box) -> Void {
    b = Box(xs, 1);
}
PGY
program output_takes_ref_through_local "$OUTPUT_CALLER" 1 9 <<'PGY'
func Put(ref xs: Array<Int>, inout b: Box) -> Void {
    let held: Box = Box(xs, 1);
    b = held;
}
PGY
program record_retaken_in_loop "$CALLER" 1 1 1 <<'PGY'
func Put(ref xs: Array<Int>) -> Int {
    var b: Box = Box([5], 0);
    var i: Int = 0;
    while i < 2 {
        b.xs[0] = 9 + i;
        b = Box(xs, 1);
        i = i + 1;
    }
    return b.xs[0];
}
PGY
program record_moved_in_loop "$CALLER" 1 1 1 <<'PGY'
func Put(ref xs: Array<Int>) -> Int {
    var b: Box = Box([5], 0);
    var i: Int = 0;
    while i < 2 {
        b.xs[0] = 9 + i;
        let taken: Box = Box(xs, 1);
        b = taken;
        i = i + 1;
    }
    return b.xs[0];
}
PGY
program record_assigned "$CALLER" 9 1 1 <<'PGY'
func Put(ref xs: Array<Int>) -> Int {
    var b: Box = Box([5], 0);
    let made: Box = Box(xs, 1);
    b = made;
    b.xs[0] = 9;
    return b.xs[0];
}
PGY
program field_given_to_sibling "$CALLER" 9 1 1 <<'PGY'
struct Pair {
    first: Array<Int>;
    second: Array<Int>;
}

func Split(inout pair: Pair) -> Void {
    pair.second = pair.first;
    pair.first[0] = 9;
}

func Put(ref xs: Array<Int>) -> Int {
    var pair: Pair = Pair([1], [2]);
    Split(pair);
    return pair.first[0] * pair.second[0];
}
PGY
program two_fields_of_a_record "$CALLER" 9 1 1 <<'PGY'
struct Pair {
    first: Array<Int>;
    second: Array<Int>;
}

func Fill(inout pair: Pair, ref xs: Array<Int>) -> Void {
    pair.first = xs;
    pair.second = xs;
}

func Put(ref xs: Array<Int>) -> Int {
    var pair: Pair = Pair([1], [2]);
    Fill(pair, xs);
    pair.first[0] = 9;
    return pair.first[0] * pair.second[0];
}
PGY
# The local goes back to the field it came from, and another record keeps it.
program put_back_and_kept "$CALLER" 91 1 1 <<'PGY'
func Put(ref xs: Array<Int>) -> Int {
    var b: Box = Box(xs, 1);
    var taken: Array<Int> = b.xs;
    let kept: Box = Box(taken, 2);
    b.xs = taken;
    b.xs[0] = 9;
    return b.xs[0] * 10 + kept.xs[0];
}
PGY
program control_inout_index_assign "$CALLER" 9 9 1 <<'PGY'
func Put(inout xs: Array<Int>) -> Int {
    xs[0] = 9;
    return xs[0];
}
PGY
program control_inout_written_back "$CALLER" 9 9 1 <<'PGY'
func Put(inout xs: Array<Int>) -> Int {
    var b: Box = Box(xs, 1);
    b.xs[0] = 9;
    xs = b.xs;
    return xs[0];
}
PGY
program control_number_into_output '
func Main() -> Void {
    let b: Box = Box([1], 4);
    var n: Int = 0;
    var first: Int = 0;
    Put(b, n, first);
    Log(n);
    Log(first);
    Log(b.n);
}' 4 1 4 <<'PGY'
func Put(ref b: Box, inout n: Int, inout first: Int) -> Void {
    n = b.n;
    first = b.xs[0];
}
PGY

# leg NAME LEG: one program on one leg; the reason of a failure goes to
# NAME-LEG.fail, which the caller prints.
leg() {
    local name="$1" leg="$2" exe="$WORK_REL/$1-$2.exe" log="$WORK_DIR/$1-$2.log" flags=()
    case "$leg" in
        native-c) flags=(--native-pipeline --backend=c -o "$exe") ;;
        native-llvm) flags=(--native-pipeline --backend=llvm -o "$exe") ;;
        default-c) flags=(--backend=c -o "$exe") ;;
        default-llvm) flags=(--backend=llvm -o "$exe") ;;
        default-c-asan) flags=(--backend=c --emit-c -o "$WORK_REL/$name.c") ;;
    esac
    local out="$WORK_DIR/$name-$leg.out" failed="$WORK_DIR/$name-$leg.fail"
    (cd "$ROOT_DIR" && env -u PGY_NATIVE_PIPELINE PGY_SELF_DRIVER_BIN="$DRIVER" \
        "$PGY" "$WORK_REL/$name.pgy" "${flags[@]}") >"$log" 2>&1 ||
        { { echo "$leg refused $name"; cat "$log"; } >"$failed"; return 0; }
    if [[ "$leg" == default-c-asan ]]; then
        "$CC" -x c -std=c11 -g -O0 -fsanitize=address,undefined -fno-omit-frame-pointer \
            -I"$ROOT_DIR/src" -I"$ROOT_DIR/src/runtime" -pthread "$WORK_DIR/$name.c" -lm \
            -o "$ROOT_DIR/$exe" 2>"$log" ||
            { { echo "emitted C for $name did not compile"; cat "$log"; } >"$failed"; return 0; }
    fi
    # Handed-off storage is kept, not released (decision 2026-11-15), so
    # leaks are not checked; an invalid access or double free fails.
    ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 "$ROOT_DIR/$exe" </dev/null 2>"$log" | tr -d '\r' >"$out" ||
        { { echo "$leg $name exited non-zero"; cat "$log"; } >"$failed"; return 0; }
    cmp -s "$WORK_DIR/$name.expected" "$out" ||
        { { echo "$leg $name printed the wrong value"; diff "$WORK_DIR/$name.expected" "$out"; } >"$failed" || true; }
    : >"$WORK_DIR/$name-$leg.done"
}
export -f leg
export ROOT_DIR WORK_REL WORK_DIR PGY DRIVER CC

LEGS=(native-c native-llvm default-c default-llvm default-c-asan)
for name in "${names[@]}"; do
    for one in "${LEGS[@]}"; do printf '%s %s\n' "$name" "$one"; done
done | xargs -P "$JOBS" -L 1 bash -c 'set -o pipefail; leg "$@"' _

failures=0
for name in "${names[@]}"; do
    for one in "${LEGS[@]}"; do
        if [[ -e "$WORK_DIR/$name-$one.fail" ]]; then
            cat "$WORK_DIR/$name-$one.fail" >&2
            failures=$((failures + 1))
        elif [[ ! -e "$WORK_DIR/$name-$one.done" ]]; then
            echo "$one $name did not finish" >&2
            failures=$((failures + 1))
        fi
    done
done
[[ "$failures" -eq 0 ]] || fail "$failures legs failed"

echo "[$LABEL] 17 writes and stores that reach a caller's Array through a record and 3 controls print the stated output on native C/LLVM and default C/LLVM, default C clean under ASan: PASS"
