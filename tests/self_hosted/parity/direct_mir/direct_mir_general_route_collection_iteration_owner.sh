#!/usr/bin/env bash
# The general direct-MIR route walks `for v in xs` over a runtime Array<Int>,
# Array<Bool>, Array<String> or Array<record> local or parameter as a cursor
# range: the
# header compares the cursor with the live `ArrayLength(xs)`, the first
# operation of the body binds `v = xs[cursor]` (ownership owners see it as
# `let v = xs[i]`), and the backedges advance the cursor. Before 2026-11-19 the
# route took no foreach at all: a parameter iterable died in the literal
# foreach admission and a local one ended the routine input with "an external
# collection plan".
# - A range's bound is the header row's Int expression, evaluated again on
#   every pass as on the native backends: `0..ArrayLength(xs)` with a push in
#   the body, and `0..n - 1`. The route used to admit only a literal or local
#   bound.
# - Each program runs on native C/LLVM, the default LLVM route and the
#   general emitter's C backend with the same stdout and exit status.
#   - The general emitter's LLVM leg links no runtime library, so it cannot
#     resolve the Array index bounds-panic export the default LLVM route links.
#   - The default C route claims the general emitter by its own rule
#     (collection ownership facts, or LocalRef wire facts with every routine
#     claimed); these programs fall to the MIR-to-AST round trip, which refused
#     the parameter iterables and printed garbage for `live_local_push` before
#     this change as after it. One claim rule for both backends is open work.
# - A forged MIR whose loop-init names another binding or iterable than its
#   header is refused with no artifact.
# - The route also takes a one-routine program: it claimed one only for a
#   control-flow or builtin shape, or a record or enum (`single-program-shape`),
#   and refused a `continue` inside a range over a literal.
# - A String binding borrows its element: aliasing it, pushing it into
#   another array and returning it run equal, and the general emitter's C
#   runs them under ASan with no freed-memory access.
# - A String walk whose body pops or sets an Array is refused at the typed
#   `collection_range` stage; either can release the borrowed element (the
#   native backends print freed memory for both). Here the walks release
#   after the binding's last read in the pass, which the front end admits: a
#   read after the release is refused before MIR, as native refuses it
#   (element_release_loan_refusal_owner.sh, since 2026-12-16).
# - A hoisted iterable (a call result, an array literal or a record field) is
#   the loop's own `let`, walked like any local. Its LocalRef row is
#   `iteration-synthetic:<loop>:0`, admitted only for an iteration whose type
#   fact says it is hoisted: a forged fact or an unknown loop is refused.
#   Before 2026-11-20 the route refused every hoisted iterable, and a
#   per-program-shape route took only a call result walked by Int arithmetic.
# - A binding read in an assignment target or a collection mutation's index
#   (`modes[source] = n`, `ArraySet(by_mode, mode, n)`) carries its LocalRef
#   in the row's `expr1_local_refs`. Before 2026-12-09 that lane had none: the
#   route refused such a walk once the routine needed LocalRefs, or read the
#   expr0 lane's ref at the same node index. A forged MIR that drops the row
#   or points it at another loop's binding is refused.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
pgy_prepend_windows_runtime_paths

LABEL="direct-mir-general-route-collection-iteration"
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
WORK_REL=".tmp/self_hosted/direct_mir_general_route_collection_iteration"
WORK_DIR="$ROOT_DIR/$WORK_REL"
CC="${PGY_SELFHOST_CC:-gcc}"
LEGS=(native-c native-llvm default-llvm direct-c)

fail() { echo "[$LABEL] $*" >&2; exit 1; }
pgy_require_runnable_binary_here "$LABEL" "$PGY" || exit 1
pgy_require_runnable_binary_here "$LABEL" "$DRIVER" || exit 1
command -v python3 >/dev/null || fail "python3 is unavailable"

rm -rf "$WORK_DIR"
mkdir -p "$WORK_DIR"

cat >"$WORK_DIR/parameter_break_continue.pgy" <<'PGY'
func Tally(xs: Array<Int>) -> Int {
    var total: Int = 0;
    for v in xs {
        if v == 3 { continue; }
        if v > 8 { break; }
        total = total + v;
    }
    return total;
}

func Main() -> Void {
    let xs: Array<Int> = [1, 2, 3, 4, 9, 5];
    Log(Tally(xs));
}
PGY

cat >"$WORK_DIR/nested_parameters.pgy" <<'PGY'
func Pairs(rows: Array<Int>, cols: Array<Int>) -> Int {
    var total: Int = 0;
    for r in rows {
        for c in cols {
            if r < c { total = total + r * c; }
        }
    }
    return total;
}

func Main() -> Void {
    let rows: Array<Int> = [1, 2, 3];
    let cols: Array<Int> = [2, 3];
    Log(Pairs(rows, cols));
}
PGY

# The cursor reads the live collection: elements pushed by the body are
# visited, as on the native backends.
cat >"$WORK_DIR/live_local_push.pgy" <<'PGY'
func Grow(seed: Int) -> Int {
    var xs: Array<Int> = [seed, seed + 1, seed + 2];
    var n: Int = 0;
    for v in xs {
        if n < 5 { ArrayPush(xs, v + 10); }
        n = n + 1;
        Log(v);
    }
    return n;
}

func Main() -> Void {
    Log(Grow(1));
}
PGY

cat >"$WORK_DIR/bool_elements.pgy" <<'PGY'
func CountTrue(flags: Array<Bool>) -> Int {
    var n: Int = 0;
    for f in flags {
        if f { n = n + 1; }
    }
    return n;
}

func Main() -> Void {
    let flags: Array<Bool> = [true, false, true, true];
    Log(CountTrue(flags));
}
PGY

# A range and a foreach in one routine publish LocalRef wire facts.
cat >"$WORK_DIR/range_beside_foreach.pgy" <<'PGY'
func Sum(xs: Array<Int>) -> Int {
    var total: Int = 0;
    for v in xs {
        total = total + v;
    }
    for i in 0..3 {
        total = total + i;
    }
    return total;
}

func Main() -> Void {
    let xs: Array<Int> = [1, 2, 3];
    Log(Sum(xs));
}
PGY

cat >"$WORK_DIR/range_length_bound.pgy" <<'PGY'
func Grow(seed: Int) -> Int {
    var xs: Array<Int> = [seed, seed + 1, seed + 2];
    var n: Int = 0;
    for i in 0..ArrayLength(xs) {
        if i < 3 { ArrayPush(xs, i); }
        n = n + xs[i];
    }
    return n;
}

func Main() -> Void {
    Log(Grow(1));
}
PGY

cat >"$WORK_DIR/range_expression_bound.pgy" <<'PGY'
func Sum(n: Int) -> Int {
    var total: Int = 0;
    for i in 0..n - 1 {
        total = total + i;
    }
    return total;
}

func Main() -> Void {
    Log(Sum(5));
    Log(Sum(1));
}
PGY

cat >"$WORK_DIR/one_routine_continue.pgy" <<'PGY'
func Main() -> Void {
    var total: Int = 0;
    for i in 0..10 {
        if i % 2 == 0 {
            continue;
        }
        total = total + i;
    }
    let names: Array<String> = ["a", "bb"];
    for name in names {
        total = total + StringLength(name);
    }
    Log(ToString(total));
}
PGY

cat >"$WORK_DIR/string_elements.pgy" <<'PGY'
func Width(names: Array<String>) -> Int {
    var total: Int = 0;
    var last: String = "";
    for name in names {
        total = total + StringLength(name);
        last = name;
    }
    Log(last);
    return total;
}

func Main() -> Void {
    let names: Array<String> = ["ab", "cde"];
    Log(Width(names));
    Log(names[0]);
}
PGY

cat >"$WORK_DIR/string_push_borrowed.pgy" <<'PGY'
func Copy(names: Array<String>) -> Int {
    var out: Array<String> = [];
    for name in names {
        ArrayPush(out, name);
    }
    for kept in out {
        Log(kept);
    }
    return ArrayLength(out);
}

func Main() -> Void {
    let names: Array<String> = ["x", "yy"];
    Log(Copy(names));
    Log(names[1]);
}
PGY

cat >"$WORK_DIR/string_return_borrowed.pgy" <<'PGY'
func Find(names: Array<String>, wanted: Int) -> String {
    for name in names {
        if StringLength(name) == wanted { return name; }
    }
    return "none";
}

func Main() -> Void {
    let names: Array<String> = ["a", "bcd", "ef"];
    Log(Find(names, 2));
    Log(Find(names, 9));
    Log(names[2]);
}
PGY

cat >"$WORK_DIR/string_concat_local.pgy" <<'PGY'
func Join(seed: String) -> String {
    let names: Array<String> = ["a", "bb", "ccc"];
    var acc: String = seed;
    for name in names {
        acc = Concat(acc, name);
    }
    return acc;
}

func Main() -> Void {
    Log(Join(">"));
}
PGY

cat >"$WORK_DIR/string_pop_while_bound.pgy" <<'PGY'
func Drain(seed: Int) -> Int {
    var names: Array<String> = [];
    ArrayPush(names, ToString(seed));
    ArrayPush(names, ToString(seed + 1));
    ArrayPush(names, ToString(seed + 2));
    var n: Int = 0;
    for name in names {
        Log(name);
        ArrayPop(names);
        n = n + 1;
    }
    return n;
}

func Main() -> Void {
    Log(Drain(1));
}
PGY

cat >"$WORK_DIR/string_set_while_bound.pgy" <<'PGY'
func Swap(seed: Int) -> Int {
    var names: Array<String> = [];
    ArrayPush(names, ToString(seed));
    ArrayPush(names, ToString(seed + 1));
    var n: Int = 0;
    for name in names {
        Log(name);
        ArraySet(names, 0, ToString(99));
        n = n + 1;
    }
    return n;
}

func Main() -> Void {
    Log(Swap(5));
}
PGY

cat >"$WORK_DIR/hoisted_calls.pgy" <<'PGY'
func MakeValues() -> Array<Int> {
    return [1, 2, 3];
}

func Main() -> Void {
    var total: Int = 0;
    for outer in MakeValues() {
        for inner in MakeValues() {
            total = total + inner;
        }
        total = total + outer;
    }
    for tail in MakeValues() {
        total = total + tail;
    }
    Log(total);
}
PGY

cat >"$WORK_DIR/hoisted_literal_and_field.pgy" <<'PGY'
struct Bag {
    let items: Array<Int>;
}

func Main() -> Void {
    var total: Int = 0;
    for x in [4, 5, 6] {
        total = total + x;
    }
    let bag: Bag = Bag([10, 20]);
    for y in bag.items {
        total = total + y;
    }
    Log(total);
}
PGY

cat >"$WORK_DIR/record_elements.pgy" <<'PGY'
struct Rule {
    let name: String;
    let weights: Array<Int>;
    let enabled: Bool;
}

func Pick(rules: Array<Rule>, wanted: String) -> Int {
    for rule in rules {
        if rule.enabled && rule.name == wanted {
            var total: Int = 0;
            for w in rule.weights {
                total = total + w;
            }
            return total;
        }
    }
    return -1;
}

func Main() -> Void {
    var rules: Array<Rule> = [];
    ArrayPush(rules, Rule("a" + ToString(1), [1, 2], true));
    ArrayPush(rules, Rule("b" + ToString(2), [3, 4, 5], true));
    ArrayPush(rules, Rule("c" + ToString(3), [6], false));
    Log(Pick(rules, "b2"));
    Log(Pick(rules, "c3"));
    var count: Int = 0;
    for rule in rules {
        let rule_name: String = rule.name;
        Log(rule_name);
        count = count + ArrayLength(rule.weights);
    }
    Log(count);
}
PGY

cat >"$WORK_DIR/record_sets_int_array.pgy" <<'PGY'
struct Rule {
    let name: String;
    let mode: Int;
}

func Main() -> Void {
    var rules: Array<Rule> = [];
    ArrayPush(rules, Rule("a" + ToString(1), 2));
    ArrayPush(rules, Rule("b" + ToString(2), 0));
    ArrayPush(rules, Rule("c" + ToString(3), 2));
    var by_mode: Array<Int> = [-1, -1, -1];
    var names: Array<String> = [];
    for rule in rules {
        if by_mode[rule.mode] < 0 {
            ArraySet(by_mode, rule.mode, ArrayLength(names));
        }
        ArrayPush(names, rule.name);
    }
    Log(by_mode[0]);
    Log(by_mode[2]);
    Log(names[2]);
}
PGY

cat >"$WORK_DIR/record_set_while_bound.pgy" <<'PGY'
struct Rule {
    let name: String;
    let weight: Int;
}

func Main() -> Void {
    var rules: Array<Rule> = [];
    ArrayPush(rules, Rule("a" + ToString(1), 3));
    ArrayPush(rules, Rule("b" + ToString(2), 5));
    var total: Int = 0;
    for rule in rules {
        ArraySet(rules, 0, Rule("z" + ToString(9), 1));
        Log(rule.name);
        total = total + rule.weight;
    }
    Log(total);
}
PGY

cat >"$WORK_DIR/outer_name_reused_by_range.pgy" <<'PGY'
func Main() -> Void {
    var total: Int = 0;
    var i: Int = 0;
    while i < 3 {
        let v: Int = i * 10;
        if v > 0 && v < 25 {
            total = total + v;
        }
        i = i + 1;
    }
    let xs: Array<Int> = [1, 2, 3];
    for v in xs {
        total = total + v;
    }
    Log(total);
}
PGY

cat >"$WORK_DIR/binding_indexes_target.pgy" <<'PGY'
func Main() -> Void {
    var modes: Array<Int> = [5, 5, 5];
    let firsts: Array<Int> = [1, -1];
    let moved: Array<Int> = [2, 0];
    var negatives: Int = 0;
    for first in firsts {
        if first < 0 { negatives = negatives + 1; }
    }
    for source in moved {
        modes[source] = negatives;
    }
    Log(modes[0] + modes[1] + modes[2]);
}
PGY

cat >"$WORK_DIR/binding_indexes_set.pgy" <<'PGY'
func Main() -> Void {
    let modes: Array<Int> = [2, 0, 2];
    var by_mode: Array<Int> = [-1, -1, -1];
    var n: Int = 0;
    for mode in modes {
        if by_mode[mode] < 0 {
            ArraySet(by_mode, mode, n);
        }
        n = n + 1;
    }
    let again: Array<Int> = [1];
    for slot in again {
        ArraySet(by_mode, slot, n + slot);
    }
    Log(by_mode[0]);
    Log(by_mode[1]);
    Log(by_mode[2]);
}
PGY

leg_flags() {
    case "$1" in
        native-c) echo "--native-pipeline --backend=c" ;;
        native-llvm) echo "--native-pipeline --backend=llvm" ;;
        default-llvm) echo "--backend=llvm" ;;
        *) fail "unknown leg $1" ;;
    esac
}

# compile NAME LEG: builds WORK_DIR/NAME-LEG.exe, returns the compiler status.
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

# expect_run NAME STDOUT: every leg prints STDOUT and exits 0.
expect_run() {
    local name="$1" expected_out="$2" leg status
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
}

expect_run parameter_break_continue '7'
expect_run nested_parameters '11'
expect_run live_local_push $'1\n2\n3\n11\n12\n13\n21\n22\n8'
expect_run bool_elements '3'
expect_run range_beside_foreach '9'
expect_run range_length_bound '9'
expect_run range_expression_bound $'6\n0'
expect_run string_elements $'cde\n5\nab'
expect_run string_push_borrowed $'x\nyy\n2\nyy'
expect_run string_return_borrowed $'ef\nnone\nef'
expect_run string_concat_local '>abbccc'
expect_run one_routine_continue '28'
expect_run hoisted_calls '30'
expect_run hoisted_literal_and_field '45'
# A `let v` read twice in one condition before `for v` reuses the name: the
# MIR lists one use for both leaves. The route refused it until 2026-12-09.
expect_run outer_name_reused_by_range '36'
# An Array<record> walk binds a shallow view of each element, as `let rule =
# rules[i]` does; the route refused every record element until 2026-12-09.
expect_run record_elements $'12\n-1\na1\nb2\nc3\n6'
# A set on an Array<Int> frees nothing the element owns, so it does not
# refuse the walk; a set on an Array that can hold the element does.
expect_run record_sets_int_array $'1\n0\nc3'
expect_run binding_indexes_target '7'
expect_run binding_indexes_set $'1\n4\n0'

# expect_asan NAME: the general emitter's C of NAME, built with ASan, prints
# the expected output with no freed-memory access. The general emitter does
# not retire every temporary yet, so leak detection stays off.
expect_asan() {
    local name="$1" status=0
    (cd "$ROOT_DIR" && "$CC" -x c -std=c11 -O0 -g -fsanitize=address -fno-omit-frame-pointer \
        -D_POSIX_C_SOURCE=200809L -Isrc -Isrc/runtime -pthread "$WORK_REL/$name-direct.c" \
        -o "$WORK_REL/$name-asan.exe" -lm) >"$WORK_DIR/$name-asan.compile.log" 2>&1 ||
        { cat "$WORK_DIR/$name-asan.compile.log" >&2; fail "$name did not compile with ASan"; }
    ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 "$WORK_DIR/$name-asan.exe" </dev/null \
        2>"$WORK_DIR/$name-asan.err" | tr -d '\r' >"$WORK_DIR/$name-asan.out" || status=$?
    [[ "$status" == 0 ]] || { cat "$WORK_DIR/$name-asan.err" >&2; fail "$name failed under ASan"; }
    cmp -s "$WORK_DIR/$name.expected" "$WORK_DIR/$name-asan.out" || fail "$name printed other output under ASan"
}
for name in string_elements string_push_borrowed string_return_borrowed string_concat_local \
    record_elements record_sets_int_array; do
    expect_asan "$name"
done

# forge NAME FIELD VALUE OUT: rewrites FIELD of the first Tally loop-init row.
forge() {
    python3 - "$WORK_DIR/$1.mir.json" "$2" "$3" "$WORK_DIR/$4" <<'PY'
import json, sys
source, field, value, out = sys.argv[1:5]
mir = json.load(open(source))
routine = next(r for r in mir["routines"] if r["name"] == "Tally")
row = next(i for b in routine["blocks"] for i in b["instructions"]
           if i["kind"] == "loop-init" and i.get("source_type") == "AST_FOR_LOOP")
row[field] = value
json.dump(mir, open(out, "w"))
PY
}

# expect_refused MIR BACKEND MESSAGE: the driver exits nonzero with MESSAGE
# and writes no artifact.
expect_refused() {
    local mir="$1" backend="$2" message="$3" status=0
    rm -f "$WORK_DIR/refused.out"
    (cd "$ROOT_DIR" && "$DRIVER" --mir-json-backend="$backend" "$WORK_REL/$mir" \
        -o "$WORK_REL/refused.out") >"$WORK_DIR/$mir.$backend.log" 2>&1 || status=$?
    [[ "$status" != 0 ]] || fail "$mir on $backend was admitted"
    [[ ! -s "$WORK_DIR/refused.out" ]] || fail "$mir on $backend wrote an artifact"
    grep -Fq "$message" "$WORK_DIR/$mir.$backend.log" ||
        { cat "$WORK_DIR/$mir.$backend.log" >&2; fail "$mir on $backend: expected '$message'"; }
}

forge parameter_break_continue arg0 w forged_binding.mir.json
forge parameter_break_continue expr1 ys forged_iterable.mir.json
for backend in c llvm; do
    expect_refused forged_binding.mir.json "$backend" "range instruction/CFG join is invalid"
    expect_refused forged_iterable.mir.json "$backend" "collection iteration rows disagree"
done

# forge_hoist OUT MODE: in hoisted_calls, either the first iteration type fact
# stops saying it is hoisted, or the first hoisted `let` names a loop the
# routine does not have.
forge_hoist() {
    python3 - "$WORK_DIR/hoisted_calls.mir.json" "$WORK_DIR/$1" "$2" <<'PY'
import json, sys
source, out, mode = sys.argv[1:4]
mir = json.load(open(source))
routine = next(r for r in mir["routines"] if r["name"] == "Main")
if mode == "fact":
    routine["iteration_type_facts"][0]["collection_hoisted"] = False
else:
    row = next(i for b in routine["blocks"] for i in b["instructions"]
               if str(i.get("local_ref", "")).startswith("iteration-synthetic:"))
    row["local_ref"] = "iteration-synthetic:999999:0"
json.dump(mir, open(out, "w"))
PY
}
forge_hoist forged_hoist_fact.mir.json fact
forge_hoist forged_hoist_loop.mir.json loop
for backend in c llvm; do
    expect_refused forged_hoist_fact.mir.json "$backend" "LocalRef declaration role or owner is invalid"
    expect_refused forged_hoist_loop.mir.json "$backend" "LocalRef declaration role or owner is invalid"
done

# forge_reuse OUT MODE: in outer_name_reused_by_range, either the condition
# that reads the outer `v` loses its use of `v` (its leaves resolve to
# nothing), or the `i = i + 1` row gains one (a use with no leaf).
forge_reuse() {
    python3 - "$WORK_DIR/outer_name_reused_by_range.mir.json" "$WORK_DIR/$1" "$2" <<'PY'
import json, sys
source, out, mode = sys.argv[1:4]
mir = json.load(open(source))
routine = next(r for r in mir["routines"] if r["name"] == "Main")
rows = [i for b in routine["blocks"] for i in b["instructions"]]
def outer(name):
    return name == "v" or name.startswith("v.")
reader = next(i for i in rows if i["kind"] == "branch" and any(outer(u) for u in i.get("uses", [])))
if mode == "drop":
    reader["uses"] = [u for u in reader["uses"] if not outer(u)]
else:
    step = next(i for i in rows if (i.get("result") or "").startswith("i.") and i["kind"] != "phi"
                and i.get("uses"))
    step["uses"] = step["uses"] + [next(u for u in reader["uses"] if outer(u))]
json.dump(mir, open(out, "w"))
PY
}
forge_reuse forged_reuse_drop.mir.json drop
forge_reuse forged_reuse_extra.mir.json extra
for backend in c llvm; do
    expect_refused forged_reuse_drop.mir.json "$backend" "range LocalRef binding is invalid"
    expect_refused forged_reuse_extra.mir.json "$backend" "range LocalRef binding is invalid"
done

# forge_target OUT MODE: in binding_indexes_target, the `modes[source]` row
# either loses its expr1 LocalRef or names the `first` loop's binding.
forge_target() {
    python3 - "$WORK_DIR/binding_indexes_target.mir.json" "$WORK_DIR/$1" "$2" <<'PY'
import json, sys
source, out, mode = sys.argv[1:4]
mir = json.load(open(source))
routine = next(r for r in mir["routines"] if r["name"] == "Main")
rows = [i for b in routine["blocks"] for i in b["instructions"]]
target = next(i for i in rows if i.get("expr1_local_refs"))
own = target["expr1_local_refs"][0]["ref"]
if mode == "drop":
    del target["expr1_local_refs"]
else:
    other = next(e["ref"] for i in rows for e in i.get("expr0_local_refs", [])
                 if e["ref"].startswith("iteration:") and e["ref"] != own)
    target["expr1_local_refs"][0]["ref"] = other
json.dump(mir, open(out, "w"))
PY
}
forge_target forged_target_drop.mir.json drop
forge_target forged_target_other.mir.json other
for backend in c llvm; do
    expect_refused forged_target_drop.mir.json "$backend" "range LocalRef binding is invalid"
    expect_refused forged_target_other.mir.json "$backend" "range LocalRef binding is invalid"
done

# The self-host driver prints a route refusal as a CODEGEN ERROR artifact. A
# record element's String and Array fields are the element's, so a set in
# the body is refused as for a String walk.
for name in string_pop_while_bound string_set_while_bound record_set_while_bound; do
    (cd "$ROOT_DIR" && "$DRIVER" --emit-mir-json-verified "$WORK_REL/$name.pgy" \
        -o "$WORK_REL/$name.mir.json") >"$WORK_DIR/$name.mir.log" 2>&1 ||
        fail "$name did not lower to MIR"
    for backend in c llvm; do
        status=0
        rm -f "$WORK_DIR/$name.$backend.out"
        (cd "$ROOT_DIR" && "$DRIVER" --mir-json-backend="$backend" "$WORK_REL/$name.mir.json" \
            -o "$WORK_REL/$name.$backend.out") >"$WORK_DIR/$name.$backend.log" 2>&1 ||
            status=$?
        cat "$WORK_DIR/$name.$backend.log" "$WORK_DIR/$name.$backend.out" \
            >"$WORK_DIR/$name.$backend.all" 2>/dev/null || true
        grep -Fq 'CODEGEN ERROR' "$WORK_DIR/$name.$backend.all" &&
            grep -Fq 'collection_range' "$WORK_DIR/$name.$backend.all" ||
            { cat "$WORK_DIR/$name.$backend.all" >&2
              fail "$name on $backend was not refused at collection_range (status $status)"; }
    done
done

echo "[$LABEL] 19 programs equal on four legs, 4 String walks and 2 record walks under ASan; 8 forged MIR and 3 releasing walks refused: PASS"
