#!/usr/bin/env bash
# The general direct-MIR route releases two values it used to leak: an
# Array<Int> made by Clone, and a record lent to a by-value formal that only
# reads it. MIR proves the read: each field read yields a value without
# storage, or an Array or record whose own uses only observe it or lend it to
# another such formal. A String field and an element of an Array<String>
# field are the caller's text: the callee may only observe or copy it in the
# statement that reads it (a length, a comparison, a Concat, a Log), or bind
# it to a String local whose reads do. A local bound from a field path, such
# as the one a for loop over a field walks, may only be read for its length
# and its elements.
# Each positive runs on native C/LLVM, the default C/LLVM routes and the
# general emitter's C backend with the same stdout, and the general emitter's
# C and LLVM run under ASan with no memory error and no leak.
# Each falsifier hands the record to a callee that grows its array through a
# local or stores the record in its result, that returns, stores or pushes
# elsewhere an element of its Array<String> field or its String field (read
# directly, through a for loop binding or through a String local), or that
# stores a field bound to a local. The caller must keep that record alive, so
# the release stays withheld: each one runs under ASan with no memory error
# and lists the leak it keeps. The element falsifiers build the record in a
# routine that ends before the element is read: releasing the record there
# frees the returned or stored text before Main reads it. The general route
# copies a String it pushes, so the pushed falsifier holds the fail-closed
# side: the proof counts any plain push of an element as leaving.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
source "$ROOT_DIR/tests/self_hosted/parity/linked_runtime_compile_profile_owner.sh"
pgy_selfhost_select_linked_runtime_compile_profile
pgy_prepend_windows_runtime_paths

LABEL="direct-mir-general-route-observed-record-release"
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
WORK_REL=".tmp/self_hosted/direct_mir_general_route_observed_record_release"
WORK_DIR="$ROOT_DIR/$WORK_REL"
CC="${PGY_SELFHOST_CC:-gcc}"
CLANG="${PGY_SELFHOST_CLANG:-clang}"
LEGS=(native-c native-llvm default-c default-llvm direct-c)

fail() { echo "[$LABEL] $*" >&2; exit 1; }
pgy_require_runnable_binary_here "$LABEL" "$PGY" || exit 1
pgy_require_runnable_binary_here "$LABEL" "$DRIVER" || exit 1
command -v "$CLANG" >/dev/null 2>&1 || fail "missing LLVM compiler: $CLANG"

rm -rf "$WORK_DIR"
mkdir -p "$WORK_DIR"

source "$ROOT_DIR/tests/ownership/sanitizer_liveness_controls.bash"

pgy_lsan_calibrate "$WORK_DIR" c "$CC" detect_leaks=1:halt_on_error=1 use_stacks=0:use_registers=0:exitcode=0 0 -fsanitize=address || fail "C sanitizer liveness calibration failed"
pgy_lsan_calibrate "$WORK_DIR" llvm "$CLANG" detect_leaks=1:halt_on_error=1 use_stacks=0:use_registers=0:exitcode=0 0 -fsanitize=address || fail "LLVM sanitizer liveness calibration failed"

runtime_object="$WORK_DIR/pgy-runtime-lib.o"
"$CLANG" "${PGY_SELFHOST_RUNTIME_C_COMPILE_FLAGS[@]}" -I"$ROOT_DIR/src" -I"$ROOT_DIR/src/runtime" \
    -c "$ROOT_DIR/src/runtime/pgy_runtime_lib.c" -o "$runtime_object" >"$WORK_DIR/runtime.log" 2>&1 ||
    { cat "$WORK_DIR/runtime.log" >&2; fail "LLVM runtime object did not compile"; }

# A nested record lent to a reader is released by its owner.
cat >"$WORK_DIR/record_read_call.pgy" <<'PGY'
struct Inner {
    rows: Array<Int>;
    names: Array<String>;
}

struct Outer {
    ok: Bool;
    inner: Inner;
}

func FirstRow(outer: Outer) -> Int {
    return outer.inner.rows[0];
}

func Main() -> Int {
    let outer: Outer = Outer(true, Inner([1], ["a"]));
    Log(FirstRow(outer));
    return 0;
}
PGY

# A Clone of a nested field grows on its own and is released; the record is
# lent on to a second reader and the caller reads it after the call.
cat >"$WORK_DIR/clone_forwarded_record.pgy" <<'PGY'
struct Inner {
    rows: Array<Int>;
}

struct Outer {
    ok: Bool;
    inner: Inner;
}

func FirstRow(outer: Outer) -> Int {
    return outer.inner.rows[0];
}

func Grow(outer: Outer) -> Int {
    var rows: Array<Int> = Clone(outer.inner.rows);
    ArrayPush(rows, 2);
    ArrayPush(rows, 3);
    return FirstRow(outer) + rows[2];
}

func Main() -> Int {
    let outer: Outer = Outer(true, Inner([1]));
    Log(Grow(outer));
    Log(outer.inner.rows[0]);
    return 0;
}
PGY

# A Clone made on every pass is released on the loop edge and the early return.
cat >"$WORK_DIR/clone_loop_exit.pgy" <<'PGY'
func Scan(ref source: Array<Int>, limit: Int) -> Int {
    var total: Int = 0;
    var index: Int = 0;
    while index < limit {
        var rows: Array<Int> = Clone(source);
        ArrayPush(rows, index);
        if index == 5 { return total + rows[2]; }
        total = total + rows[2];
        index = index + 1;
    }
    return total;
}

func Main() -> Int {
    let base: Array<Int> = [1, 2];
    let other: Array<Int> = [3, 4];
    Log(Scan(base, 200));
    Log(Scan(other, 3));
    Log(base[1]);
    return 0;
}
PGY

# Two Clones of one source grow apart; the source is read after both.
cat >"$WORK_DIR/clone_pair.pgy" <<'PGY'
func Sum(ref rows: Array<Int>) -> Int {
    var total: Int = 0;
    var index: Int = 0;
    while index < ArrayLength(rows) {
        total = total + rows[index];
        index = index + 1;
    }
    return total;
}

func Main() -> Int {
    let base: Array<Int> = [1, 2, 3];
    var left: Array<Int> = Clone(base);
    var right: Array<Int> = Clone(base);
    ArrayPush(left, 10);
    ArrayPush(right, 20);
    ArrayPush(right, 30);
    Log(Sum(left));
    Log(Sum(right));
    Log(Sum(base));
    return 0;
}
PGY

# A grown Clone is the routine's result. The general route refused this
# program before; its caller now owns and releases the Clone.
cat >"$WORK_DIR/clone_returned.pgy" <<'PGY'
func Extend(ref source: Array<Int>, extra: Int) -> Array<Int> {
    var rows: Array<Int> = Clone(source);
    ArrayPush(rows, extra);
    return rows;
}

func Main() -> Int {
    let base: Array<Int> = [4, 5];
    let longer: Array<Int> = Extend(base, 6);
    Log(ArrayLength(longer));
    Log(longer[2]);
    Log(ArrayLength(base));
    return 0;
}
PGY

# A grown Clone leaves its routine inside the returned record, whose owner
# releases it once.
cat >"$WORK_DIR/clone_record_result.pgy" <<'PGY'
struct Box {
    rows: Array<Int>;
}

func Make(ref source: Array<Int>) -> Box {
    var rows: Array<Int> = Clone(source);
    ArrayPush(rows, 3);
    return Box(rows);
}

func Main() -> Int {
    let base: Array<Int> = [1];
    let box: Box = Make(base);
    Log(box.rows[1]);
    Log(ArrayLength(base));
    return 0;
}
PGY

# Three record levels: every layer Clones what it received, grows it and
# wraps it in a new record returned outward; the originals stay intact.
cat >"$WORK_DIR/layered_clone_chain.pgy" <<'PGY'
struct Leaf {
    rows: Array<Int>;
    names: Array<String>;
}

struct Pair {
    left: Leaf;
    right: Leaf;
}

struct Branch {
    pair: Pair;
    extra: Array<Int>;
}

func CloneLeaf(ref leaf: Leaf, add: Int) -> Leaf {
    var rows: Array<Int> = Clone(leaf.rows);
    ArrayPush(rows, add);
    return Leaf(rows, ["c"]);
}

func ClonePair(ref pair: Pair, add: Int) -> Pair {
    return Pair(CloneLeaf(pair.left, add), CloneLeaf(pair.right, add + 1));
}

func CloneBranch(ref branch: Branch, add: Int) -> Branch {
    var extra: Array<Int> = Clone(branch.extra);
    ArrayPush(extra, add);
    return Branch(ClonePair(branch.pair, add), extra);
}

func Main() -> Int {
    let base: Branch = Branch(Pair(Leaf([1, 2], ["a"]), Leaf([3], ["b"])), [9]);
    var total: Int = 0;
    var round: Int = 0;
    while round < 5 {
        let copy: Branch = CloneBranch(base, round);
        total = total + copy.pair.right.rows[1] + copy.extra[1] + ArrayLength(copy.pair.left.rows);
        round = round + 1;
    }
    Log(total);
    Log(ArrayLength(base.pair.left.rows));
    Log(ArrayLength(base.extra));
    return 0;
}
PGY

# Falsifier: the callee grows the record's array through a local.
cat >"$WORK_DIR/record_grown_by_callee.pgy" <<'PGY'
struct Inner {
    rows: Array<Int>;
    names: Array<String>;
}

struct Outer {
    ok: Bool;
    inner: Inner;
}

func Grow(outer: Outer) -> Int {
    var rows: Array<Int> = outer.inner.rows;
    ArrayPush(rows, 2);
    ArrayPush(rows, 3);
    return ArrayLength(rows);
}

func Main() -> Int {
    let outer: Outer = Outer(true, Inner([1], ["a"]));
    Log(Grow(outer));
    return 0;
}
PGY

# The callee binds the record's field to a local it only reads.
cat >"$WORK_DIR/record_field_bound_reader.pgy" <<'PGY'
struct Inner {
    rows: Array<Int>;
}

func Last(inner: Inner) -> Int {
    let rows: Array<Int> = inner.rows;
    return rows[ArrayLength(rows) - 1];
}

func Main() -> Int {
    let inner: Inner = Inner([4, 5, 6]);
    Log(Last(inner));
    Log(inner.rows[0]);
    return 0;
}
PGY

# Falsifier: the callee stores the record in its result.
cat >"$WORK_DIR/record_stored_by_callee.pgy" <<'PGY'
struct Inner {
    rows: Array<Int>;
}

struct Box {
    inner: Inner;
}

func Wrap(inner: Inner) -> Box {
    return Box(inner);
}

func Main() -> Int {
    let inner: Inner = Inner([4, 5]);
    let box: Box = Wrap(inner);
    Log(box.inner.rows[1]);
    return 0;
}
PGY

# A Leaf holds an Array<String> whose elements are fresh Strings; the record
# releases them with its names.
LEAF_SOURCE='struct Leaf {
    rows: Array<Int>;
    names: Array<String>;
}

func MakeLeaf(seed: Int, size: Int) -> Leaf {
    var rows: Array<Int> = [];
    var names: Array<String> = [];
    var i: Int = 0;
    while i < size {
        ArrayPush(rows, seed + i);
        ArrayPushOwnedString(names, Concat("n", ToString(seed + i)));
        i = i + 1;
    }
    return Leaf(rows, names);
}
'
# Four record levels above the Leaf.
TREE_SOURCE='struct Pair {
    left: Leaf;
    right: Leaf;
}

struct Branch {
    pair: Pair;
    extra: Array<Int>;
}

struct Root {
    first: Branch;
    second: Branch;
    flag: Bool;
}

func MakePair(seed: Int, size: Int) -> Pair {
    return Pair(MakeLeaf(seed, size), MakeLeaf(seed + 100, size));
}

func MakeBranch(seed: Int, size: Int) -> Branch {
    var extra: Array<Int> = [seed];
    ArrayPush(extra, seed * 2);
    return Branch(MakePair(seed, size), extra);
}

func MakeRoot(seed: Int, size: Int) -> Root {
    return Root(MakeBranch(seed, size), MakeBranch(seed + 1000, size), true);
}
'

# Readers count, compare, log and Concat the record's String elements.
{ printf '%s\n' "$LEAF_SOURCE"; cat <<'PGY'
func NameCount(leaf: Leaf) -> Int {
    return ArrayLength(leaf.names);
}

func HasFirst(leaf: Leaf) -> Bool {
    return leaf.names[0] == "n1";
}

func Label(leaf: Leaf) -> String {
    Log(leaf.names[1]);
    return Concat(leaf.names[0], "!");
}

func Main() -> Int {
    let leaf: Leaf = MakeLeaf(1, 4);
    Log(NameCount(leaf));
    if HasFirst(leaf) { Log(1); }
    let label: String = Label(leaf);
    Log(label);
    Log(leaf.names[2]);
    return 0;
}
PGY
} >"$WORK_DIR/record_string_field_observed.pgy"

# A four-level tree read through three call layers, down to Leaf reads of
# its rows and the length of its names.
{ printf '%s\n%s\n' "$LEAF_SOURCE" "$TREE_SOURCE"; cat <<'PGY'
func LeafSum(leaf: Leaf) -> Int {
    var sum: Int = 0;
    var i: Int = 0;
    while i < ArrayLength(leaf.rows) {
        sum = sum + leaf.rows[i];
        i = i + 1;
    }
    return sum + ArrayLength(leaf.names);
}

func PairSum(pair: Pair) -> Int {
    return LeafSum(pair.left) + LeafSum(pair.right);
}

func BranchSum(branch: Branch) -> Int {
    return PairSum(branch.pair) + branch.extra[1];
}

func RootSum(root: Root) -> Int {
    return BranchSum(root.first) + BranchSum(root.second);
}

func Main() -> Int {
    let root: Root = MakeRoot(1, 4);
    Log(RootSum(root));
    Log(RootSum(root));
    Log(root.second.pair.right.rows[3]);
    if root.first.pair.left.names[2] != "n3" { return 1; }
    return 0;
}
PGY
} >"$WORK_DIR/record_string_tree_read.pgy"

# The tree is built on every pass and released on continue, break and the
# early return.
{ printf '%s\n%s\n' "$LEAF_SOURCE" "$TREE_SOURCE"; cat <<'PGY'
func Probe(root: Root) -> Int {
    return root.first.pair.left.rows[0] + root.second.pair.right.rows[1] + ArrayLength(root.second.pair.left.names);
}

func Run(rounds: Int, stop: Int) -> Int {
    var sum: Int = 0;
    var i: Int = 0;
    while i < rounds {
        let root: Root = MakeRoot(i, 3);
        i = i + 1;
        if i % 3 == 0 { continue; }
        if i == stop { return sum; }
        sum = sum + Probe(root);
        if sum > 100000 { break; }
    }
    return sum;
}

func Main() -> Int {
    Log(Run(0, 5));
    Log(Run(10, 99));
    Log(Run(200, 150));
    Log(Run(200, 999));
    return 0;
}
PGY
} >"$WORK_DIR/record_string_tree_loop.pgy"

# Falsifier: the callee returns an element of the record's String Array.
{ printf '%s\n' "$LEAF_SOURCE"; cat <<'PGY'
func FirstName(leaf: Leaf) -> String {
    return leaf.names[0];
}

func Remember(seed: Int) -> String {
    let leaf: Leaf = MakeLeaf(seed, 3);
    return FirstName(leaf);
}

func Main() -> Int {
    let first: String = Remember(5);
    Log(first);
    return 0;
}
PGY
} >"$WORK_DIR/record_string_name_returned.pgy"

# Falsifier: the callee stores an element in the record it returns.
{ printf '%s\n' "$LEAF_SOURCE"; cat <<'PGY'
struct Tag {
    name: String;
}

func TagOf(leaf: Leaf) -> Tag {
    return Tag(leaf.names[0]);
}

func Remember(seed: Int) -> Tag {
    let leaf: Leaf = MakeLeaf(seed, 3);
    return TagOf(leaf);
}

func Main() -> Int {
    let tag: Tag = Remember(5);
    Log(tag.name);
    return 0;
}
PGY
} >"$WORK_DIR/record_string_name_stored.pgy"

# Falsifier: the callee pushes an element into its caller's Array.
{ printf '%s\n' "$LEAF_SOURCE"; cat <<'PGY'
func Keep(leaf: Leaf, inout kept: Array<String>) -> Int {
    ArrayPush(kept, leaf.names[0]);
    return ArrayLength(kept);
}

func Collect(seed: Int, inout kept: Array<String>) -> Int {
    let leaf: Leaf = MakeLeaf(seed, 3);
    return Keep(leaf, kept);
}

func Main() -> Int {
    var kept: Array<String> = [];
    Log(Collect(5, kept));
    Log(kept[0]);
    return 0;
}
PGY
} >"$WORK_DIR/record_string_name_pushed.pgy"

# A Tagged record adds a String field to the Leaf's fields.
TAGGED_SOURCE='struct Tagged {
    rows: Array<Int>;
    names: Array<String>;
    tag: String;
}

func MakeTagged(seed: Int, size: Int) -> Tagged {
    var rows: Array<Int> = [];
    var names: Array<String> = [];
    var i: Int = 0;
    while i < size {
        ArrayPush(rows, seed + i);
        ArrayPushOwnedString(names, Concat("n", ToString(seed + i)));
        i = i + 1;
    }
    return Tagged(rows, names, Concat("t", ToString(seed)));
}
'

# Readers walk the record's fields with for loops, compare a walked String,
# read the String field directly and through a String local, and read a
# field bound to a local.
{ printf '%s\n' "$TAGGED_SOURCE"; cat <<'PGY'
func RowSum(item: Tagged) -> Int {
    var sum: Int = 0;
    for v in item.rows {
        sum = sum + v;
    }
    return sum;
}

func HasName(item: Tagged, wanted: String) -> Bool {
    for n in item.names {
        if n == wanted {
            return true;
        }
    }
    return false;
}

func TagScore(item: Tagged) -> Int {
    let t: String = item.tag;
    if t == "t3" {
        return 100;
    }
    return StringLength(t) + StringLength(item.tag);
}

func Edge(item: Tagged) -> Int {
    let rows: Array<Int> = item.rows;
    return rows[ArrayLength(rows) - 1];
}

func Main() -> Int {
    var sum: Int = 0;
    var i: Int = 0;
    while i < 50 {
        let item: Tagged = MakeTagged(i, 3);
        sum = sum + RowSum(item) + TagScore(item) + Edge(item);
        if HasName(item, "n7") {
            sum = sum + 1000;
        }
        i = i + 1;
    }
    Log(sum);
    let last: Tagged = MakeTagged(9, 2);
    Log(RowSum(last));
    Log(last.tag);
    return 0;
}
PGY
} >"$WORK_DIR/record_field_walk_read.pgy"

# Falsifiers: the callee returns a String its for loop walks, returns the
# String field directly or through a String local, stores a walked String in
# its result, or stores a field it bound to a local in its result.
{ printf '%s\n' "$TAGGED_SOURCE"; cat <<'PGY'
func FindName(item: Tagged, wanted: String) -> String {
    for n in item.names {
        if n == wanted {
            return n;
        }
    }
    return "none";
}

func Remember(seed: Int) -> String {
    let item: Tagged = MakeTagged(seed, 3);
    return FindName(item, "n6");
}

func Main() -> Int {
    let found: String = Remember(5);
    Log(found);
    return 0;
}
PGY
} >"$WORK_DIR/record_walk_name_returned.pgy"

{ printf '%s\n' "$TAGGED_SOURCE"; cat <<'PGY'
func TagOf(item: Tagged) -> String {
    return item.tag;
}

func Remember(seed: Int) -> String {
    let item: Tagged = MakeTagged(seed, 3);
    return TagOf(item);
}

func Main() -> Int {
    let tag: String = Remember(5);
    Log(tag);
    return 0;
}
PGY
} >"$WORK_DIR/record_tag_returned.pgy"

{ printf '%s\n' "$TAGGED_SOURCE"; cat <<'PGY'
func TagOf(item: Tagged) -> String {
    let t: String = item.tag;
    return t;
}

func Remember(seed: Int) -> String {
    let item: Tagged = MakeTagged(seed, 3);
    return TagOf(item);
}

func Main() -> Int {
    let tag: String = Remember(5);
    Log(tag);
    return 0;
}
PGY
} >"$WORK_DIR/record_tag_bound_returned.pgy"

{ printf '%s\n' "$TAGGED_SOURCE"; cat <<'PGY'
struct Label {
    text: String;
}

func LabelOf(item: Tagged) -> Label {
    for n in item.names {
        if n == "n6" {
            return Label(n);
        }
    }
    return Label(item.tag);
}

func Remember(seed: Int) -> Label {
    let item: Tagged = MakeTagged(seed, 3);
    return LabelOf(item);
}

func Main() -> Int {
    let label: Label = Remember(5);
    Log(label.text);
    return 0;
}
PGY
} >"$WORK_DIR/record_walk_name_stored.pgy"

{ printf '%s\n' "$TAGGED_SOURCE"; cat <<'PGY'
struct Box {
    rows: Array<Int>;
}

func BoxOf(item: Tagged) -> Box {
    let rows: Array<Int> = item.rows;
    return Box(rows);
}

func Remember(seed: Int) -> Box {
    let item: Tagged = MakeTagged(seed, 3);
    return BoxOf(item);
}

func Main() -> Int {
    let box: Box = Remember(5);
    Log(box.rows[1]);
    return 0;
}
PGY
} >"$WORK_DIR/record_rows_bound_stored.pgy"

leg_flags() {
    case "$1" in
        native-c) echo "--native-pipeline --backend=c" ;;
        native-llvm) echo "--native-pipeline --backend=llvm" ;;
        default-c) echo "--backend=c" ;;
        default-llvm) echo "--backend=llvm" ;;
        *) fail "unknown leg $1" ;;
    esac
}

# compile NAME LEG: builds WORK_DIR/NAME-LEG.exe, returns the compiler status.
# The direct-c leg is the general emitter's C backend: the self-host MIR of
# NAME projected with --mir-json-backend=c and built with the C compiler.
compile() {
    local name="$1" leg="$2" status=0
    if [[ "$leg" == direct-c ]]; then
        (cd "$ROOT_DIR" && "$DRIVER" --emit-mir-json-verified "$WORK_REL/$name.pgy" \
                -o "$WORK_REL/$name.mir.json" &&
            "$DRIVER" --mir-json-backend=c "$WORK_REL/$name.mir.json" \
                -o "$WORK_REL/$name-direct.c" &&
            ! grep -Fq 'CODEGEN ERROR' "$WORK_REL/$name-direct.c" &&
            "$CC" -std=c11 -D_POSIX_C_SOURCE=200809L -Isrc -Isrc/runtime -pthread \
                "$WORK_REL/$name-direct.c" -o "$WORK_REL/$name-$leg.exe" -lm) \
            >"$WORK_DIR/$name-$leg.compile.log" 2>&1 || status=$?
        return "$status"
    fi
    # shellcheck disable=SC2046
    (cd "$ROOT_DIR" && PGY_SELF_DRIVER_BIN="$DRIVER" \
        "$PGY" "$WORK_REL/$name.pgy" $(leg_flags "$leg") \
        -o "$WORK_REL/$name-$leg.exe") \
        >"$WORK_DIR/$name-$leg.compile.log" 2>&1 || status=$?
    return "$status"
}

# The leak each falsifier keeps under both ASan runs because its caller
# does not release the record. Every other program leaks nothing.
known_leak() {
    case "$1" in
        record_grown_by_callee) printf '%s' '48 byte(s) leaked in 2 allocation(s).' ;;
        record_stored_by_callee) printf '%s' '8 byte(s) leaked in 1 allocation(s).' ;;
        record_string_name_returned | record_string_name_stored | record_string_name_pushed) printf '%s' '57 byte(s) leaked in 5 allocation(s).' ;;
        record_walk_name_returned | record_tag_returned) printf '%s' '60 byte(s) leaked in 6 allocation(s).' ;;
        record_tag_bound_returned | record_walk_name_stored | record_rows_bound_stored) printf '%s' '60 byte(s) leaked in 6 allocation(s).' ;;
    esac
}

# expect_run NAME STDOUT: every leg prints STDOUT and exits 0, and the
# general emitter's C and LLVM print it under ASan with leak detection and
# leak exactly what known_leak lists.
expect_run() {
    local name="$1" expected_out="$2" leg status run leak listed
    printf '%s\n' "$expected_out" >"$WORK_DIR/$name.expected"
    for leg in "${LEGS[@]}"; do
        compile "$name" "$leg" ||
            { cat "$WORK_DIR/$name-$leg.compile.log" >&2; fail "$leg did not compile $name"; }
        status=0
        "$WORK_DIR/$name-$leg.exe" >"$WORK_DIR/$name-$leg.out" \
            2>"$WORK_DIR/$name-$leg.err" </dev/null || status=$?
        [[ "$status" == 0 ]] || fail "$leg $name exited $status"
        tr -d '\r' <"$WORK_DIR/$name-$leg.out" >"$WORK_DIR/$name-$leg.out.lf"
        cmp -s "$WORK_DIR/$name.expected" "$WORK_DIR/$name-$leg.out.lf" ||
            { diff -u "$WORK_DIR/$name.expected" "$WORK_DIR/$name-$leg.out.lf" >&2 || true
              fail "$leg $name printed other output"; }
    done
    (cd "$ROOT_DIR" && "$CC" -x c -std=c11 -O0 -g -fsanitize=address -fno-omit-frame-pointer \
        -D_POSIX_C_SOURCE=200809L -Isrc -Isrc/runtime -pthread "$WORK_REL/$name-direct.c" \
        -o "$WORK_REL/$name-asan.exe" -lm) >"$WORK_DIR/$name-asan.compile.log" 2>&1 ||
        { cat "$WORK_DIR/$name-asan.compile.log" >&2; fail "$name did not compile with ASan"; }
    (cd "$ROOT_DIR" && "$DRIVER" --mir-json-backend=llvm "$WORK_REL/$name.mir.json" -o "$WORK_REL/$name-direct.ll" &&
        ! grep -Fq 'CODEGEN ERROR' "$WORK_REL/$name-direct.ll") >"$WORK_DIR/$name-llvm.project.log" 2>&1 ||
        { cat "$WORK_DIR/$name-llvm.project.log" >&2; fail "$name: general LLVM projection refused"; }
    sed -E 's/^(define [^{]*\))([^{]*)\{[[:space:]]*$/\1\2 sanitize_address {/' \
        "$WORK_DIR/$name-direct.ll" >"$WORK_DIR/$name-llvm-asan.ll"
    "$CLANG" -g -O0 -fsanitize=address -x ir "$WORK_DIR/$name-llvm-asan.ll" -x none "$runtime_object" -pthread -lm \
        -o "$WORK_DIR/$name-llvm-asan.exe" >"$WORK_DIR/$name-llvm-asan.compile.log" 2>&1 ||
        { cat "$WORK_DIR/$name-llvm-asan.compile.log" >&2; fail "$name: general LLVM did not compile with ASan"; }
    for run in asan llvm-asan; do
        status=0
        ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 LSAN_OPTIONS=use_stacks=0:use_registers=0:exitcode=0 \
            "$WORK_DIR/$name-$run.exe" </dev/null \
            2>"$WORK_DIR/$name-$run.err" | tr -d '\r' >"$WORK_DIR/$name-$run.out" || status=$?
        [[ "$status" == 0 ]] && ! grep -q 'ERROR: AddressSanitizer' "$WORK_DIR/$name-$run.err" ||
            { cat "$WORK_DIR/$name-$run.err" >&2; fail "$name failed under $run"; }
        cmp -s "$WORK_DIR/$name.expected" "$WORK_DIR/$name-$run.out" || fail "$name printed other output under $run"
        leak="$(pgy_lsan_exact_summary "$WORK_DIR/$name-$run.err")" ||
            { cat "$WORK_DIR/$name-$run.err" >&2; fail "invalid sanitizer report"; }
        listed="$(known_leak "$name")"
        [[ "$leak" == "$listed" ]] || { cat "$WORK_DIR/$name-$run.err" >&2
            fail "$name: $run leak '$leak' differs from the listed '$listed'"; }
    done
}

expect_run record_read_call '1'
expect_run clone_forwarded_record $'4\n1'
expect_run clone_loop_exit $'15\n3\n2'
expect_run clone_pair $'16\n56\n6'
expect_run clone_returned $'3\n6\n2'
expect_run clone_record_result $'3\n1'
expect_run layered_clone_chain $'40\n2\n1'
expect_run record_grown_by_callee '3'
expect_run record_field_bound_reader $'6\n4'
expect_run record_stored_by_callee '5'
expect_run record_string_field_observed $'4\n1\nn2\nn1!\nn3'
expect_run record_string_tree_read $'10860\n10860\n1104'
expect_run record_string_tree_loop $'0\n7788\n100450\n100450'
expect_run record_string_name_returned 'n5'
expect_run record_string_name_stored 'n5'
expect_run record_string_name_pushed $'1\nn5'
expect_run record_field_walk_read $'8526\n19\nt9'
expect_run record_walk_name_returned 'n6'
expect_run record_tag_returned 't5'
expect_run record_tag_bound_returned 't5'
expect_run record_walk_name_stored 'n6'
expect_run record_rows_bound_stored '6'

echo "[$LABEL] PASS: 12 programs release on the general route with no leak; 10 falsifiers keep their record alive"
