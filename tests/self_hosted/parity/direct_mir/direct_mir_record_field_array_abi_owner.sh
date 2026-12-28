#!/usr/bin/env bash
# A record's Array<Int>, Array<Bool> or Array<String> field gets its Array
# ABI from the canonical Array row when no routine parameter or result
# carries one; the direct C and LLVM projections then run the program as
# native does. A malformed captured Array<Int> or Array<String> row stays
# refused next to such a field. Indexed writes through a value-result Bool
# array follow the current SSA definition, including loop-header phis. A
# moved String Array may reach the result at several returns through calls
# that return their argument whole.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
source "$ROOT_DIR/tests/self_hosted/parity/emitted_c_runtime_header_owner.sh"
source "$ROOT_DIR/tests/self_hosted/parity/linked_runtime_compile_profile_owner.sh"
pgy_selfhost_select_linked_runtime_compile_profile
pgy_prepend_windows_runtime_paths

LABEL="self-host-direct-mir-record-field-array-abi"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
CC="${PGY_SELFHOST_CC:-gcc}"
CLANG="${PGY_SELFHOST_CLANG:-clang}"
PYTHON_BIN="${PYTHON_BIN:-$(command -v python3 || command -v python || true)}"
WORK_REL=".tmp/self_hosted/direct_mir_record_field_array_abi"
WORK_DIR="$ROOT_DIR/$WORK_REL"
MUTATIONS="$ROOT_DIR/tests/self_hosted/parity/direct_mir/direct_mir_multi_routine_mutations.py"

fail() { echo "[$LABEL] $*" >&2; exit 1; }
pgy_require_runnable_binary_here "$LABEL" "$DRIVER" || exit 1
pgy_require_runnable_binary_here "$LABEL" "$PGY" || exit 1
command -v "$CC" >/dev/null 2>&1 || fail "missing C compiler: $CC"
command -v "$CLANG" >/dev/null 2>&1 || fail "missing LLVM compiler: $CLANG"
[[ -n "$PYTHON_BIN" ]] || fail "python is required"
[[ -f "$MUTATIONS" ]] || fail "missing owner: ${MUTATIONS#"$ROOT_DIR/"}"

mkdir -p "$WORK_DIR"
rm -rf "${WORK_DIR:?}"/*
runtime_object="$WORK_DIR/pgy-runtime-lib.o"
"$CLANG" "${PGY_SELFHOST_RUNTIME_C_COMPILE_FLAGS[@]}" \
    -I"$ROOT_DIR/src" -I"$ROOT_DIR/src/runtime" \
    -c "$ROOT_DIR/src/runtime/pgy_runtime_lib.c" -o "$runtime_object" \
    >"$WORK_DIR/runtime.out" 2>"$WORK_DIR/runtime.err" || {
        cat "$WORK_DIR/runtime.err" >&2; fail "LLVM runtime object did not compile"; }

produce_mir() {
    local name="$1" source="${2:-tests/self_hosted/fixtures/$1.pgy}"
    (cd "$ROOT_DIR" && "$DRIVER" --emit-mir-json-verified \
        "$source" -o "$WORK_REL/$name.mir.json") \
        >"$WORK_DIR/$name.producer.out" 2>"$WORK_DIR/$name.producer.err" || {
            cat "$WORK_DIR/$name.producer.out" "$WORK_DIR/$name.producer.err" >&2
            fail "$name: MIR production failed"; }
}

# Native's output is the expected output.
native_run() {
    local name="$1" source="${2:-tests/self_hosted/fixtures/$1.pgy}"
    (cd "$ROOT_DIR" && "$PGY" "$source" --native-pipeline \
        --backend=c -o "$WORK_REL/$name.native.exe") >"$WORK_DIR/$name.native.out" 2>&1 ||
        { cat "$WORK_DIR/$name.native.out" >&2; fail "$name: native compile failed"; }
    "$WORK_DIR/$name.native.exe" | tr -d '\r' >"$WORK_DIR/$name.expected"
    [[ -s "$WORK_DIR/$name.expected" ]] || fail "$name: native printed nothing"
}

project_and_run() {
    local name="$1" backend="$2" artifact_rel="$WORK_REL/$1.$2" bin="$WORK_DIR/$1-$2.exe"
    local detect_leaks="${3:-0}" listed="${4:-}" leak lsan=use_stacks=0:use_registers=0
    [[ -z "$listed" ]] || lsan="$lsan:exitcode=0"
    (cd "$ROOT_DIR" && "$DRIVER" "--mir-json-backend=$backend" \
        "$WORK_REL/$name.mir.json" -o "$artifact_rel") >"$WORK_DIR/$name.$backend.out" \
        2>"$WORK_DIR/$name.$backend.err" || {
            cat "$WORK_DIR/$name.$backend.out" "$WORK_DIR/$name.$backend.err" >&2
            fail "$name: $backend projection refused"; }
    if [[ "$backend" == c ]]; then
        local command=("$CC" -x c -std=c11 -fsanitize=address,undefined -fno-omit-frame-pointer "$ROOT_DIR/$artifact_rel")
        if pgy_selfhost_emitted_c_uses_runtime_headers "$ROOT_DIR/$artifact_rel"; then
            command+=("-I$ROOT_DIR/src" "-I$ROOT_DIR/src/runtime" -pthread)
        fi
        "${command[@]}" -lm -o "$bin" 2>"$WORK_DIR/$name.c.compile.err" ||
            { cat "$WORK_DIR/$name.c.compile.err" >&2; fail "$name: C artifact did not compile"; }
    else
        local ir="$ROOT_DIR/$artifact_rel" sanitizer=()
        if [[ "$detect_leaks" == 1 ]]; then
            ir="$WORK_DIR/$name.asan.ll"
            sed -E 's/^(define [^{]*\))([^{]*)\{[[:space:]]*$/\1\2 sanitize_address {/' \
                "$ROOT_DIR/$artifact_rel" > "$ir"
            sanitizer=(-fsanitize=address)
        fi
        "$CLANG" "${sanitizer[@]}" -x ir "$ir" -x none "$runtime_object" -pthread -lm \
            -o "$bin" 2>"$WORK_DIR/$name.llvm.compile.err" ||
            { cat "$WORK_DIR/$name.llvm.compile.err" >&2; fail "$name: LLVM artifact did not compile"; }
    fi
    # Require leak-free execution when a complete exit recipe is available.
    ASAN_OPTIONS=detect_leaks=$detect_leaks:halt_on_error=1 \
        LSAN_OPTIONS="$lsan" "$bin" 2>"$WORK_DIR/$name.$backend.run.err" |
        tr -d '\r' >"$WORK_DIR/$name.$backend.run" ||
        { cat "$WORK_DIR/$name.$backend.run.err" >&2; fail "$name: $backend run failed"; }
    cmp -s "$WORK_DIR/$name.expected" "$WORK_DIR/$name.$backend.run" || {
        diff "$WORK_DIR/$name.expected" "$WORK_DIR/$name.$backend.run" >&2 || true
        fail "$name: $backend output differs from native"; }
    leak="$(sed -n -E 's/^SUMMARY: AddressSanitizer: ([0-9]+ byte.*)$/\1/p' "$WORK_DIR/$name.$backend.run.err")"
    [[ "$leak" == "$listed" ]] || fail "$name: $backend leak '$leak' differs from the listed '$listed'"
}

for name in direct_mir_record_field_array_int direct_mir_record_field_array_bool \
        direct_mir_record_field_array_string direct_mir_record_field_array_int_with_parameter \
        direct_mir_record_field_array_string_with_local direct_mir_nested_record_array_mutation \
        direct_mir_inout_array_bool_indexed_assignment; do
    produce_mir "$name"
    native_run "$name"
    for backend in c llvm; do project_and_run "$name" "$backend"; done
done

# A set needs an element recipe even in a program with no indexed reads.
# The next two examples have the same record shape. A caller owns the
# borrowed inputs, and a returned field has to survive its owner's exit.
# Both loans must end before the corresponding owner is released.
name=local_record_fresh
cat > "$WORK_DIR/$name.pgy" <<'PGY'
struct Item {
    let name: String;
    let values: Array<Int>;
    let live: Bool;
}

func Build(index: Int) -> Int {
    var items: Array<Item> = [];
    ArrayPush(items, Item("first" + ToString(index), [index], true));
    ArraySet(items, index, Item("new" + ToString(index), [2, 3], false));
    if index == 0 { return ArrayLength(items); }
    return 0;
}

func Main() -> Int {
    Log(Build(0));
    return 0;
}
PGY
produce_mir "$name" "$WORK_REL/$name.pgy"
native_run "$name" "$WORK_REL/$name.pgy"
for backend in c llvm; do
    project_and_run "$name" "$backend" 1
done

name=local_record_borrowed
cat > "$WORK_DIR/$name.pgy" <<'PGY'
struct Item {
    let name: String;
    let values: Array<Int>;
    let live: Bool;
}

func Observe(name: String, values: Array<Int>) -> Int {
    var items: Array<Item> = [];
    ArrayPush(items, Item("new" + ToString(1), [2, 3], true));
    ArrayPush(items, Item(name, values, false));
    ArraySet(items, 1, Item("last" + ToString(2), [4, 5], true));
    Log(name);
    return values[0];
}

func Main() -> Int {
    let name: String = "saved" + ToString(42);
    let values: Array<Int> = [11, 12];
    Log(Observe(name, values));
    Log(name);
    return 0;
}
PGY
produce_mir "$name" "$WORK_REL/$name.pgy"
native_run "$name" "$WORK_REL/$name.pgy"
for backend in c llvm; do
    project_and_run "$name" "$backend" 1
done

name=local_record_returned
cat > "$WORK_DIR/$name.pgy" <<'PGY'
struct Item {
    let name: String;
    let values: Array<Int>;
    let live: Bool;
}

func Select(items: Array<Item>) -> String {
    for item in items {
        if item.live { return item.name; }
    }
    return "";
}

func KeepName(value: Int) -> String {
    var items: Array<Item> = [];
    ArrayPush(items, Item("first" + ToString(value), [value], true));
    ArraySet(items, 0, Item("kept" + ToString(value), [4, 5], true));
    return Select(items);
}

func Main() -> Int {
    Log(KeepName(17));
    return 0;
}
PGY
produce_mir "$name" "$WORK_REL/$name.pgy"
native_run "$name" "$WORK_REL/$name.pgy"
for backend in c llvm; do
    project_and_run "$name" "$backend" 1
done

# The old slot can be owned or borrowed independently of the new value.
# Interleave both kinds of write, then observe the original arguments.
sed '/^    ArraySet(items, 1,/a\
    ArraySet(items, 0, Item(name, values, true));\
    ArraySet(items, 1, Item("keep" + ToString(8), [6, 7], true));\
    ArraySet(items, 0, Item("end" + ToString(9), [8, 9], true));
' "$WORK_DIR/local_record_borrowed.pgy" > "$WORK_DIR/local_record_interleaved.pgy"

# Both the projected field and the fallback must survive a later write.
sed -e 's/\[4, 5\], true/[4, 5], value == 17/' \
    -e 's/return "";/return "absent";/' \
    -e '/^    Log(KeepName(17));/a\
    Log(KeepName(0));
' -e '/^    return Select(items);/c\
    let answer: String = Select(items);\
    ArraySet(items, 0, Item("later" + ToString(value), [8, 9], false));\
    return answer;
' "$WORK_DIR/local_record_returned.pgy" > "$WORK_DIR/local_record_retained.pgy"

# A borrowed slot survives when another slot is replaced or its own
# store is skipped. Exercise both outcomes with the same callee body.
sed 's/ArraySet(items, 1,/ArraySet(items, 0,/' "$WORK_DIR/local_record_borrowed.pgy" \
    > "$WORK_DIR/local_record_other_slot.pgy"
sed '/^    ArraySet(items, 1,/s/^    \(.*\)$/    if values[0] == 3 { \1 }/' \
    "$WORK_DIR/local_record_borrowed.pgy" > "$WORK_DIR/local_record_skipped.pgy"
sed 's/\[11, 12\]/[3, 12]/' "$WORK_DIR/local_record_skipped.pgy" > "$WORK_DIR/local_record_taken.pgy"

# Keep reading the old field after the store, and both names of the
# donor after a whole-binding assignment. Each allocation has one owner.
cat > "$WORK_DIR/local_array_holder.pgy" <<'PGY'
struct Pack {
    rows: Array<Int>;
}
func Main() -> Int {
    var pack: Pack = Pack([4, 5]);
    let held: Array<Int> = pack.rows;
    pack.rows = [8, 9];
    Log(held[0]);
    Log(pack.rows[0]);
    return 0;
}
PGY
cat > "$WORK_DIR/local_array_donor.pgy" <<'PGY'
func Main() -> Int {
    var rows: Array<Int> = [4, 5];
    let next: Array<Int> = [6, 7];
    rows = next;
    Log(next[0]);
    Log(rows[0]);
    return 0;
}
PGY
for name in local_record_interleaved local_record_retained local_record_other_slot \
        local_record_skipped local_record_taken local_array_holder local_array_donor; do
    produce_mir "$name" "$WORK_REL/$name.pgy"
    native_run "$name" "$WORK_REL/$name.pgy"
    for backend in c llvm; do project_and_run "$name" "$backend" 1; done
done

# A source request must reach the same artifact that passed the leak
# check. A legacy reconstruction can have identical output and still leak.
for name in local_record_other_slot local_record_skipped local_record_taken local_array_holder local_array_donor; do
    (cd "$ROOT_DIR" && "$DRIVER" --emit-c-artifact-verified "$WORK_REL/$name.pgy" "$WORK_REL/$name.source.c")
    (cd "$ROOT_DIR" && "$DRIVER" --emit-source-llvm-ir-verified "$WORK_REL/$name.pgy" -o "$WORK_REL/$name.source.llvm")
    for backend in c llvm; do
        cmp "$WORK_DIR/$name.$backend" "$WORK_DIR/$name.source.$backend" ||
            fail "$name: $backend source projection lost its verified lifetime plan"
    done
done

name=direct_mir_owned_record_array_clone
produce_mir "$name"
native_run "$name"
for backend in c llvm; do project_and_run "$name" "$backend" 1; done

# A write to the projected holder needs one inferred copy. Its read-only
# twin shares the element. The explicit outer Clone is not an inferred copy.
fixture="$ROOT_DIR/tests/self_hosted/fixtures/$name.pgy"
sed '/ArraySet(first, 1, 56);/d' "$fixture" > "$WORK_DIR/$name.read.pgy"
produce_mir "$name.read" "$WORK_REL/$name.read.pgy"
"$PYTHON_BIN" - "$WORK_DIR/$name.mir.json" "$WORK_DIR/$name.read.mir.json" <<'PY'
import json, sys
for path, expected in zip(sys.argv[1:], (1, 0)):
    with open(path, encoding="utf-8") as source:
        main, = (r for r in json.load(source)["routines"] if r["name"] == "Main")
    handoff = main["call_handoff"]
    if handoff["complete"] is not True or handoff["clone_count"] != expected or len(handoff["clones"]) != expected:
        raise SystemExit(f"{path} expected {expected} independent copies in the call handoff")
PY

# Copying an indexed holder for an element write must not grant permission
# to grow it through a shallow aggregate copy while a loan remains live.
loan=tests/cases/function_param_flow_summary/by_value_lend_then_shallow_clone_grown_invalid.pgy
sed '/var grown: Array<Int> =/a\    ArraySet(grown, 1, 9);' "$ROOT_DIR/$loan" > "$WORK_DIR/write_before_growth.pgy"
for source in "$loan" "$WORK_REL/write_before_growth.pgy"; do
    output="$WORK_REL/${source##*/}.mir.json"
    diagnostic="$ROOT_DIR/$output.log"
    status=0
    (cd "$ROOT_DIR" && "$DRIVER" --emit-mir-json-verified "$source" -o "$output") \
        >"$diagnostic" 2>&1 || status=$?
    [[ $status == 1 && ! -e "$ROOT_DIR/$output" ]] || fail "$source: expected refusal before MIR publication"
    "$PYTHON_BIN" - "$ROOT_DIR/tests/backend" "$diagnostic" "$ROOT_DIR/$source" <<'PY'
from pathlib import Path
import sys
sys.path.insert(0, sys.argv[1])
from semantic_borrow_diagnostic import matches_borrow_error

lines = Path(sys.argv[2]).read_text().splitlines()
source = Path(sys.argv[3])
first_push = next(i for i, line in enumerate(source.read_text().splitlines(), 1) if line.strip().startswith("ArrayPush("))
if (not matches_borrow_error(lines, source.name, [
            "- boundary: unproved_exclusive_member_mutation", "- type: Array<Int>", "- receiver: grown"]) or
        not lines[7].startswith(f"Span: {source.name}:{first_push}:")):
    raise SystemExit(f"{source.name}: expected a borrow refusal at the first growth, got {lines}")
PY
done

# An extra reference-bearing field needs its own deep copy recipe.
# A successful shallow projection would let the new owner retire borrowed text.
sed -e 's/b: Array<Int>/b: Array<String>/' -e 's/\[21\]/["left"]/' -e 's/\[22\]/["right"]/' \
    "$fixture" > "$WORK_DIR/$name.text.pgy"
produce_mir "$name.text" "$WORK_REL/$name.text.pgy"
for backend in c llvm; do
    output="$WORK_REL/$name.text.$backend"
    diagnostic="$WORK_DIR/$name.text.$backend.refusal"
    if (cd "$ROOT_DIR" && "$DRIVER" "--mir-json-backend=$backend" \
        "$WORK_REL/$name.text.mir.json" -o "$output") > "$diagnostic" 2>&1; then
        fail "$backend admitted a record array Clone with no child recipe for text"
    fi
    [[ ! -e "$ROOT_DIR/$output" ]] || fail "$backend published a partial record array Clone"
    grep -Fq 'stage=builtin-call' "$diagnostic" ||
        { cat "$diagnostic" >&2; fail "$backend did not reach Clone admission"; }
done

name=direct_mir_owned_record_array_append
produce_mir "$name"
native_run "$name"
for backend in c llvm; do project_and_run "$name" "$backend" 1; done

fixture="$ROOT_DIR/tests/self_hosted/fixtures/$name.pgy"
sed 's/return answer;/return answer + FirstDistance(distances) - position;/' \
    "$fixture" > "$WORK_DIR/$name.retained.pgy"
sed 's/let distances: Array<Int> = Distances(position, scratch);/let distances: Array<Int> = scratch;/' \
    "$fixture" > "$WORK_DIR/$name.borrowed.pgy"
# A local read after the append, and one that shares the caller's Array, each
# give the element a copy of its own. Without that copy the append is refused.
for shared in "$name.retained" "$name.borrowed"; do
    produce_mir "$shared" "$WORK_REL/$shared.pgy"
    "$PYTHON_BIN" - "$WORK_DIR/$name.mir.json" "$WORK_DIR/$shared.mir.json" \
        "$WORK_DIR/$shared.uncopied.mir.json" <<'PY'
import json
import sys


def append(document):
    routine = next(row for row in document["routines"] if row["name"] == "Lookup")
    return next(row for block in routine["blocks"] for row in block["instructions"]
                if (row["expr0"] or "").startswith("ArrayPush(query.proofs, "))


with open(sys.argv[1], encoding="utf-8") as moved, open(sys.argv[2], encoding="utf-8") as copied:
    plain, document = json.load(moved), json.load(copied)
if "Clone(distances)" not in append(document)["expr0"] or "Clone" in append(plain)["expr0"]:
    raise SystemExit("the appended element does not hold the one copy")
for key in ("expr0", "expr0_graph"):
    append(document)[key] = append(plain)[key]
with open(sys.argv[3], "w", encoding="utf-8") as output:
    json.dump(document, output)
PY
    for backend in c llvm; do
        output="$WORK_REL/$shared.uncopied.$backend"
        diagnostic="$WORK_DIR/$shared.uncopied.$backend.refusal"
        if (cd "$ROOT_DIR" && "$DRIVER" "--mir-json-backend=$backend" \
            "$WORK_REL/$shared.uncopied.mir.json" -o "$output") > "$diagnostic" 2>&1; then
            fail "$backend admitted an append with no independent element"
        fi
        [[ ! -e "$ROOT_DIR/$output" ]] || fail "$backend published $shared"
        grep -Fq 'record Array append needs an independent element' "$diagnostic" ||
            { cat "$diagnostic" >&2; fail "$backend did not reach the append proof"; }
    done
done
native_run "$name.retained" "$WORK_REL/$name.retained.pgy"
for backend in c llvm; do project_and_run "$name.retained" "$backend" 1; done

name=direct_mir_mixed_array_string_return
produce_mir "$name"
printf 'borrowed\ncopied\n9\n0\n' > "$WORK_DIR/$name.expected"
for backend in c llvm; do project_and_run "$name" "$backend" 1; done

name=direct_mir_array_string_local_exit_retirement
produce_mir "$name"
printf 'kind\nkept\n0\n1\n0\n0\n' > "$WORK_DIR/$name.expected"
for backend in c llvm; do project_and_run "$name" "$backend" 1; done

"$PYTHON_BIN" - "$WORK_DIR/$name.mir.json" "$WORK_DIR/$name.withheld-handoff.mir.json" <<'PY'
import json
import sys

with open(sys.argv[1], encoding="utf-8") as source:
    document = json.load(source)
routine = next(row for row in document["routines"] if row["name"] == "ReportVisits")
action = next(row for row in routine["call_handoff"]["actions"] if row["action"] == "HAND_OFF")
binding = next(row for row in routine["collection_ownership_facts"]
               if row["binding_syntax_id"] == action["binding_syntax_id"])
# Keep the returned operand identity while withholding its ownership transfer.
binding["disposition"] = "live"
action.update(action="CLONE_ARGUMENT", row="kept", later="USED_AGAIN")
with open(sys.argv[2], "w", encoding="utf-8") as output:
    json.dump(document, output)
PY
for backend in c llvm; do
    output="$WORK_REL/$name.withheld-handoff.$backend"
    diagnostic="$WORK_DIR/$name.withheld-handoff.$backend.refusal"
    if (cd "$ROOT_DIR" && "$DRIVER" "--mir-json-backend=$backend" \
        "$WORK_REL/$name.withheld-handoff.mir.json" -o "$output") >"$diagnostic" 2>&1; then
        fail "$backend emitted a returned array without a handoff"
    fi
    [[ ! -e "$ROOT_DIR/$output" ]] || fail "$backend published the unproved return"
    grep -Fq 'returned storage is missing its handoff' "$diagnostic" ||
        { cat "$diagnostic" >&2; fail "$backend did not reach exit ownership"; }
done

name=direct_mir_string_array_return_or_retire
produce_mir "$name"
printf 'borrowed\ncopied\n9\n0\nother\n0\n9\n9\n' > "$WORK_DIR/$name.expected"
for backend in c llvm; do project_and_run "$name" "$backend" 1; done
fixture="$ROOT_DIR/tests/self_hosted/fixtures/$name.pgy"
sed -e '/var sequence: Rows = Seed(true);/a\    let retained: Rows = sequence;' \
    -e '/Log(ArrayLength(sequence.labels));/a\    Log(ArrayLength(retained.labels));' \
    "$fixture" > "$WORK_DIR/$name.retained-rebind.pgy"
if (cd "$ROOT_DIR" && "$DRIVER" --emit-mir-json-verified \
        "$WORK_REL/$name.retained-rebind.pgy" -o "$WORK_REL/$name.retained-rebind.mir.json") \
        > "$WORK_DIR/$name.retained-rebind.refusal" 2>&1; then
    fail "rebind kept an older backing live through a retained alias"
fi
[[ ! -e "$WORK_DIR/$name.retained-rebind.mir.json" ]] || fail "retained rebind published MIR"
grep -Fq 'aggregate_release_incomplete' "$WORK_DIR/$name.retained-rebind.refusal" ||
    fail "retained rebind did not reach the ownership check"
sed 's/return Envelope(value);/Log("packing"); return Envelope(value);/' \
    "$fixture" > "$WORK_DIR/$name.unproved-builder.pgy"
sed -e 's/^func Main() -> Void {/func DiscardThroughFormal(value: Rows) -> Rows { let lost: Rows = Append(value, false); return lost; }\n\nfunc Main() -> Void {/' \
    -e 's/let empty: Rows = Append(abandoned, false);/let empty: Rows = DiscardThroughFormal(abandoned);/' \
    "$fixture" > "$WORK_DIR/$name.unproved-entry.pgy"
# A builder that logs before it wraps its argument proves no hand-off, so no
# exit releases what its result keeps. The run is right and the leak listed.
produce_mir "$name.unproved-builder" "$WORK_REL/$name.unproved-builder.pgy"
printf 'packing\npacking\nborrowed\ncopied\n9\n0\nother\n0\npacking\npacking\n9\n9\n' \
    > "$WORK_DIR/$name.unproved-builder.expected"
for backend in c llvm; do
    project_and_run "$name.unproved-builder" "$backend" 1 '2528 byte(s) leaked in 88 allocation(s).'
done
for invalid in unproved-entry; do
    produce_mir "$name.$invalid" "$WORK_REL/$name.$invalid.pgy"
    for backend in c llvm; do
        output="$WORK_REL/$name.$invalid.$backend"
        diagnostic="$WORK_DIR/$name.$invalid.$backend.refusal"
        if (cd "$ROOT_DIR" && "$DRIVER" "--mir-json-backend=$backend" \
            "$WORK_REL/$name.$invalid.mir.json" -o "$output") >"$diagnostic" 2>&1; then
            fail "$backend admitted an incomplete return retirement proof for $invalid"
        fi
        [[ ! -e "$ROOT_DIR/$output" ]] || fail "$backend published $invalid"
        grep -Fq 'no complete return retirement proof' "$diagnostic" ||
            { cat "$diagnostic" >&2; fail "$backend did not reach the field retirement proof"; }
    done
done

# Both returns hand the member-moved String Arrays to the result through a
# builder call that returns its argument whole. A builder that also does
# work proves no such hand-off, so the same retired facts stay refused.
# Leak detection stays off (work list O5). Among other leaks, Run hands
# Finish a member read, `first.names`, which takes no result alias, and
# Main's Array literal arguments are never released.
name=direct_mir_string_array_wrapped_result_returns
produce_mir "$name"
native_run "$name"
for backend in c llvm; do project_and_run "$name" "$backend"; done
fixture="$ROOT_DIR/tests/self_hosted/fixtures/$name.pgy"
sed 's/^    return NamesAdmission(true, names, "");/    Log("accepted");\n&/' \
    "$fixture" > "$WORK_DIR/$name.busy-builder.pgy"
produce_mir "$name.busy-builder" "$WORK_REL/$name.busy-builder.pgy"
for backend in c llvm; do
    output="$WORK_REL/$name.busy-builder.$backend"
    diagnostic="$WORK_DIR/$name.busy-builder.$backend.refusal"
    if (cd "$ROOT_DIR" && "$DRIVER" "--mir-json-backend=$backend" \
        "$WORK_REL/$name.busy-builder.mir.json" -o "$output") >"$diagnostic" 2>&1; then
        fail "$backend admitted a returned hand-off through a builder that does work"
    fi
    [[ ! -e "$ROOT_DIR/$output" ]] || fail "$backend published the busy builder"
    grep -Fq 'stage=collection_ownership_transition' "$diagnostic" ||
        { cat "$diagnostic" >&2; fail "$backend did not reach the return hand-off proof"; }
done

# Finish moves the String Arrays out of its record formal, grows them through
# an inout callee that adds only owned elements, and returns them in a
# rebuilt record. The result takes the caller's backing: its proved-empty
# leaves become owned, so the caller releases every element (LSan on). When
# Seed's row claims borrowed elements instead, the grown leaf mixes element
# classes and the caller's argument would keep a stale descriptor, so the
# return stays refused.
name=direct_mir_inout_grown_member_return
cat > "$WORK_DIR/$name.pgy" <<'PGY'
struct Names { let valid: Bool; let items: Array<String>; let notes: Array<String>; }

func Seed() -> Names {
    let items: Array<String> = [];
    let notes: Array<String> = [];
    return Names(true, items, notes);
}

func AddName(inout items: Array<String>, inout notes: Array<String>, at: Int) -> Void {
    ArrayPushOwnedString(items, Concat("item", ToString(at)));
    ArrayPush(notes, "note");
}

func Finish(set: Names) -> Names {
    var items: Array<String> = set.items;
    var notes: Array<String> = set.notes;
    AddName(items, notes, 9);
    return Names(set.valid, items, notes);
}

func Main() -> Void {
    let seed: Names = Seed();
    let done: Names = Finish(seed);
    Log(ArrayLength(done.items));
    Log(done.notes[0]);
}
PGY
produce_mir "$name" "$WORK_REL/$name.pgy"
printf '1\nnote\n' > "$WORK_DIR/$name.expected"
for backend in c llvm; do project_and_run "$name" "$backend" 1; done
"$PYTHON_BIN" - "$WORK_DIR/$name.mir.json" "$WORK_DIR/$name.borrowed-leaf.mir.json" <<'PY'
import json
import sys

with open(sys.argv[1], encoding="utf-8") as source:
    document = json.load(source)
routine = next(row for row in document["routines"] if row["name"] == "Seed")
row = next(row for row in routine["collection_ownership_facts"] if row["origin"] == "empty-literal")
row.update(origin="borrowed-literal", element_ownership="borrowed-elements")
with open(sys.argv[2], "w", encoding="utf-8") as output:
    json.dump(document, output)
PY
for backend in c llvm; do
    output="$WORK_REL/$name.borrowed-leaf.$backend"
    diagnostic="$WORK_DIR/$name.borrowed-leaf.$backend.refusal"
    if (cd "$ROOT_DIR" && "$DRIVER" "--mir-json-backend=$backend" \
        "$WORK_REL/$name.borrowed-leaf.mir.json" -o "$output") >"$diagnostic" 2>&1; then
        fail "$backend admitted owned growth over a borrowed String Array leaf"
    fi
    [[ ! -e "$ROOT_DIR/$output" ]] || fail "$backend published the borrowed-leaf growth"
    grep -Fq 'no complete return retirement proof' "$diagnostic" ||
        { cat "$diagnostic" >&2; fail "$backend did not reach the grown result recipe"; }
done

name=direct_mir_mixed_array_string_return
fixture="$ROOT_DIR/tests/self_hosted/fixtures/$name.pgy"
# A callee that only reads the field's length leaves the record with the
# caller, which still retires the returned String Array; a callee that
# returns one of its elements leaves that retirement unproved.
sed -e 's/^func Main() -> Void {/func Observe(value: Rows) -> Void { Log(ArrayLength(value.labels)); }\n\nfunc Main() -> Void {/' \
    -e '/Log(ArrayLength(unchanged.labels));/a\    Observe(result);' \
    "$fixture" > "$WORK_DIR/$name.observed-retirement.pgy"
produce_mir "$name.observed-retirement" "$WORK_REL/$name.observed-retirement.pgy"
printf 'borrowed\ncopied\n9\n0\n9\n' > "$WORK_DIR/$name.observed-retirement.expected"
for backend in c llvm; do project_and_run "$name.observed-retirement" "$backend" 1; done
sed -e 's/^func Main() -> Void {/func Observe(value: Rows) -> String { return value.labels[0]; }\n\nfunc Main() -> Void {/' \
    -e '/Log(ArrayLength(unchanged.labels));/a\    Log(Observe(result));' \
    "$fixture" > "$WORK_DIR/$name.unproved-retirement.pgy"
produce_mir "$name.unproved-retirement" "$WORK_REL/$name.unproved-retirement.pgy"

"$PYTHON_BIN" - "$WORK_DIR/$name.mir.json" "$WORK_DIR/$name.wrong-field.mir.json" <<'PY'
import json
import sys

with open(sys.argv[1], encoding="utf-8") as source:
    document = json.load(source)
routine = next(row for row in document["routines"] if row["name"] == "Append")
move = next(row for row in routine["collection_ownership_facts"] if row["origin"] == "member-move")
record = next(row for row in document["decls"] if row["name"] == "Rows")
other = next(field for field in record["fields"] if field["name"] == "ready")
move["origin_syntax_id"] = other["source_syntax_id"]
with open(sys.argv[2], "w", encoding="utf-8") as output:
    json.dump(document, output)
PY
for invalid in wrong-field unproved-retirement; do
    for backend in c llvm; do
        output="$WORK_REL/$name.$invalid.$backend"
        diagnostic="$WORK_DIR/$name.$invalid.$backend.refusal"
        if (cd "$ROOT_DIR" && "$DRIVER" "--mir-json-backend=$backend" \
            "$WORK_REL/$name.$invalid.mir.json" -o "$output") > "$diagnostic" 2>&1; then
            fail "$backend admitted $invalid for a returned String array"
        fi
        [[ ! -e "$ROOT_DIR/$output" ]] || fail "$backend published $invalid"
        if [[ "$invalid" == unproved-retirement ]]; then
            grep -Fq 'no complete return retirement proof' "$diagnostic" || fail "$backend did not reach caller retirement"
        fi
    done
done

name=direct_mir_nested_record_array_mutation
"$PYTHON_BIN" - "$WORK_DIR/$name.mir.json" "$WORK_DIR/$name.wrong-formal.mir.json" <<'PY'
import json
import sys

with open(sys.argv[1], encoding="utf-8") as source:
    document = json.load(source)
routine = next(row for row in document["routines"] if row["name"] == "Update")
target, sibling = routine["params"]
if target["type"] != sibling["type"] or sibling["carriage"] != "value-result":
    raise SystemExit("expected two same-type inout storage roots")
push = next(
    instruction for block in routine["blocks"] for instruction in block["instructions"]
    if instruction.get("arg0") == "ArrayPush"
)
formal_prefix = f"parameter:{routine['source_syntax_id']}:"
if push["local_ref"] != formal_prefix + "0":
    raise SystemExit("expected the push to carry the target formal")
push["local_ref"] = formal_prefix + "1"
with open(sys.argv[2], "w", encoding="utf-8") as output:
    json.dump(document, output)
PY
for backend in c llvm; do
    output_rel="$WORK_REL/$name.wrong-formal.$backend"
    diagnostic="$WORK_DIR/$name.wrong-formal.$backend.log"
    if (cd "$ROOT_DIR" && "$DRIVER" "--mir-json-backend=$backend" \
        "$WORK_REL/$name.wrong-formal.mir.json" -o "$output_rel") >"$diagnostic" 2>&1; then
        fail "$backend accepted a different formal for the same member path"
    fi
    [[ ! -e "$ROOT_DIR/$output_rel" ]] || fail "$backend published the wrong receiver"
    grep -Fq 'stage=statement' "$diagnostic" || fail "$backend did not reach receiver admission"
done

# A malformed Array row (an Int parameter, a String local) is refused although
# a record field demands that Array too: the canonical row never replaces a
# refused capture.
for forged in direct_mir_record_field_array_int_with_parameter:array-int-value-abi-layout \
        direct_mir_record_field_array_string_with_local:logical-record-array-string-abi-layout; do
    name="${forged%%:*}"; mutation="${forged#*:}"
    "$PYTHON_BIN" "$MUTATIONS" "$WORK_DIR/$name.mir.json" "$mutation" \
        "$WORK_DIR/$name.forged.mir.json"
    for backend in c llvm; do
        output_rel="$WORK_REL/$name.forged.$backend"
        if (cd "$ROOT_DIR" && "$DRIVER" "--mir-json-backend=$backend" \
            "$WORK_REL/$name.forged.mir.json" -o "$output_rel") \
            >"$WORK_DIR/$name.forged.$backend.out" 2>"$WORK_DIR/$name.forged.$backend.err"; then
            fail "$backend accepted $name with $mutation"
        fi
        [[ ! -e "$ROOT_DIR/$output_rel" ]] || fail "$backend published $name with $mutation"
    done
done

name=direct_mir_inout_array_bool_indexed_assignment
"$PYTHON_BIN" - "$WORK_DIR/$name.mir.json" "$WORK_DIR/$name" <<'PY'
import json
import sys

with open(sys.argv[1], encoding="utf-8") as source:
    document = json.load(source)
routine = next(row for row in document["routines"] if row["name"] == "SetFlags")
instructions = [i for block in routine["blocks"] for i in block["instructions"]]
write = next(i for i in instructions if i["source_type"] == "AST_ASSIGNMENT"
             and i["arg1"] == "inout_param")
header_value = write["uses"][0]
if not any(i["kind"] == "phi" and i["result"] == header_value for i in instructions):
    raise SystemExit("expected the write to use the loop-carried array")
write["uses"][0] = write["arg0"] + ".0"
with open(sys.argv[2] + ".stale-predecessor.mir.json", "w", encoding="utf-8") as output:
    json.dump(document, output)
write["uses"][0] = header_value
main = next(row for row in document["routines"] if row["name"] == "Main")
local_write = next(i for b in main["blocks"] for i in b["instructions"]
                   if i["source_type"] == "AST_ASSIGNMENT" and i["arg1"] == "local")
local_write.pop("expr0_graph")
with open(sys.argv[2] + ".missing-value.mir.json", "w", encoding="utf-8") as output:
    json.dump(document, output)
PY
# MIR input admission refuses the missing value graph, naming the slot and
# row, before any route fact is built.
for case in "stale-predecessor:stage=indexed_assignment_target" \
        "missing-value:expression graph is missing or invalid: expr0 row="; do
    variant="${case%%:*}"; stage="${case#*:}"
    for backend in c llvm; do
        output_rel="$WORK_REL/$name.$variant.$backend"
        diagnostic="$WORK_DIR/$name.$variant.$backend.log"
        if (cd "$ROOT_DIR" && "$DRIVER" "--mir-json-backend=$backend" \
            "$WORK_REL/$name.$variant.mir.json" -o "$output_rel") >"$diagnostic" 2>&1; then
            fail "$backend accepted $variant"
        fi
        [[ ! -e "$ROOT_DIR/$output_rel" ]] || fail "$backend published $variant"
        grep -Fq "$stage" "$diagnostic" ||
            fail "$backend $variant did not reach $stage"
    done
done

echo "[$LABEL] PASS: C/LLVM Array parity, append and return cleanup, and ownership and ABI refusals"
