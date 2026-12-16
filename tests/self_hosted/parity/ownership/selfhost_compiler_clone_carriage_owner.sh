#!/usr/bin/env bash
# Compiler Clone landings carried through self-host MIR to the direct routes.
# The self-host MIR producer writes each copy the checker selects
# (mir/clone_site_projection_owner.pgy) as the `Clone(...)` call native writes
# (mir/compiler_clone_landing_owner.pgy, decision 2026-12-07); direct C and
# LLVM run it as an explicit Clone, so an Array, String or record a later write
# would otherwise share runs as native does, with no memory error under
# AddressSanitizer. A record is copied field by field
# (direct_mir_scalar_program_logical_record_clone_owner.pgy), as an explicit
# Clone of a record is. The installed default LLVM route takes the same copies.
# A write to a nested map without a proved ownership transfer, a record Clone
# of a value that is not a place, a definition with its copy removed, and an
# instruction carrying the retired `expr0_clone_sites` list are refused on
# both backends. An ArraySort or ArrayReverse result is a copy of its
# receiver: it lands on the call, or a growth of the receiver under it is
# refused. A permutation of a local's member path lands the copies of that
# local a later read sees, as an ArraySet of the path does.
set -euo pipefail
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
pgy_prepend_windows_runtime_paths
LABEL="self-host-compiler-clone-carriage"
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
CC="${PGY_SELFHOST_CC:-gcc}"; CLANG="${PGY_SELFHOST_CLANG:-clang}"
PYTHON_BIN="${PYTHON_BIN:-$(command -v python3 || command -v python || true)}"
WORK_REL=".tmp/self_hosted/compiler_clone_carriage"
WORK_DIR="$ROOT_DIR/$WORK_REL"
FIXTURES="tests/cases/function_param_flow_summary"
fail() { echo "[$LABEL] $*" >&2; exit 1; }
[[ -x "$PGY" ]] || fail "missing compiler: $PGY"
[[ -x "$DRIVER" ]] || fail "missing installed self-host driver: $DRIVER"
rm -rf "$WORK_DIR"; mkdir -p "$WORK_DIR"

# Each of the first programs has one landing: an Array binding initializer, an
# Array argument beside the same Array given inout (before and after it), a
# String element kept by the callee, and a String element given to an opaque
# call. The record programs land a record argument a callee grows (twice, on
# each loop pass, and before a read of the caller's copy) or whose field alias
# an inout callee writes.
STEMS="local_copy_source_sorted_landed_valid by_value_argument_before_its_inout_landed_valid by_value_argument_beside_its_inout_landed_valid string_element_kept_by_callee_landed_valid string_element_tostring_opaque_call_landed_valid"
RECORD_STEMS="default_aggregate_move_reuse_landed_valid default_aggregate_move_loop_reuse_landed_valid by_value_formal_array_sorted_landed_valid by_value_field_alias_written_by_inout_callee_landed_valid"
# Two parts of one value that name one storage land the earlier part's copy:
# constructor parts through a local alias, constructor parts returned, and
# (below) two record elements of a literal and a member path written before
# it joins a constructor.
RECORD_STEMS="$RECORD_STEMS one_storage_through_alias_in_two_parts_landed_valid one_storage_in_two_constructor_parts_returned_landed_valid"
for stem in $STEMS $RECORD_STEMS; do cp "$ROOT_DIR/$FIXTURES/$stem.pgy" "$WORK_DIR/$stem.pgy"; done
# A nested record (a record, an Int, an Array<Int>, a String and an
# Array<String> inside) landed at a growing callee's argument.
cat >"$WORK_DIR/nested_record_landed.pgy" <<'EOF'
struct Inner {
    n: Int;
    ids: Array<Int>;
}

struct Outer {
    inner: Inner;
    tag: String;
    names: Array<String>;
}

func Grow(o: Outer) -> Outer {
    var ids: Array<Int> = o.inner.ids;
    var names: Array<String> = o.names;
    ArraySet(ids, 0, 9);
    ArrayPush(ids, 5);
    ArrayPush(names, "z");
    return Outer(Inner(o.inner.n + 1, ids), "new", names);
}

func Main() -> Int {
    let o: Outer = Outer(Inner(2, [1, 2]), "t", ["a"]);
    let p: Outer = Grow(o);
    Print(ToString(ArrayLength(o.inner.ids) + ArrayLength(p.inner.ids) + ArrayLength(o.names) + ArrayLength(p.names)));
    Print(ToString(o.inner.ids[0] * 10 + p.inner.n));
    Print(o.tag);
    return 0;
}
EOF
cat >"$WORK_DIR/literal_record_elements_one_storage.pgy" <<'EOF'
struct Rec {
    items: Array<Int>;
    tag: Int;
}

func Make() -> Array<Rec> {
    let r: Rec = Rec([1, 2], 7);
    return [r, r];
}

func Main() -> Int {
    let rs: Array<Rec> = Make();
    var first: Rec = rs[0];
    ArrayPush(first.items, 3);
    Print(ToString(ArrayLength(rs[1].items) + rs[1].tag * 10));
    return 0;
}
EOF
cat >"$WORK_DIR/member_written_before_constructor_part.pgy" <<'EOF'
struct Pair {
    left: Array<Int>;
    right: Array<Int>;
}

func Build() -> Pair {
    var held: Pair = Pair([1], [2]);
    let rows: Array<Int> = [5, 6];
    held.left = rows;
    return Pair(held.left, rows);
}

func Main() -> Int {
    var pair: Pair = Build();
    ArrayPush(pair.left, 7);
    Print(ToString(ArrayLength(pair.left) * 10 + ArrayLength(pair.right)));
    return 0;
}
EOF
# A record holding an Array in two parts lands the earlier part's copy, a
# String beside the Array included. A record of Strings and scalars holds no
# buffer, so the same two parts share nothing and take no copy (decision
# 2026-10-23: parts that hold no storage are left as they are); both run as
# native under ASan.
cat >"$WORK_DIR/text_and_rows_in_two_parts.pgy" <<'EOF'
struct Tagged {
    name: String;
    ids: Array<Int>;
}

struct TwoTagged {
    first: Tagged;
    second: Tagged;
}

func Make(name: String) -> TwoTagged {
    let t: Tagged = Tagged(name, [1]);
    return TwoTagged(t, t);
}

func Main() -> Int {
    var two: TwoTagged = Make(Concat("ab", "cd"));
    ArrayPush(two.first.ids, 7);
    Print(two.second.name);
    Print(ToString(ArrayLength(two.second.ids) * 10 + ArrayLength(two.first.ids)));
    return 0;
}
EOF
cat >"$WORK_DIR/unshared_text_record_parts.pgy" <<'EOF'
struct Text {
    body: String;
    size: Int;
}

struct TwoTexts {
    first: Text;
    second: Text;
}

func Make(body: String) -> TwoTexts {
    let t: Text = Text(body, StringLength(body));
    return TwoTexts(t, t);
}

func Main() -> Int {
    let two: TwoTexts = Make(Concat("ab", "cd"));
    Print(two.first.body);
    Print(ToString(two.second.size * 10 + StringLength(two.second.body)));
    return 0;
}
EOF
# Two class parts built from constructor temporaries in a program with no
# local binding: a temporary part names no local row, so the parts share
# nothing and take no copy.
cat >"$WORK_DIR/unshared_temporary_class_parts.pgy" <<'EOF'
class Point {
    let x: Int;
    let y: Int;
}

class Span {
    let to: Point;
    let from: Point;
}

func MakeSpan(a: Int, b: Int) -> Span {
    return Span(Point(b, a), Point(a, b));
}

func Main() -> Int {
    Print(ToString(MakeSpan(3, 9).to.x - MakeSpan(3, 9).from.x));
    return 0;
}
EOF
# A record of 18 Arrays rebuilt from a formal's fields beside another field
# of that formal: the parts name disjoint paths of `tree`, so nothing is
# copied. Two origin rows per field outgrew a walk of 32 rows, which read
# as sharing and copied the whole rebuilt record.
cat >"$WORK_DIR/unshared_wide_record_parts.pgy" <<'EOF'
struct Arena {
    k0: Array<Int>;
    k1: Array<Int>;
    k2: Array<Int>;
    k3: Array<Int>;
    k4: Array<Int>;
    k5: Array<Int>;
    k6: Array<Int>;
    k7: Array<Int>;
    k8: Array<Int>;
    k9: Array<Int>;
    k10: Array<Int>;
    k11: Array<Int>;
    k12: Array<Int>;
    k13: Array<Int>;
    k14: Array<Int>;
    k15: Array<Int>;
    k16: Array<Int>;
    k17: Array<Int>;
}

struct Tree {
    arena: Arena;
    rows: Array<Int>;
}

func Rebind(tree: Tree) -> Tree {
    let arena: Arena = tree.arena;
    var first: Array<Int> = arena.k0;
    ArrayPush(first, 5);
    let bound: Arena = Arena(first, arena.k1, arena.k2, arena.k3, arena.k4, arena.k5, arena.k6, arena.k7, arena.k8, arena.k9, arena.k10, arena.k11, arena.k12, arena.k13, arena.k14, arena.k15, arena.k16, arena.k17);
    return Tree(bound, tree.rows);
}

func Main() -> Int {
    let next: Tree = Rebind(Tree(Arena([1], [2], [3], [4], [5], [6], [7], [8], [9], [10], [11], [12], [13], [14], [15], [16], [17], [18]), [7, 8]));
    Print(ToString(ArrayLength(next.arena.k0) * 100 + next.arena.k17[0] * 10 + ArrayLength(next.rows)));
    return 0;
}
EOF
# An explicit Clone of a three-field record: writing the copy's Array leaves
# the source's as it was.
cat >"$WORK_DIR/explicit_record_clone.pgy" <<'EOF'
struct Inner {
    n: Int;
    tag: String;
}

struct Outer {
    inner: Inner;
    ids: Array<Int>;
    flag: Bool;
}

func Main() -> Int {
    let p: Outer = Outer(Inner(4, "t"), [1, 2], true);
    let q: Outer = Clone(p);
    var ids: Array<Int> = q.ids;
    ArraySet(ids, 0, 9);
    Print(ToString(p.ids[0] * 10 + ids[0]));
    Print(q.inner.tag);
    Print(ToString(q.inner.n));
    return 0;
}
EOF

cat >"$WORK_DIR/owned_field_copy_set.pgy" <<'EOF'
struct Calls { target_names: Array<String>; }
struct Graph { arena: Calls; }

func MakeGraph() -> Graph { return Graph(Calls(["original"])); }

func Observe(ref graph: Graph) -> String { return graph.arena.target_names[0]; }

func Main() -> Void {
    let graph = MakeGraph();
    var target_names: Array<String> = graph.arena.target_names;
    ArraySet(target_names, 0, "changed");
    Log(Observe(graph));
    Log(target_names[0]);
}
EOF
cat >"$WORK_DIR/explicit_map_clone.pgy" <<'EOF'
func Main() -> Int {
    var values: HashMap<String, Int> = MapNew();
    MapSet(values, "old", 1);
    let snapshot: HashMap<String, Int> = Clone(values);
    MapSet(values, "new", 2);
    Log(MapSize(snapshot));
    Log(MapSize(values));
    return 0;
}
EOF
cat >"$WORK_DIR/explicit_bool_clone_return.pgy" <<'EOF'
struct Snapshot { flags: Array<Bool>; }

func TakeSnapshot(flags: Array<Bool>) -> Snapshot {
    return Snapshot(Clone(flags));
}

func Forward(flags: Array<Bool>) -> Snapshot {
    return TakeSnapshot(flags);
}

func Main() -> Int {
    var flags: Array<Bool> = [false, true];
    let snapshot: Snapshot = Forward(flags);
    flags[0] = true;
    Log(snapshot.flags[0]);
    Log(flags[0]);
    return 0;
}
EOF
# An explicit Clone initializer is the copy a landing writes: a later push of
# a borrowed String into it is an owned push (native's ArrayPushOwnedString).
# The round-trip route reads every landed Clone back as this source.
cat >"$WORK_DIR/explicit_clone_member_push.pgy" <<'EOF'
struct Rows { types: Array<String>; }

func Capture(inout rows: Rows) -> Int {
    var types: Array<String> = Clone(rows.types);
    var count: Int = 0;
    while count < 3 {
        ArrayPush(types, "row");
        count = count + 1;
    }
    return ArrayLength(types);
}

func Main() -> Int {
    var rows: Rows = Rows(["seed"]);
    Log(Capture(rows));
    Log(rows.types[0]);
    return 0;
}
EOF
# An explicit owned push into a Clone keeps its elements owned: the push
# carries an owned-string-push receipt and the Clone's release frees the text.
cat >"$WORK_DIR/explicit_clone_owned_push.pgy" <<'EOF'
struct Rows { types: Array<String>; }

func Capture(inout rows: Rows) -> Int {
    var types: Array<String> = Clone(rows.types);
    var count: Int = 0;
    while count < 3 {
        ArrayPushOwnedString(types, Concat("row", ToString(count)));
        count = count + 1;
    }
    Log(types[3]);
    return ArrayLength(types);
}

func Main() -> Int {
    var rows: Rows = Rows(["seed"]);
    Log(Capture(rows));
    Log(rows.types[0]);
    return 0;
}
EOF
# One Array<String> local given to three constructors. Each input that a
# later one follows (in the same statement list, or after the `if` holding
# it) lands a copy, as native's move owner does, and the last input takes
# the local. The driver at d646852be lands no copy and refuses it on both
# direct legs with `constructor input has no hand-off fact`.
cat >"$WORK_DIR/constructor_inputs_reused_landed.pgy" <<'EOF'
struct Rows { names: Array<String>; }

func Main() -> Int {
    var names: Array<String> = [];
    ArrayPushOwnedString(names, Concat("a", "b"));
    let first: Rows = Rows(names);
    let total: Int = ArrayLength(first.names);
    if total > 0 {
        let second: Rows = Rows(names);
        Log(second.names[0]);
    }
    let third: Rows = Rows(names);
    Log(total + ArrayLength(third.names));
    return 0;
}
EOF
# A copy selected inside a binary condition: the MIR lane writes the root in
# one pair of parentheses, `(a && F(xs[i]).ok)`, and the landing keeps them.
cat >"$WORK_DIR/binary_condition_argument_landed.pgy" <<'EOF'
struct Fact { ok: Bool; name: String; extra: String; }
struct Plan { types: Array<String>; rows: Array<Int>; }

func Shape(type_name: String) -> Fact {
    if type_name == "" { return Fact(false, "", ""); }
    return Fact(true, type_name, Concat("x", type_name));
}

func FactFrom(type_name: String) -> Fact {
    let shape: Fact = Shape(type_name);
    if !shape.ok { return Fact(false, "", ""); }
    return Fact(true, shape.name, shape.extra);
}

func Count(ref plan: Plan) -> Int {
    var total: Int = 0;
    var row: Int = 0;
    while row < ArrayLength(plan.rows) {
        let at: Int = plan.rows[row];
        if at >= 0 && at < ArrayLength(plan.types) && FactFrom(plan.types[at]).ok {
            total = total + 1;
        }
        row = row + 1;
    }
    return total;
}

func Main() -> Int {
    let plan: Plan = Plan(["a", "", "b"], [0, 1, 2, 5]);
    Log(Count(plan));
    Log(plan.types[2]);
    return 0;
}
EOF
# ArraySort returns its receiver's storage: reversing the result while the
# receiver is read again lands the copy on the sort's result, as native does.
cat >"$WORK_DIR/sorted_result_landed.pgy" <<'EOF'
func Main() -> Int {
    var xs: Array<Int> = [3, 1, 2];
    var sorted: Array<Int> = ArraySort(xs);
    let reversed: Array<Int> = ArrayReverse(sorted);
    Print(ToString(xs[0] * 10 + reversed[0]));
    return 0;
}
EOF
# A permutation of a local's member path changes the local's storage: the
# copy a constructor took of the path before it, the path a copy side permutes,
# a sorted result kept beside the copy, and a value a callee returned holding
# the path are each copied first, as native lands them. The driver before this
# rule printed the permuted rows through the copy.
MEMBER_PATH_DECLS='struct Facts {
    rows: Array<Int>;
    ok: Bool;
}

struct Base {
    rows: Array<Int>;
    count: Int;
}

func FactsFrom(base: Base) -> Facts {
    return Facts(base.rows, true);
}
'
member_path_program() {
    printf '%s\nfunc Main() -> Int {\n%s\n    return 0;\n}\n' "$MEMBER_PATH_DECLS" "$2" >"$WORK_DIR/$1.pgy"
}
member_path_program member_path_reversed_copy_landed '    var base: Base = Base([1, 2], 2);
    let copy: Facts = Facts(base.rows, true);
    ArrayReverse(base.rows);
    Print(ToString(copy.rows[0] * 10 + base.rows[0]));'
member_path_program member_path_copy_side_reversed_landed '    let base: Base = Base([1, 2], 2);
    var outer: Facts = Facts(base.rows, true);
    ArrayReverse(outer.rows);
    Print(ToString(base.rows[0] * 10 + outer.rows[0]));'
member_path_program member_path_sorted_result_copy_landed '    var base: Base = Base([2, 1], 2);
    let copy: Facts = Facts(base.rows, true);
    let sorted: Array<Int> = ArraySort(base.rows);
    Print(ToString(copy.rows[0] * 100 + sorted[0] * 10 + base.rows[0]));'
member_path_program member_path_reversed_returned_loan_landed '    var base: Base = Base([1, 2], 2);
    let held: Facts = FactsFrom(base);
    ArrayReverse(base.rows);
    Print(ToString(held.rows[0] * 10 + base.rows[0]));'
MEMBER_PATH_STEMS="member_path_reversed_copy_landed member_path_copy_side_reversed_landed"
MEMBER_PATH_STEMS="$MEMBER_PATH_STEMS member_path_sorted_result_copy_landed member_path_reversed_returned_loan_landed"
"$CLANG" -DPGY_LLVM_ENABLED -I"$ROOT_DIR/src" -I"$ROOT_DIR/src/runtime" \
    -c "$ROOT_DIR/src/runtime/pgy_runtime_lib.c" -o "$WORK_DIR/runtime.o" 2>/dev/null ||
    fail "runtime object did not compile"
# produce_landed_mir STEM: run STEM on native C and write its self-host MIR.
# The fixtures other than explicit_* spell no Clone: each Clone call in their
# MIR is a compiler landing, and there must be one; an unshared_* one has none.
produce_landed_mir() {
    local stem="$1" want=some
    [[ "$stem" != unshared_* ]] || want=none
    "$PGY" --native-pipeline --backend=c "$WORK_DIR/$stem.pgy" -o "$WORK_DIR/$stem.native.exe" \
        >/dev/null 2>"$WORK_DIR/$stem.native.err" || fail "$stem native compile failed"
    "$WORK_DIR/$stem.native.exe" | tr -d '\r' >"$WORK_DIR/$stem.native.run"
    (cd "$ROOT_DIR" && "$DRIVER" --emit-mir-json-verified "$WORK_REL/$stem.pgy" \
        -o "$WORK_REL/$stem.mir.json") >/dev/null 2>"$WORK_DIR/$stem.mir.err" ||
        fail "$stem MIR production failed"
    [[ "$stem" == explicit_* ]] || "$PYTHON_BIN" - "$WORK_DIR/$stem.mir.json" "$want" <<'PY' ||
import json, sys
document = json.load(open(sys.argv[1], encoding="utf-8"))
landed = sum(1 for routine in document["routines"] for block in routine["blocks"]
             for row in block["instructions"] for lane in ("expr0_graph", "expr1_graph")
             for node in (row.get(lane) or {}).get("nodes") or []
             if node["kind"] == "call" and node.get("call_target_name") == "Clone")
sys.exit(0 if (landed > 0) == (sys.argv[2] == "some") else 1)
PY
        fail "$stem MIR compiler Clone calls: expected $want"
}
for stem in $STEMS $RECORD_STEMS nested_record_landed explicit_record_clone owned_field_copy_set \
    explicit_map_clone explicit_bool_clone_return explicit_clone_member_push explicit_clone_owned_push sorted_result_landed \
    constructor_inputs_reused_landed \
    binary_condition_argument_landed literal_record_elements_one_storage member_written_before_constructor_part \
    text_and_rows_in_two_parts unshared_text_record_parts unshared_temporary_class_parts unshared_wide_record_parts; do
    produce_landed_mir "$stem"
    for backend in c llvm; do
        suffix=c; [[ "$backend" == llvm ]] && suffix=ll
        (cd "$ROOT_DIR" && "$DRIVER" "--mir-json-backend=$backend" "$WORK_REL/$stem.mir.json" \
            -o "$WORK_REL/$stem.direct.$suffix") >"$WORK_DIR/$stem.direct-$backend.out" 2>&1 ||
            fail "$stem direct $backend failed: $(grep -m1 -o 'CODEGEN ERROR.*' "$WORK_DIR/$stem.direct-$backend.out")"
    done
    # The five collection cases have complete source and result recipes.
    leak_check=0
    case "$stem" in
        explicit_map_clone) leak_check=1; printf '1\n2\n' >"$WORK_DIR/$stem.expected" ;;
        explicit_bool_clone_return) leak_check=1; printf 'false\ntrue\n' >"$WORK_DIR/$stem.expected" ;;
        explicit_clone_member_push) leak_check=1; printf '4\nseed\n' >"$WORK_DIR/$stem.expected" ;;
        explicit_clone_owned_push) leak_check=1; printf 'row2\n4\nseed\n' >"$WORK_DIR/$stem.expected" ;;
        constructor_inputs_reused_landed) leak_check=1; printf 'ab\n2\n' >"$WORK_DIR/$stem.expected" ;;
    esac
    [[ "$leak_check" == 0 ]] || cmp -s "$WORK_DIR/$stem.expected" "$WORK_DIR/$stem.native.run" ||
        fail "$stem native behavior differs from the expected copy"
    "$CC" -x c -std=c11 -g -fsanitize=address -fno-omit-frame-pointer \
        -I"$ROOT_DIR/src" -I"$ROOT_DIR/src/runtime" -pthread "$WORK_DIR/$stem.direct.c" -lm \
        -o "$WORK_DIR/$stem.direct-c.asan" >/dev/null 2>"$WORK_DIR/$stem.direct-c.compile.err" ||
        fail "$stem direct C did not compile"
    ASAN_OPTIONS=detect_leaks=$leak_check "$WORK_DIR/$stem.direct-c.asan" 2>"$WORK_DIR/$stem.direct-c.asan.err" |
        tr -d '\r' >"$WORK_DIR/$stem.direct-c.run" || fail "$stem direct C failed under AddressSanitizer"
    cmp -s "$WORK_DIR/$stem.direct-c.run" "$WORK_DIR/$stem.native.run" || fail "$stem direct C runs unlike native"
    "$CLANG" -fsanitize=address -x ir "$WORK_DIR/$stem.direct.ll" -x none "$WORK_DIR/runtime.o" -pthread -lm \
        -o "$WORK_DIR/$stem.direct-llvm.asan" >/dev/null 2>"$WORK_DIR/$stem.direct-llvm.compile.err" ||
        fail "$stem direct LLVM did not link"
    ASAN_OPTIONS=detect_leaks=$leak_check "$WORK_DIR/$stem.direct-llvm.asan" 2>"$WORK_DIR/$stem.direct-llvm.asan.err" |
        tr -d '\r' >"$WORK_DIR/$stem.direct-llvm.run" || fail "$stem direct LLVM failed under AddressSanitizer"
    cmp -s "$WORK_DIR/$stem.direct-llvm.run" "$WORK_DIR/$stem.native.run" || fail "$stem direct LLVM runs unlike native"
done

# The member-path permutations run on the default C route, which reads the
# landed copies back, under ASan. The general emitter has no row yet for a
# permutation statement of a member path or an ArraySort result of one, so
# both direct legs refuse them; when a leg admits one, it moves to the loop
# above and runs there.
for stem in $MEMBER_PATH_STEMS; do
    produce_landed_mir "$stem"
    (cd "$ROOT_DIR" && env -u PGY_NATIVE_PIPELINE PGY_SELF_DRIVER_BIN="$DRIVER" \
            "$PGY" "$WORK_REL/$stem.pgy" --emit-c -o "$WORK_REL/$stem.default.c" &&
        "$CC" -x c -std=c11 -O0 -g -fsanitize=address -fno-omit-frame-pointer \
            -D_POSIX_C_SOURCE=200809L -Isrc -Isrc/runtime -pthread "$WORK_REL/$stem.default.c" \
            -o "$WORK_REL/$stem.default-asan.exe" -lm) >"$WORK_DIR/$stem.default.log" 2>&1 ||
        fail "$stem did not build on the default C route with ASan"
    ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 "$WORK_DIR/$stem.default-asan.exe" </dev/null \
        2>"$WORK_DIR/$stem.default-asan.err" | tr -d '\r' >"$WORK_DIR/$stem.default.run" ||
        fail "$stem default C failed under AddressSanitizer"
    cmp -s "$WORK_DIR/$stem.default.run" "$WORK_DIR/$stem.native.run" || fail "$stem default C runs unlike native"
    for backend in c llvm; do
        output="$WORK_REL/$stem.direct.$backend.out"
        if (cd "$ROOT_DIR" && "$DRIVER" "--mir-json-backend=$backend" "$WORK_REL/$stem.mir.json" \
                -o "$output") >"$WORK_DIR/$stem.direct-$backend.log" 2>&1; then
            fail "$stem direct $backend is admitted now: run it in the loop above"
        fi
        grep -Fq 'CODEGEN ERROR' "$WORK_DIR/$stem.direct-$backend.log" ||
            fail "$stem direct $backend failed without a CODEGEN ERROR"
        [[ ! -e "$ROOT_DIR/$output" ]] || fail "$stem direct $backend emitted an artifact it refused"
    done
done

"$PYTHON_BIN" - "$WORK_DIR/owned_field_copy_set.mir.json" "$WORK_DIR" <<'PY'
import copy
import json
from pathlib import Path
import sys

def uncopy(instruction):
    # Take back the compiler Clone written at the lane root, leaving the
    # instruction as the producer would write it without the copy.
    graph = instruction["expr0_graph"]
    nodes = graph["nodes"]
    root = nodes[graph["root"]]
    callee = nodes[root["left"]]
    assert root["kind"] == "call_argument" and callee.get("call_target_name") == "Clone"
    start, argument = root["left"] + 1, root["right"]
    assert graph["root"] == len(nodes) - 1 and argument == graph["root"] - 1
    kept = nodes[start:argument + 1]
    for node in kept:
        for side in ("left", "right"):
            if node[side] is not None:
                node[side] -= start
    graph["nodes"], graph["root"] = kept, argument - start
    instruction["expr0"] = kept[-1]["text"]
    instruction["expr0_local_refs"] = [dict(ref, node=ref["node"] - start)
                                       for ref in instruction.get("expr0_local_refs") or [] if ref["node"] >= start]

source, output = map(Path, sys.argv[1:])
program = json.loads(source.read_text(encoding="utf-8"))
fixture = (output / "owned_field_copy_set.pgy").read_text(encoding="utf-8")
loaned = fixture.replace('    ArraySet(target_names', '    let view = target_names[0];\n    ArraySet(target_names')
loaned = loaned.replace('    Log(target_names[0]);', '    Log(view);')
(output / "owned_field_copy_loan.pgy").write_text(loaned, encoding="utf-8")
for mutation in ("missing_initializer_copy", "missing_owned_set_receipt", "wrong_set_receiver"):
    broken = copy.deepcopy(program)
    main = next(routine for routine in broken["routines"] if routine["name"] == "Main")
    instructions = [row for block in main["blocks"] for row in block["instructions"]]
    if mutation == "missing_initializer_copy":
        definition = next(row for row in instructions if row.get("arg0") == "target_names")
        uncopy(definition)
    else:
        store = next(row for row in instructions if row.get("arg0") == "ArraySet")
        receipt = store["collection_ownership_receipt"]
        assert receipt["kind"] == "owned-string-set"
        if mutation == "missing_owned_set_receipt":
            store["collection_ownership_receipt"] = None
        else:
            graph = next(row for row in main["source_locals"] if row["name"] == "graph")
            receipt["receiver_binding_syntax_id"] = graph["binding_syntax_id"]
    (output / f"{mutation}.mir.json").write_text(
        json.dumps(broken, separators=(",", ":")), encoding="utf-8")
PY

for mutation in missing_initializer_copy missing_owned_set_receipt wrong_set_receiver; do
    for backend in c llvm; do
        output="$WORK_REL/$mutation.$backend.out"
        if (cd "$ROOT_DIR" && "$DRIVER" "--mir-json-backend=$backend" \
                "$WORK_REL/$mutation.mir.json" -o "$output") \
                >"$WORK_DIR/$mutation.$backend.log" 2>&1; then
            fail "direct $backend accepted an owned field copy with $mutation"
        fi
        [[ ! -e "$ROOT_DIR/$output" ]] || fail "direct $backend emitted an artifact with $mutation"
    done
done

if (cd "$ROOT_DIR" && "$DRIVER" --emit-mir-json-verified "$WORK_REL/owned_field_copy_loan.pgy" \
        -o "$WORK_REL/owned_field_copy_loan.mir.json") >"$WORK_DIR/owned_field_copy_loan.log" 2>&1; then
    fail "a loan of the element the owned set releases escaped the source check"
fi
[[ ! -e "$WORK_DIR/owned_field_copy_loan.mir.json" ]] || fail "the rejected loan published MIR"
grep -Fq 'indexed_string_use_after_element_release' "$WORK_DIR/owned_field_copy_loan.log" ||
    fail "the loan was refused before its element release check"

# An ArrayReverse result shares its receiver; growing the receiver while the
# result is read again is refused (native copies; the self-host has no growth
# landing yet). The previous driver ran it reading freed storage.
cat >"$WORK_DIR/reversed_result_grown.pgy" <<'EOF'
func Main() -> Int {
    var xs: Array<Int> = [3];
    let reversed: Array<Int> = ArrayReverse(xs);
    var i: Int = 0;
    while i < 64 {
        ArrayPush(xs, i);
        i = i + 1;
    }
    Print(ToString(reversed[0] + ArrayLength(xs)));
    return 0;
}
EOF
if (cd "$ROOT_DIR" && "$DRIVER" --emit-mir-json-verified "$WORK_REL/reversed_result_grown.pgy" \
        -o "$WORK_REL/reversed_result_grown.mir.json") >"$WORK_DIR/reversed_result_grown.log" 2>&1; then
    fail "a receiver grown under its ArrayReverse result was admitted"
fi
[[ ! -e "$WORK_DIR/reversed_result_grown.mir.json" ]] || fail "the refused permutation alias published MIR"
grep -Fq 'unproved_exclusive_member_mutation' "$WORK_DIR/reversed_result_grown.log" ||
    fail "the permutation alias was refused for another reason"

# The installed default LLVM route copies the Array before it is sorted.
stem=local_copy_source_sorted_landed_valid
PGY_SELF_DRIVER_BIN="$DRIVER" "$PGY" --backend=llvm "$WORK_DIR/$stem.pgy" -o "$WORK_DIR/$stem.default.exe" \
    >"$WORK_DIR/$stem.default.out" 2>&1 || fail "$stem default LLVM route failed"
"$WORK_DIR/$stem.default.exe" | tr -d '\r' >"$WORK_DIR/$stem.default.run"
cmp -s "$WORK_DIR/$stem.default.run" "$WORK_DIR/$stem.native.run" || fail "$stem default LLVM route runs unlike native"

# The retired site list is refused where the MIR is read: a producer that
# lists a copy instead of writing it cannot reach an emitter.
"$PYTHON_BIN" - "$WORK_DIR/$stem.mir.json" "$WORK_DIR/forged_retired.mir.json" <<'PY'
import json, sys
src, out = sys.argv[1:]
document = json.load(open(src, encoding="utf-8"))
site = next(row for routine in document["routines"] for block in routine["blocks"]
            for row in block["instructions"] if str(row.get("expr0") or "").startswith("Clone("))
site["expr0_clone_sites"] = [site["expr0_graph"]["root"]]
open(out, "w", encoding="utf-8").write(json.dumps(document, separators=(",", ":")))
PY
# The nested map write now reaches the field lifetime owner, which finds an
# unproved competing use of the field; a record call result is not a place
# the record Clone may read again. A record whose member path grows holds the
# storage of a local the routine would release: an inout callee stored a
# by-value argument into it, and the self-host lands no copy of the argument
# yet (native copies it). Both direct backends ran it freeing that storage
# twice before the release refused it.
for stem in local_copy_map_held_at_field_changed_landed_valid \
    default_aggregate_move_cloned_growth_landed_valid inout_owned_param_input_return_moves_landed_valid; do
    case "$stem" in
        local_copy_map_held_at_field_changed_landed_valid) expect='collection field has an unproved competing use' ;;
        inout_owned_param_input_return_moves_landed_valid) expect='a member path of a record holding it may have grown it' ;;
        *) expect='stage=record-clone-source' ;;
    esac
    cp "$ROOT_DIR/$FIXTURES/$stem.pgy" "$WORK_DIR/$stem.pgy"
    (cd "$ROOT_DIR" && "$DRIVER" --emit-mir-json-verified "$WORK_REL/$stem.pgy" \
        -o "$WORK_REL/$stem.mir.json") >/dev/null 2>"$WORK_DIR/$stem.mir.err" ||
        fail "$stem MIR production failed"
    for backend in c llvm; do
        if (cd "$ROOT_DIR" && "$DRIVER" "--mir-json-backend=$backend" "$WORK_REL/$stem.mir.json" \
            -o "$WORK_REL/$stem.direct.$backend.out") >"$WORK_DIR/$stem.direct-$backend.log" 2>&1; then
            fail "direct $backend emitted $stem without proved storage"
        fi
        [[ ! -e "$WORK_DIR/$stem.direct.$backend.out" ]] || fail "direct $backend published rejected $stem"
        grep -Fq "$expect" "$WORK_DIR/$stem.direct-$backend.log" ||
            fail "direct $backend refused $stem for another reason: $(grep -m1 -o 'CODEGEN ERROR.*' "$WORK_DIR/$stem.direct-$backend.log")"
    done
done

for backend in c llvm; do
    if (cd "$ROOT_DIR" && "$DRIVER" "--mir-json-backend=$backend" "$WORK_REL/forged_retired.mir.json" \
        -o "$WORK_REL/forged_retired.$backend.out") >"$WORK_DIR/forged_retired.$backend.log" 2>&1; then
        fail "direct $backend accepted a retired compiler Clone site list"
    fi
    [[ ! -e "$WORK_DIR/forged_retired.$backend.out" ]] || fail "direct $backend published the retired site list"
    grep -Fq 'instruction carries a retired compiler Clone site list' "$WORK_DIR/forged_retired.$backend.log" ||
        fail "direct $backend refused the retired site list for another reason: $(head -3 "$WORK_DIR/forged_retired.$backend.log")"
done
echo "[$LABEL] compiler and explicit copies run as native on C and LLVM, including the owned field copy and subsequent set; member-path permutations land their copies and run as native on default C. Unsupported copies, the retired site list and missing field copy or owned-set evidence refused on both backends."
