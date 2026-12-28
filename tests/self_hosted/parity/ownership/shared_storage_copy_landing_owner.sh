#!/usr/bin/env bash
# Shared storage a growth or a release retires is copied where it is shared,
# or the program is refused; the self-host front end never admits it with the
# storage still shared.
# - A statement push through a formal, or through a member path of a local
#   or a formal, grows that binding (it used to be skipped). A by-value
#   argument the callee grows that the caller uses again is copied where the
#   call takes it (decision 2026-10-22); the round-trip C route emits the
#   copy, and the self-host MIR carries it, so the direct MIR LLVM route
#   copies an Array or a record argument as well.
# - A member initializer copied before growth carries the Clone at its
#   exact MIR expression. Default C applies it and runs under ASan, and
#   direct LLVM copies the record and runs it.
# - A pooled String that escapes or is read after destruction and a String
#   element read after its Array was handed to `own` are refused on both legs.
# - The exact straight-line map getter loan now lands a compiler Clone
#   before mutation; unsupported aliased, looping and remove loans still refuse.
# - Neighbours that share nothing still compile and run on both legs.
# - A member store of a scalar names no storage, so the scalar local is not
#   another holder of the grown record (direct LLVM used to refuse it). A
#   member store of an Array local is one, and copies the Array where the
#   local is read after the growth.
# - A field set from a `ref` input takes a copy, so the record may be returned
#   and grown.
# - Direct LLVM refuses one function_param_flow_summary invalid program.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
source "$ROOT_DIR/tests/ownership/sanitizer_liveness_controls.bash"
pgy_prepend_windows_runtime_paths

LABEL="self-host-shared-storage-copy-landing"
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
# The direct MIR consumer, not the front end, refused the program.
DIRECT="CODEGEN ERROR: direct MIR"
LEAVES="allocator_lane_loan_leaves_routine"
DESTROYED="allocator_lane_loan_read_after_destroy"
# The `own` callee releases the elements it is handed (its element requirement).
RELEASED="indexed_string_use_after_element_release"
MAPLOAN="map_string_use_after_mutation"

fail() { echo "[$LABEL] $*" >&2; exit 1; }

pgy_require_runnable_binary_here "$LABEL" "$PGY" || exit 1
pgy_require_runnable_binary_here "$LABEL" "$DRIVER" || exit 1
export PGY_SELF_DRIVER_BIN="$(pgy_path_for_compiler "$PGY" "$DRIVER")"
mkdir -p "$ROOT_DIR/.tmp/self_hosted"
WORK_DIR="$(mktemp -d "$ROOT_DIR/.tmp/self_hosted/shared_storage_copy_landing.XXXXXX")"
WORK_REL=".tmp/self_hosted/${WORK_DIR##*/}"

# Grow pushes through its by-value formal's member path past the literal's
# capacity while Main still reads outer: Main passes a copy.
cat >"$WORK_DIR/formal_member_grown.pgy" <<'EOF'
struct Inner { items: Array<Int>; }
struct Outer { inner: Inner; count: Int; }
func Grow(outer: Outer) -> Int {
    ArrayPush(outer.inner.items, 9); ArrayPush(outer.inner.items, 9);
    ArrayPush(outer.inner.items, 9); ArrayPush(outer.inner.items, 9);
    return ArrayLength(outer.inner.items);
}
func Main() -> Int {
    let outer: Outer = Outer(Inner([1, 2]), 0);
    let n: Int = Grow(outer);
    Print(ToString(n + ArrayLength(outer.inner.items) + outer.inner.items[1]));
    return 0;
}
EOF
printf '10' >"$WORK_DIR/formal_member_grown.expected"
# Pass hands its by-value Array to an inout grower; Main reads rows again.
cat >"$WORK_DIR/inout_hand_off.pgy" <<'EOF'
func Grow(inout rows: Array<Int>) -> Int { ArrayPush(rows, 9); return 0; }
func Pass(rows: Array<Int>) -> Int { let k: Int = Grow(rows); return k; }
func Main() -> Int {
    let rows: Array<Int> = [1];
    let k: Int = Pass(rows);
    Print(ToString(rows[0] + ArrayLength(rows) + k));
    return 0;
}
EOF
printf '2' >"$WORK_DIR/inout_hand_off.expected"
# A copy of outer.inner grows while outer is read again.
cat >"$WORK_DIR/member_copy_grown.pgy" <<'EOF'
struct Inner { items: Array<Int>; }
struct Outer { inner: Inner; count: Int; }
func Main() -> Int {
    let outer: Outer = Outer(Inner([1, 2]), 0);
    var other: Inner = outer.inner;
    ArrayPush(other.items, 9); ArrayPush(other.items, 9);
    ArrayPush(other.items, 9); ArrayPush(other.items, 9);
    Print(ToString(ArrayLength(other.items) + outer.inner.items[1]));
    return 0;
}
EOF
printf '8' >"$WORK_DIR/member_copy_grown.expected"
cat >"$WORK_DIR/pool_text_returned.pgy" <<'EOF'
func Build(text: String) -> String {
    let allocator = AllocatorPool(128);
    let builder = TextBuilderNew(32);
    TextBuilderAppend(builder, text);
    let output = TextBuilderFinish(builder, allocator);
    AllocatorDestroy(allocator);
    return output;
}
func Main() -> Void { Log(StringLength(Build(Concat("heap", " text")))); }
EOF
cat >"$WORK_DIR/pool_text_read_after_destroy.pgy" <<'EOF'
func Wrap(value: String, allocator: Allocator) -> String {
    let output: TextBuilder = TextBuilderNew(StringLength(value) + 2);
    TextBuilderAppend(output, "[");
    TextBuilderAppend(output, value);
    TextBuilderAppend(output, "]");
    let wrapped: String = TextBuilderFinish(output, allocator);
    return wrapped;
}
func Main() -> Int {
    let pool: Allocator = AllocatorPool(64);
    let wrapped: String = Wrap(Concat("a", "b"), pool);
    AllocatorDestroy(pool);
    Print(wrapped);
    return 0;
}
EOF
cat >"$WORK_DIR/element_after_own_release.pgy" <<'EOF'
func Clear(own names: Array<String>) -> Void { ArrayDropOwnedStrings(names); }
func Pick(i: Int) -> Int {
    var names: Array<String> = [];
    ArrayPushOwnedString(names, Concat("re", "d"));
    let text: String = names[0];
    Clear(names);
    if i < 0 { return 0; }
    return StringLength(text);
}
func Main() -> Int { Print(ToString(Pick(1))); return 0; }
EOF
# The exact straight-line map getter loan is a pinned snapshot regression.
# Keep the original fixture bytes, not a hand-written explicit Clone.
MAP_FIXTURE="$ROOT_DIR/tests/self_hosted/parity/fixture/map_payload_copy/original.pgy"
cp "$MAP_FIXTURE" "$WORK_DIR/map_loan_mutated.pgy"
printf 'ab' >"$WORK_DIR/map_loan_mutated.expected"
# The source claim must not cover structural changes in the getter's caller.
# Preserve previously verified negative controls with the same loan origin.
python3 - "$WORK_DIR" <<'PYMAP'
import hashlib
import sys
from pathlib import Path

work = Path(sys.argv[1])
original = (work / "map_loan_mutated.pgy").read_bytes()
assert hashlib.sha256(original).hexdigest() == "9d8f8f8cc035d1437ec71d33b109db848799a35479fe6f15906ec5f7cc6dada4"
old = b'    MapSet(values, "key", Concat("c", "d"));\n'
assert original.count(old) == 1
variants = {
    "map_loan_alias": (b'    var alias_map: HashMap<String, String> = values;\n'
                       b'    MapSet(alias_map, "key", Concat("c", "d"));\n'),
    "map_loan_loop": (b'    var i: Int = 0;\n    while i < 2 {\n'
                      b'        MapSet(values, "key", Concat("c", "d"));\n'
                      b'        i = i + 1;\n    }\n'),
}
for name, replacement in variants.items():
    (work / (name + ".pgy")).write_bytes(original.replace(old, replacement))
PYMAP
cp "$ROOT_DIR/tests/self_hosted/parity/fixture/deferred_read/map_remove.pgy" "$WORK_DIR/map_loan_remove.pgy"
# Neighbours: an inout grower, a pool text read (also by a borrow-only
# formal) before its destroy, and a String element read before the hand-off.
cat >"$WORK_DIR/neighbours.pgy" <<'EOF'
func Grow(inout rows: Array<Int>) -> Void { ArrayPush(rows, 9); ArrayPush(rows, 7); }
func Size(text: String) -> Int { return StringLength(text); }
func Wrap(value: String, allocator: Allocator) -> String {
    let output: TextBuilder = TextBuilderNew(StringLength(value) + 2);
    TextBuilderAppend(output, "[");
    TextBuilderAppend(output, value);
    TextBuilderAppend(output, "]");
    let wrapped: String = TextBuilderFinish(output, allocator);
    return wrapped;
}
func Clear(own names: Array<String>) -> Void { ArrayDropOwnedStrings(names); }
func Main() -> Int {
    var rows: Array<Int> = [1];
    Grow(rows);
    Grow(rows);
    Print(ToString(ArrayLength(rows) + rows[4]));
    let pool: Allocator = AllocatorPool(64);
    let wrapped: String = Wrap(Concat("a", "b"), pool);
    Print(wrapped);
    Print(ToString(Size(wrapped)));
    AllocatorDestroy(pool);
    var names: Array<String> = [];
    ArrayPushOwnedString(names, Concat("re", "d"));
    let size: Int = StringLength(names[0]);
    Clear(names);
    Print(ToString(size));
    return 0;
}
EOF
printf '12[ab]43' >"$WORK_DIR/neighbours.expected"
# A map loan read before the map changes. The direct MIR LLVM route has no
# plan for this map program (it refuses it on main too), so it runs on C.
cat >"$WORK_DIR/map_read_first.pgy" <<'EOF'
func ReadValue(ref values: HashMap<String, String>) -> String { return MapGet(values, "key"); }
func Main() -> Int {
    var values: HashMap<String, String> = MapNew();
    MapSet(values, "key", Concat("x", "y"));
    let held: String = ReadValue(values);
    Print(held);
    MapSet(values, "key", Concat("c", "d"));
    return 0;
}
EOF
printf 'xy' >"$WORK_DIR/map_read_first.expected"
cat >"$WORK_DIR/scalar_member_store.pgy" <<'EOF'
struct S { xs: Array<Int>; k: Int; n: Int; }
func Main() -> Int {
    var s: S = S([], -1, 1);
    let a: Int = s.n;
    ArrayPush(s.xs, a);
    s.k = a;
    Log(s.k);
    Log(ArrayLength(s.xs));
    return 0;
}
EOF
printf '11' >"$WORK_DIR/scalar_member_store.expected"
cat >"$WORK_DIR/array_member_store_grown.pgy" <<'EOF'
struct S { xs: Array<Int>; k: Int; }
func Main() -> Int {
    let a: Array<Int> = [5];
    var s: S = S([], 0);
    s.xs = a;
    ArrayPush(s.xs, 7);
    ArrayPush(s.xs, 8);
    ArrayPush(s.xs, 9);
    Log(a[0] + ArrayLength(s.xs));
    return 0;
}
EOF
printf '9' >"$WORK_DIR/array_member_store_grown.expected"
CASES="$ROOT_DIR/tests/cases/function_param_flow_summary"
cp "$CASES/owned_param_field_store_ref_return_invalid.pgy" "$WORK_DIR/field_store_ref_return.pgy"
printf '1' >"$WORK_DIR/field_store_ref_return.expected"
cp "$CASES/local_copy_other_side_passed_to_reader_of_changed_rows_invalid.pgy" "$WORK_DIR/copy_other_side_changed.pgy"

refuse() {
    local name="$1" flag="$2" extension="$3" message="$4" rc
    local artifact="$WORK_REL/$name.$extension"
    set +e
    (cd "$ROOT_DIR" && env -u PGY_NATIVE_PIPELINE "$PGY" "$flag" "$WORK_REL/$name.pgy" -o "$artifact") \
        >"$WORK_DIR/$name.$extension.out" 2>"$WORK_DIR/$name.$extension.err"
    rc=$?
    set -e
    [[ "$rc" -ne 0 ]] || fail "$name $flag admitted storage another holder still reads"
    [[ ! -e "$ROOT_DIR/$artifact" ]] || fail "$name $flag published an artifact"
    grep -Fq "$message" "$WORK_DIR/$name.$extension.out" "$WORK_DIR/$name.$extension.err" ||
        fail "$name $flag was refused for another reason: $(head -3 "$WORK_DIR/$name.$extension.out" "$WORK_DIR/$name.$extension.err")"
}

run() {
    local name="$1" backend="$2"
    (cd "$ROOT_DIR" && env -u PGY_NATIVE_PIPELINE "$PGY" "$WORK_REL/$name.pgy" "--backend=$backend" \
        -o "$WORK_REL/$name-$backend.exe") >"$WORK_DIR/$name-$backend.log" 2>&1 ||
        fail "$name was refused on $backend: $(head -3 "$WORK_DIR/$name-$backend.log")"
    (cd "$ROOT_DIR" && timeout 30 "$WORK_DIR/$name-$backend.exe") | tr -d '\r\n' >"$WORK_DIR/$name-$backend.run" ||
        fail "$name failed on $backend"
    cmp -s "$WORK_DIR/$name.expected" "$WORK_DIR/$name-$backend.run" ||
        fail "$name output drifted on $backend: $(cat "$WORK_DIR/$name-$backend.run")"
}

run_map_exact() {
    local backend="$1" lane="$2"
    local -a args=()
    [[ "$lane" != native ]] || args+=(--native-pipeline)
    local output="$WORK_REL/map_loan_mutated-$lane-$backend.exe"
    (cd "$ROOT_DIR" && env -u PGY_NATIVE_PIPELINE "$PGY" "${args[@]}" \
        "$WORK_REL/map_loan_mutated.pgy" "--backend=$backend" -o "$output") \
        >"$WORK_DIR/map-$lane-$backend.log" 2>&1 || fail "map $lane $backend did not compile"
    (cd "$ROOT_DIR" && timeout 30 "$ROOT_DIR/$output") \
        >"$WORK_DIR/map-$lane-$backend.run" 2>"$WORK_DIR/map-$lane-$backend.err" ||
        fail "map $lane $backend did not execute"
    [[ ! -s "$WORK_DIR/map-$lane-$backend.err" ]] || fail "map $lane $backend wrote stderr"
    cmp -s "$WORK_DIR/map_loan_mutated.expected" "$WORK_DIR/map-$lane-$backend.run" ||
        fail "map $lane $backend output drifted"
}

# Both native oracles must execute and agree before any self-host target runs.
run_map_exact c native
run_map_exact llvm native
(cd "$ROOT_DIR" && "$DRIVER" --emit-mir-json-verified "$WORK_REL/map_loan_mutated.pgy" \
        -o "$WORK_REL/map_loan_mutated.mir.json") >"$WORK_DIR/map-mir.log" 2>&1 ||
    fail "map loan has no verified canonical MIR"
python3 - "$WORK_DIR/map_loan_mutated.mir.json" <<'PYMAP'
import json
import sys

doc = json.load(open(sys.argv[1], encoding="utf-8"))
routines = doc["routines"]
assert len(routines) == 2
caller = next(r for r in routines if r["name"] == "Main")
getter = next(r for r in routines if r["name"] == "ReadValue")
ledger = caller["call_handoff"]
assert ledger["complete"] and ledger["clone_count"] == len(ledger["clones"]) == 1
assert ledger["class_count"] == ledger["action_count"] == 0
clone = ledger["clones"][0]
assert clone["site"] >= 0 and clone["binding_syntax_id"] == 0
assert clone["callee"] == "" and clone["argument_index"] == -1
assert all(r["call_handoff"]["clone_count"] == 0 for r in routines if r is not caller)
rows = [i for b in caller["blocks"] for i in b["instructions"]
        if i["kind"] == "def" and i.get("arg0") == "held"]
assert len(rows) == 1 and rows[0]["abi_type_name"] == "String"
row = rows[0]
g = row["expr0_graph"]
nodes = g["nodes"]
assert len(nodes) == 7 and g["root"] == 6
outer = nodes[g["root"]]
assert outer["kind"] == "call_argument"
callee, inner = nodes[outer["left"]], nodes[outer["right"]]
assert callee["kind"] == "call" and callee["call_target_kind"] == "direct"
assert callee["call_target_name"] == "Clone" and callee["call_target_syntax_id"] == 0
assert callee["runtime_call_abi_id"] == 0 and inner["kind"] == "call_argument"
get, actual = nodes[inner["left"]], nodes[inner["right"]]
assert get["kind"] == "call" and get["call_target_kind"] == "direct"
assert get["call_target_name"] == getter["name"]
assert get["call_target_syntax_id"] == getter["source_syntax_id"] > 0
assert actual["kind"] == "leaf" and actual["text"] == "values"
assert row["uses"] == ["values.1"] and row["expr0"] == "Clone(ReadValue(values))"
PYMAP
# A legacy C fallback is not a passing result: source/default/raw bytes must
# agree for the exact compiler copy, as in the separate strict LSan gate.
(cd "$ROOT_DIR" && "$DRIVER" --emit-c-artifact-verified "$WORK_REL/map_loan_mutated.pgy" \
        "$WORK_REL/map-source.c") >"$WORK_DIR/map-source-c.log" 2>&1 || fail "map source C refused"
(cd "$ROOT_DIR" && "$DRIVER" "$WORK_REL/map_loan_mutated.pgy") \
        >"$WORK_DIR/map-default.c" 2>"$WORK_DIR/map-default-c.log" || fail "map default C refused"
(cd "$ROOT_DIR" && "$DRIVER" --mir-json-backend=c "$WORK_REL/map_loan_mutated.mir.json" \
        -o "$WORK_REL/map-raw.c") >"$WORK_DIR/map-raw-c.log" 2>&1 || fail "map raw C refused"
(cd "$ROOT_DIR" && "$DRIVER" --emit-source-llvm-ir-verified "$WORK_REL/map_loan_mutated.pgy" \
        -o "$WORK_REL/map-source.ll") >"$WORK_DIR/map-source-llvm.log" 2>&1 || fail "map source LLVM refused"
(cd "$ROOT_DIR" && "$DRIVER" --mir-json-backend=llvm "$WORK_REL/map_loan_mutated.mir.json" \
        -o "$WORK_REL/map-raw.ll") >"$WORK_DIR/map-raw-llvm.log" 2>&1 || fail "map raw LLVM refused"
[[ -s "$WORK_DIR/map-source.c" && -s "$WORK_DIR/map-source.ll" ]] || fail "map artifacts missing"
cmp -s "$WORK_DIR/map-source.c" "$WORK_DIR/map-default.c" &&
    cmp -s "$WORK_DIR/map-source.c" "$WORK_DIR/map-raw.c" &&
    cmp -s "$WORK_DIR/map-source.ll" "$WORK_DIR/map-raw.ll" || fail "map direct artifacts differ"
run_map_exact c selfhost
run_map_exact llvm selfhost

# The copies land on the round-trip C route and on the direct MIR LLVM route.
run formal_member_grown c
run formal_member_grown llvm
run inout_hand_off c
run inout_hand_off llvm
(cd "$ROOT_DIR" && "$DRIVER" --emit-mir-json-verified "$WORK_REL/member_copy_grown.pgy" \
    -o "$WORK_REL/member_copy.mir.json") >"$WORK_DIR/member_copy.producer.log" 2>&1 ||
    fail "member initializer has no verified MIR"
python3 - "$WORK_DIR/member_copy.mir.json" <<'PY'
import json
import sys

document = json.load(open(sys.argv[1], encoding="utf-8"))
rows = [row for routine in document["routines"] for block in routine["blocks"]
        for row in block["instructions"] if row.get("arg0") == "other" and row["kind"] == "def"]
def clone_at_root(row):
    # The self-host MIR writes a compiler copy as the Clone call native writes:
    # the lane root is Clone's argument row, its callee the Clone call.
    graph = row.get("expr0_graph") or {}
    nodes = graph.get("nodes") or []
    if not nodes:
        return False
    root = nodes[graph["root"]]
    callee = nodes[root["left"]] if root.get("left") is not None else {}
    return (root["kind"] == "call_argument" and callee.get("kind") == "call" and
            callee.get("call_target_name") == "Clone" and row["expr0"].startswith("Clone("))
if len(rows) != 1 or not clone_at_root(rows[0]):
    raise SystemExit("expected one Clone at the member initializer root")
PY
(cd "$ROOT_DIR" && "$DRIVER" --mir-json-backend=c "$WORK_REL/member_copy.mir.json" \
    -o "$WORK_REL/member_copy_grown.c") >"$WORK_DIR/member_copy.c.log" 2>&1 ||
    fail "C refused the proved member Clone"
"${PGY_SELFHOST_CLANG:-clang}" -x c -std=c11 -g -O0 -fsanitize=address,undefined \
    -I"$ROOT_DIR/src" -I"$ROOT_DIR/src/runtime" -pthread "$WORK_DIR/member_copy_grown.c" \
    -lm -o "$WORK_DIR/member-copy-asan.exe" >"$WORK_DIR/member_copy.compile.log" 2>&1 ||
    { cat "$WORK_DIR/member_copy.compile.log" >&2; fail "member Clone C artifact did not compile"; }
# The current general C route has a measured clean member Clone. Calibrate
# every run with the same sanitizer runtime and a strict leak exit policy.
pgy_lsan_calibrate "$WORK_DIR" member-copy-c "${PGY_SELFHOST_CLANG:-clang}" \
    detect_leaks=1:halt_on_error=1 use_stacks=0:use_registers=0:exitcode=86 86 \
    -fsanitize=address,undefined -pthread ||
    fail "member Clone C sanitizer liveness calibration failed"
printf '[%s] member Clone C sanitizer controls: clean 0; intentional 17 B exit 86\n' "$LABEL"
member_status=0
ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 LSAN_OPTIONS=use_stacks=0:use_registers=0:exitcode=86 \
    timeout 30 "$WORK_DIR/member-copy-asan.exe" >"$WORK_DIR/member_copy.run" 2>"$WORK_DIR/member_copy.err" ||
    member_status=$?
if [[ "$member_status" != 0 || -s "$WORK_DIR/member_copy.err" ]] ||
    ! cmp -s "$WORK_DIR/member_copy_grown.expected" "$WORK_DIR/member_copy.run"; then
    # Preserve bounded exact artifact/output receipts on a strict failure.
    python3 - "$WORK_DIR" <<'PYMEMBER' >&2 || true
import filecmp
import hashlib
import pathlib
import sys
work = pathlib.Path(sys.argv[1])
for name in ("member_copy_grown.pgy", "member_copy.mir.json", "member_copy_grown.c",
             "member-copy-asan.exe", "member_copy.run", "member_copy_grown.expected", "member_copy.err"):
    path = work / name
    digest = hashlib.sha256()
    with path.open("rb") as source:
        for chunk in iter(lambda: source.read(65536), b""): digest.update(chunk)
    with path.open("rb") as source: data = source.read(4096)
    print(f"member-copy diagnostic {name}: bytes={path.stat().st_size} sha256={digest.hexdigest()}")
    if name in ("member_copy.run", "member_copy_grown.expected"):
        print(f"member-copy diagnostic {name} prefix={data[:128]!r}")
    if name == "member_copy.err":
        summaries = []
        count = 0
        with path.open("rb") as report:
            for line in iter(lambda: report.readline(4096), b""):
                if line.startswith(b"SUMMARY: AddressSanitizer:"):
                    count += 1
                    if len(summaries) < 8: summaries.append(line[:256])
        print(f"member-copy diagnostic summary_count={count} summaries={summaries!r}")
        print(f"member-copy diagnostic stderr prefix={data[:4096]!r}")
print("member-copy diagnostic output_matches=" +
      str(filecmp.cmp(work / "member_copy.run", work / "member_copy_grown.expected", shallow=False)))
PYMEMBER
    fail "member Clone C strict zero-leak/output gate failed (exit $member_status)"
fi

# From source this program still takes the AST route on C. That route lacks
# exit retirement for these two buffers, so its leak is listed with its size.
(cd "$ROOT_DIR" && env -u PGY_NATIVE_PIPELINE "$PGY" --emit-c "$WORK_REL/member_copy_grown.pgy" \
    -o "$WORK_REL/member_copy_source.c") >"$WORK_DIR/member_copy_source.log" 2>&1 ||
    fail "source C refused the proved member Clone"
"${PGY_SELFHOST_CLANG:-clang}" -x c -std=c11 -g -O0 -fsanitize=address,undefined \
    -I"$ROOT_DIR/src" -I"$ROOT_DIR/src/runtime" -pthread "$WORK_DIR/member_copy_source.c" \
    -lm -o "$WORK_DIR/member-copy-source-asan.exe" >"$WORK_DIR/member_copy_source.compile.log" 2>&1 ||
    { cat "$WORK_DIR/member_copy_source.compile.log" >&2; fail "member Clone source C did not compile"; }
ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 LSAN_OPTIONS=use_stacks=0:use_registers=0:exitcode=0 \
    timeout 30 "$WORK_DIR/member-copy-source-asan.exe" >"$WORK_DIR/member_copy_source.run" \
    2>"$WORK_DIR/member_copy_source.err" || fail "member Clone source C did not run"
! grep -Eq 'ERROR: AddressSanitizer|runtime error:' "$WORK_DIR/member_copy_source.err" ||
    { cat "$WORK_DIR/member_copy_source.err" >&2; fail "member Clone source C reported a memory error"; }
grep -Fxq 'SUMMARY: AddressSanitizer: 48 byte(s) leaked in 2 allocation(s).' "$WORK_DIR/member_copy_source.err" ||
    { cat "$WORK_DIR/member_copy_source.err" >&2; fail "source C leak differs from the listed 48 bytes in 2 allocations"; }
cmp -s "$WORK_DIR/member_copy_grown.expected" "$WORK_DIR/member_copy_source.run" ||
    fail "member Clone source C output differs from the independent source and copy"

run member_copy_grown llvm
for flag in --emit-c --emit-llvm; do
    extension=c
    [[ "$flag" == --emit-llvm ]] && extension=ll
    refuse pool_text_returned "$flag" "$extension" "$LEAVES"
    refuse pool_text_read_after_destroy "$flag" "$extension" "$DESTROYED"
    refuse element_after_own_release "$flag" "$extension" "$RELEASED"
    refuse map_loan_alias "$flag" "$extension" "$MAPLOAN"
    refuse map_loan_loop "$flag" "$extension" "$MAPLOAN"
    refuse map_loan_remove "$flag" "$extension" "$MAPLOAN"
done
run neighbours c
run neighbours llvm
run map_read_first c
run scalar_member_store c
run scalar_member_store llvm
run array_member_store_grown c
run array_member_store_grown llvm
run field_store_ref_return c
run field_store_ref_return llvm
refuse copy_other_side_changed --emit-llvm ll "$DIRECT"

echo "[$LABEL] PASS landed=3+3+2 refused=12+1 admitted=4x2+1 evidence=$WORK_REL"
