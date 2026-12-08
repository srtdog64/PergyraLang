#!/usr/bin/env bash
# A local Array<String> passed whole to a callee that keeps it (a function
# that returns it inside a record) is handed off at that call (decision
# 2026-11-15_handed_off_array_storage_is_not_released): the binding releases
# nothing and keeps the element ownership it had there. When the callee's
# effect on its formal is unproved, the call is also an unknown call effect
# for the binding. The self-host applied that effect to the binding at its
# own hand-off call, and again in the terminal pass, so a Clone or owned
# literal reached MIR as clone/unknown or owned-literal/unknown. The MIR
# state table admits neither, and an owned String store on the Clone
# no longer matched its receipt. Default C and LLVM refused the program with
# "MIR collection ownership rows are missing or inconsistent".
# The hand-off owner (ast_collection_call_handoff_owner.pgy) now keeps the
# state entering the hand-off call, and a later unknown effect leaves a
# handed-off row alone (ast_collection_ownership_state_owner.pgy):
#   - clone_handed_to_callee, owned_literal_handed_to_callee and
#     member_alias_copy_handed_to_callee were refused before;
#   - clone_returned_through_callee (a terminal hand-off) and
#     borrowed_literal_handed_to_callee are controls that passed before.
# Each program prints native C's output on native LLVM and default C/LLVM,
# and default C runs clean under AddressSanitizer: the caller frees no
# handed-off storage the record still reads.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
pgy_prepend_windows_runtime_paths

LABEL="handed-off-row-entry-ownership"
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
CC="${PGY_SELFHOST_CC:-gcc}"
WORK_REL=".tmp/self_hosted/handed_off_row_entry_ownership"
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

program clone_handed_to_callee <<'PGY'
func Main() -> Void {
    let src: Array<String> = ["a", "b"];
    var rows: Array<String> = Clone(src);
    let held: Holder = Wrap(rows);
    Log(held.rows[1]);
    Log(src[1]);
}
PGY
program owned_literal_handed_to_callee <<'PGY'
func Main() -> Void {
    var rows: Array<String> = [ToString(1), ToString(2)];
    let held: Holder = Wrap(rows);
    Log(held.rows[1]);
}
PGY
program member_alias_copy_handed_to_callee <<'PGY'
struct Arena {
    kinds: Array<Int>;
    texts: Array<String>;
}

struct Graph {
    ok: Bool;
    arena: Arena;
}

func Rebuild(kinds: Array<Int>, texts: Array<String>) -> Arena {
    return Arena(kinds, texts);
}

// The alias is copied where it is taken: `return graph` reads the written
// path again (decision 2026-11-12_unwritten_field_copy_is_a_copy).
func Damage(graph: Graph) -> Graph {
    var kinds: Array<Int> = graph.arena.kinds;
    var texts: Array<String> = graph.arena.texts;
    var changed: Bool = false;
    if kinds[1] == 1 {
        ArraySet(kinds, 1, 7);
        ArraySet(texts, 1, "y");
        changed = true;
    }
    if !changed { return graph; }
    let arena: Arena = Rebuild(kinds, texts);
    return Graph(graph.ok, arena);
}

func Main() -> Void {
    let graph: Graph = Graph(true, Arena([0, 1, 1], ["a", "2", "c"]));
    let damaged: Graph = Damage(graph);
    Log(damaged.arena.texts[1]);
    Log(damaged.arena.kinds[1]);
    Log(graph.arena.texts[1]);
    Log(graph.arena.kinds[1]);
}
PGY
program clone_returned_through_callee <<'PGY'
func Make(src: Array<String>) -> Holder {
    var rows: Array<String> = Clone(src);
    ArraySet(rows, 0, "z");
    return Wrap(rows);
}

func Main() -> Void {
    let src: Array<String> = ["a", "b"];
    let held: Holder = Make(src);
    Log(held.rows[0]);
    Log(held.rows[1]);
    Log(src[0]);
}
PGY
program borrowed_literal_handed_to_callee <<'PGY'
func Main() -> Void {
    var rows: Array<String> = ["p", "q"];
    let held: Holder = Wrap(rows);
    Log(held.rows[0]);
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

for name in clone_handed_to_callee owned_literal_handed_to_callee \
    member_alias_copy_handed_to_callee clone_returned_through_callee \
    borrowed_literal_handed_to_callee; do
    matches_native "$name"
done

echo "[$LABEL] 3 locals handed to a keeping callee and 2 controls print native C's output on native LLVM and default C/LLVM, default C clean under ASan: PASS"
