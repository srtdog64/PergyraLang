#!/usr/bin/env bash
# An in-place write through a local that takes a by-value formal's member
# path (`var texts = graph.arena.texts; ArraySet(texts, 1, r)`) writes the
# caller's storage unless the alias is a copy. Native copies the alias where
# it is taken when the routine reads the written path again after the write
# (decision 2026-11-12_unwritten_field_copy_is_a_copy), and otherwise counts
# the write as a write of the formal, which moves it: the caller copies an
# argument it uses again. The self-host counted it so only when no other
# statement named the formal, while its copy owners copy only for a later
# read of the written path. A routine that also read another field, or read
# the formal before the write, shared the caller's storage, and the caller
# printed the written value. The write-through owner
# (ast_collection_exclusive_formal_write_through_owner.pgy) now moves the
# formal whatever else the routine reads, as a write through the member path
# itself already did, unless the routine uses the formal at or after the
# write: then the alias is copied where it is taken, and the formal stays:
#   - alias_writes_formal: seven routines that wrote through an alias and
#     also read the formal (a sibling field, a field before or after the
#     write, the written path before the write, an element, a condition, an
#     Array<Int> alias). Main reads each argument again after the call;
#   - record_alias_write: the same through a record-member alias
#     (`var arena = graph.arena; ArraySet(arena.texts, 1, "y")`);
#   - alias_write_controls: a later read of the written path (the alias is
#     copied where it is taken), a read of an enclosing path, and no other
#     read; these printed native's output before the change;
#   - alias_copy_keeps_formal: an alias written in place, then the whole
#     formal read, as the compiler's own field rebinding does. The alias is a
#     copy, so the formal does not move, and neither does the record that
#     hands its member path on. The driver that moved it refused the caller,
#     which hands that routine a member copy of a record Clone cannot copy
#     whole (boundary unproved_exclusive_sink_entry).
# Each program prints native C's output on native LLVM and default C/LLVM.
# Default LLVM has no general emitter row for a write through a record-member
# alias yet: it must print native's output for record_alias_write and
# alias_copy_keeps_formal or refuse them at codegen (CODEGEN ERROR).
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
pgy_prepend_windows_runtime_paths

LABEL="member-alias-write-moves-formal"
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
WORK_REL=".tmp/self_hosted/member_alias_write_moves_formal"
WORK_DIR="$ROOT_DIR/$WORK_REL"

fail() { echo "[$LABEL] $*" >&2; exit 1; }
pgy_require_runnable_binary_here "$LABEL" "$PGY" || exit 1
pgy_require_runnable_binary_here "$LABEL" "$DRIVER" || exit 1

rm -rf "$WORK_DIR"
mkdir -p "$WORK_DIR"

TYPES='struct Arena {
    kinds: Array<Int>;
    texts: Array<String>;
}

struct Graph {
    ok: Bool;
    arena: Arena;
}

'
program() { printf '%s\n%s\n' "$TYPES" "$(cat)" >"$WORK_DIR/$1.pgy"; }

program alias_writes_formal <<'PGY'
func SiblingAfter(graph: Graph) -> Graph {
    var texts: Array<String> = graph.arena.texts;
    ArraySet(texts, 1, "y");
    return Graph(graph.ok, Arena(graph.arena.kinds, texts));
}

func FieldBefore(graph: Graph) -> Graph {
    let ok: Bool = graph.ok;
    var texts: Array<String> = graph.arena.texts;
    ArraySet(texts, 1, "y");
    return Graph(ok, Arena([5], texts));
}

func SiblingLength(graph: Graph) -> Graph {
    var texts: Array<String> = graph.arena.texts;
    ArraySet(texts, 1, "y");
    Log(ArrayLength(graph.arena.kinds));
    return Graph(true, Arena([5], texts));
}

func PathBefore(graph: Graph) -> Graph {
    let count: Int = ArrayLength(graph.arena.texts);
    var texts: Array<String> = graph.arena.texts;
    ArraySet(texts, 1, "y");
    return Graph(count == 3, Arena([5], texts));
}

func ElementBefore(graph: Graph) -> Graph {
    let first: String = graph.arena.texts[0];
    var texts: Array<String> = graph.arena.texts;
    ArraySet(texts, 1, "y");
    return Graph(first == "a", Arena([5], texts));
}

func Condition(graph: Graph) -> Graph {
    var texts: Array<String> = graph.arena.texts;
    if graph.ok {
        ArraySet(texts, 1, "y");
    }
    return Graph(true, Arena([5], texts));
}

func IntAlias(graph: Graph) -> Graph {
    var kinds: Array<Int> = graph.arena.kinds;
    ArraySet(kinds, 1, 7);
    return Graph(graph.ok, Arena(kinds, graph.arena.texts));
}

func Main() -> Void {
    let g0: Graph = Graph(true, Arena([0, 1, 1], ["a", "2", "c"]));
    let g0_out: Graph = SiblingAfter(g0);
    Log(g0_out.arena.texts[1]);
    Log(g0.arena.texts[1]);
    Log(g0.arena.kinds[1]);
    let g1: Graph = Graph(true, Arena([0, 1, 1], ["a", "2", "c"]));
    let g1_out: Graph = FieldBefore(g1);
    Log(g1_out.arena.texts[1]);
    Log(g1.arena.texts[1]);
    Log(g1.arena.kinds[1]);
    let g2: Graph = Graph(true, Arena([0, 1, 1], ["a", "2", "c"]));
    let g2_out: Graph = SiblingLength(g2);
    Log(g2_out.arena.texts[1]);
    Log(g2.arena.texts[1]);
    Log(g2.arena.kinds[1]);
    let g3: Graph = Graph(true, Arena([0, 1, 1], ["a", "2", "c"]));
    let g3_out: Graph = PathBefore(g3);
    Log(g3_out.arena.texts[1]);
    Log(g3.arena.texts[1]);
    Log(g3.arena.kinds[1]);
    let g4: Graph = Graph(true, Arena([0, 1, 1], ["a", "2", "c"]));
    let g4_out: Graph = ElementBefore(g4);
    Log(g4_out.arena.texts[1]);
    Log(g4.arena.texts[1]);
    Log(g4.arena.kinds[1]);
    let g5: Graph = Graph(true, Arena([0, 1, 1], ["a", "2", "c"]));
    let g5_out: Graph = Condition(g5);
    Log(g5_out.arena.texts[1]);
    Log(g5.arena.texts[1]);
    Log(g5.arena.kinds[1]);
    let g6: Graph = Graph(true, Arena([0, 1, 1], ["a", "2", "c"]));
    let g6_out: Graph = IntAlias(g6);
    Log(g6_out.arena.kinds[1]);
    Log(g6.arena.texts[1]);
    Log(g6.arena.kinds[1]);
}
PGY
program record_alias_write <<'PGY'
func RecordAlias(graph: Graph) -> Graph {
    var arena: Arena = graph.arena;
    ArraySet(arena.texts, 1, "y");
    return Graph(graph.ok, arena);
}

func Main() -> Void {
    let graph: Graph = Graph(true, Arena([0, 1, 1], ["a", "2", "c"]));
    let out: Graph = RecordAlias(graph);
    Log(out.arena.texts[1]);
    Log(graph.arena.texts[1]);
    Log(graph.arena.kinds[1]);
}
PGY
program alias_write_controls <<'PGY'
func PathAfter(graph: Graph) -> Graph {
    var texts: Array<String> = graph.arena.texts;
    ArraySet(texts, 1, "y");
    Log(graph.arena.texts[1]);
    return Graph(true, Arena([5], texts));
}

func EnclosingAfter(graph: Graph) -> Graph {
    var texts: Array<String> = graph.arena.texts;
    ArraySet(texts, 1, "y");
    let arena: Arena = graph.arena;
    return Graph(true, Arena(arena.kinds, texts));
}

func NoOtherRead(graph: Graph) -> Graph {
    var texts: Array<String> = graph.arena.texts;
    ArraySet(texts, 1, "y");
    return Graph(true, Arena([5], texts));
}

func Main() -> Void {
    let g0: Graph = Graph(true, Arena([0, 1, 1], ["a", "2", "c"]));
    let g0_out: Graph = PathAfter(g0);
    Log(g0_out.arena.texts[1]);
    Log(g0.arena.texts[1]);
    Log(g0.arena.kinds[1]);
    let g1: Graph = Graph(true, Arena([0, 1, 1], ["a", "2", "c"]));
    let g1_out: Graph = EnclosingAfter(g1);
    Log(g1_out.arena.texts[1]);
    Log(g1.arena.texts[1]);
    Log(g1.arena.kinds[1]);
    let g2: Graph = Graph(true, Arena([0, 1, 1], ["a", "2", "c"]));
    let g2_out: Graph = NoOtherRead(g2);
    Log(g2_out.arena.texts[1]);
    Log(g2.arena.texts[1]);
    Log(g2.arena.kinds[1]);
}
PGY
program alias_copy_keeps_formal <<'PGY'
struct Wide {
    graph: Graph;
    others: Array<Arena>;
}

struct Holder {
    wide: Wide;
    ok: Bool;
}

func BindArena(arena: Arena) -> Arena {
    var kinds: Array<Int> = arena.kinds;
    ArraySet(kinds, 1, 9);
    var bound: Arena = arena;
    bound.kinds = kinds;
    return bound;
}

func Rebind(wide: Wide) -> Wide {
    let arena: Arena = BindArena(wide.graph.arena);
    var out: Wide = wide;
    out.graph = Graph(wide.graph.ok, arena);
    return out;
}

func Main() -> Void {
    let holder: Holder = Holder(Wide(Graph(true, Arena([0, 1, 1], ["a", "2", "c"])), [Arena([5], ["d"])]), true);
    var wide: Wide = holder.wide;
    let rebound: Wide = Rebind(wide);
    wide = rebound;
    Log(wide.graph.arena.kinds[1]);
    Log(holder.wide.graph.arena.kinds[1]);
    Log(ArrayLength(wide.others));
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

# runs_like_native NAME LEG: LEG's artifact prints native C's output.
runs_like_native() {
    local name="$1" leg="$2"
    "$WORK_DIR/$name-$leg.exe" </dev/null 2>&1 | tr -d '\r' >"$WORK_DIR/$name-$leg.out" ||
        fail "$leg $name exited non-zero"
    if [[ "$leg" == native-c ]]; then
        [[ -s "$WORK_DIR/$name-$leg.out" ]] || fail "native-c $name printed nothing"
        return
    fi
    cmp -s "$WORK_DIR/$name-native-c.out" "$WORK_DIR/$name-$leg.out" || {
        diff "$WORK_DIR/$name-native-c.out" "$WORK_DIR/$name-$leg.out" >&2 || true
        fail "$leg $name differs from native C"
    }
}

# matches_native NAME [LLVM_MAY_REFUSE]: native C's output, printed again by
# native LLVM and default C, and by default LLVM unless LLVM_MAY_REFUSE lets
# it refuse at codegen instead.
matches_native() {
    local name="$1" llvm_may_refuse="${2:-}" leg
    for leg in native-c native-llvm default-c; do
        build "$name" "$leg" || { cat "$WORK_DIR/$name-$leg.log" >&2; fail "$leg refused $name"; }
        runs_like_native "$name" "$leg"
    done
    if build "$name" default-llvm; then
        runs_like_native "$name" default-llvm
        return
    fi
    [[ -n "$llvm_may_refuse" ]] ||
        { cat "$WORK_DIR/$name-default-llvm.log" >&2; fail "default-llvm refused $name"; }
    [[ ! -e "$WORK_DIR/$name-default-llvm.exe" ]] ||
        fail "default-llvm published an artifact for refused $name"
    tr -d '\r' <"$WORK_DIR/$name-default-llvm.log" | grep -q '^CODEGEN ERROR: ' ||
        { cat "$WORK_DIR/$name-default-llvm.log" >&2; fail "default-llvm refused $name before codegen"; }
}

matches_native alias_writes_formal
matches_native record_alias_write llvm-may-refuse
matches_native alias_write_controls
matches_native alias_copy_keeps_formal llvm-may-refuse

echo "[$LABEL] 8 alias writes that also read the formal, 3 controls and a copied alias that keeps its formal print native C's output on native LLVM and default C/LLVM (default LLVM prints it or refuses the record-member alias and the nested record at codegen): PASS"
