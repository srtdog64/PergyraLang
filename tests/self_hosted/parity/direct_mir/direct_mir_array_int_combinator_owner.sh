#!/usr/bin/env bash
# ArrayMap and ArrayFilter over Array<Int> on the general direct-MIR route.
# The receiver is a local or parameter Array<Int>, the callback a declared
# Int routine, and the call runs the registry's generated helper
# (array-int.map / array-int.filter). This gate checks that:
# - the programs run as native C prints them on --mir-json-backend=c (ASan,
#   LeakSanitizer for the program whose arrays all live in a routine) and
#   on --mir-json-backend=llvm;
# - a receiver that is itself a fresh result has no releasing owner and is
#   refused on both backends;
# - MIR whose ArrayMap callback names a Bool routine, or whose ArrayMap call
#   is renamed ArrayFilter over the same Int callback, is refused on both
#   backends and publishes nothing.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
source "$ROOT_DIR/tests/self_hosted/parity/emitted_c_runtime_header_owner.sh"
source "$ROOT_DIR/tests/self_hosted/parity/linked_runtime_compile_profile_owner.sh"
pgy_selfhost_select_linked_runtime_compile_profile
pgy_prepend_windows_runtime_paths

LABEL="self-host-direct-mir-array-int-combinator"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
CC="${PGY_SELFHOST_CC:-gcc}"
CLANG="${PGY_SELFHOST_CLANG:-clang}"
PYTHON_BIN="${PYTHON_BIN:-$(command -v python3 || command -v python || true)}"
WORK_REL=".tmp/self_hosted/direct_mir_array_int_combinator"
WORK_DIR="$ROOT_DIR/$WORK_REL"

fail() { echo "[$LABEL] $*" >&2; exit 1; }
pgy_require_runnable_binary_here "$LABEL" "$DRIVER" || exit 1
pgy_require_runnable_binary_here "$LABEL" "$PGY" || exit 1
command -v "$CC" >/dev/null 2>&1 || fail "missing C compiler: $CC"
command -v "$CLANG" >/dev/null 2>&1 || fail "missing LLVM compiler: $CLANG"
[[ -n "$PYTHON_BIN" ]] || fail "python is required"

mkdir -p "$WORK_DIR"
rm -rf "${WORK_DIR:?}"/*
runtime_object="$WORK_DIR/pgy-runtime-lib.o"
"$CLANG" "${PGY_SELFHOST_RUNTIME_C_COMPILE_FLAGS[@]}" \
    -I"$ROOT_DIR/src" -I"$ROOT_DIR/src/runtime" \
    -c "$ROOT_DIR/src/runtime/pgy_runtime_lib.c" -o "$runtime_object" \
    >"$WORK_DIR/runtime.out" 2>"$WORK_DIR/runtime.err" || {
        cat "$WORK_DIR/runtime.err" >&2; fail "LLVM runtime object did not compile"; }

produce() {
    local name="$1" source="$2"
    (cd "$ROOT_DIR" && "$DRIVER" --emit-mir-json-verified "$source" -o "$WORK_REL/$name.mir.json") \
        >"$WORK_DIR/$name.producer.out" 2>"$WORK_DIR/$name.producer.err" || {
            cat "$WORK_DIR/$name.producer.err" >&2; fail "$name: MIR production failed"; }
}

project() {
    local name="$1" backend="$2" mir_rel="$3" output_rel="$4"
    (cd "$ROOT_DIR" && "$DRIVER" "--mir-json-backend=$backend" "$mir_rel" -o "$output_rel") \
        >"$WORK_DIR/$name.$backend.out" 2>"$WORK_DIR/$name.$backend.err"
}

refused() {
    local name="$1" mir_rel="$2" what="$3" backend
    for backend in c llvm; do
        if project "$name" "$backend" "$mir_rel" "$WORK_REL/$name.$backend"; then
            fail "$backend admitted $what"
        fi
        [[ ! -e "$ROOT_DIR/$WORK_REL/$name.$backend" ]] || fail "$backend published $what"
        grep -aq 'direct MIR scalar' "$WORK_DIR/$name.$backend.out" "$WORK_DIR/$name.$backend.err" || {
            cat "$WORK_DIR/$name.$backend.out" "$WORK_DIR/$name.$backend.err" >&2
            fail "$backend refused $what before the general route"; }
    done
}

# name|source|leak check on C
PROGRAMS=(
    "combinators|tests/self_hosted/fixtures/direct_mir_array_int_combinators.pgy|1"
    "map_filter_sort|tests/cases/backend_compare/llvm_array_map_filter_sort/main.pgy|0"
)
for row in "${PROGRAMS[@]}"; do
    IFS='|' read -r name source leaks <<<"$row"
    produce "$name" "$source"
    (cd "$ROOT_DIR" && "$PGY" "$source" --native-pipeline --backend=c -o "$WORK_REL/$name.native.exe") \
        >"$WORK_DIR/$name.native.out" 2>&1 ||
        { cat "$WORK_DIR/$name.native.out" >&2; fail "$name: native compile failed"; }
    "$WORK_DIR/$name.native.exe" | tr -d '\r' >"$WORK_DIR/$name.expected"
    [[ -s "$WORK_DIR/$name.expected" ]] || fail "$name: native printed nothing"
    for backend in c llvm; do
        project "$name" "$backend" "$WORK_REL/$name.mir.json" "$WORK_REL/$name.$backend" || {
            cat "$WORK_DIR/$name.$backend.out" "$WORK_DIR/$name.$backend.err" >&2
            fail "$name: $backend projection refused"; }
        bin="$WORK_DIR/$name-$backend.exe"
        asan_options=detect_leaks=0:halt_on_error=1
        if [[ "$backend" == c ]]; then
            command=("$CC" -x c -std=c11 -fsanitize=address,undefined -fno-omit-frame-pointer "$ROOT_DIR/$WORK_REL/$name.c")
            if pgy_selfhost_emitted_c_uses_runtime_headers "$ROOT_DIR/$WORK_REL/$name.c"; then
                command+=("-I$ROOT_DIR/src" "-I$ROOT_DIR/src/runtime" -pthread)
            fi
            "${command[@]}" -lm -o "$bin" 2>"$WORK_DIR/$name.c.compile.err" ||
                { cat "$WORK_DIR/$name.c.compile.err" >&2; fail "$name: C artifact did not compile"; }
            [[ "$leaks" == 1 ]] && asan_options=detect_leaks=1:halt_on_error=1
        else
            "$CLANG" -x ir "$ROOT_DIR/$WORK_REL/$name.llvm" -x none "$runtime_object" -pthread -lm \
                -o "$bin" 2>"$WORK_DIR/$name.llvm.compile.err" ||
                { cat "$WORK_DIR/$name.llvm.compile.err" >&2; fail "$name: LLVM artifact did not compile"; }
        fi
        ASAN_OPTIONS="$asan_options" "$bin" 2>"$WORK_DIR/$name.$backend.run.err" |
            tr -d '\r' >"$WORK_DIR/$name.$backend.run" ||
            { cat "$WORK_DIR/$name.$backend.run.err" >&2; fail "$name: $backend run failed"; }
        cmp -s "$WORK_DIR/$name.expected" "$WORK_DIR/$name.$backend.run" || {
            diff "$WORK_DIR/$name.expected" "$WORK_DIR/$name.$backend.run" >&2 || true
            fail "$name: $backend output differs from native"; }
    done
done

produce temporary tests/self_hosted/fixtures/direct_mir_array_int_combinator_temporary_receiver_refused.pgy
refused temporary "$WORK_REL/temporary.mir.json" "an ArrayMap over a fresh ArrayFilter result"

for mutation in callback-type callee-swap; do
    "$PYTHON_BIN" - "$WORK_DIR/combinators.mir.json" "$mutation" "$WORK_DIR/$mutation.mir.json" <<'PY'
import json, sys
document = json.load(open(sys.argv[1], encoding="utf-8"))
mutation = sys.argv[2]
MODULUS = 268435456

def hash_int(value, number):
    return (value * 131 + number + 2) % MODULUS

def hash_text(value, text):
    data = text.encode("utf-8")
    out = (value * 131 + len(data)) % MODULUS
    for byte in data:
        out = (out * 131 + byte) % MODULUS
    return out

def graph_digest(graph):
    value = hash_int(hash_int(71, graph["root"]), len(graph["nodes"]))
    for node in graph["nodes"]:
        for key in ("kind", "text", "call_target_kind", "call_target_name"):
            value = hash_text(value, node[key])
        value = hash_int(value, node["runtime_call_abi_id"])
        value = hash_int(value, -1 if node["left"] is None else node["left"])
        value = hash_int(value, -1 if node["right"] is None else node["right"])
    return 1073741824 + value

run = [r for r in document["routines"] if r["name"] == "Run"]
if len(run) != 1:
    raise SystemExit("fixture has no single Run")
graphs = [(i, i["expr0_graph"]) for b in run[0]["blocks"] for i in b["instructions"]
          if i.get("expr0_graph")]
target = [(i, g) for i, g in graphs if i.get("expr0") == "ArrayMap(numbers, Triple)"]
odd = [n for _, g in graphs for n in g["nodes"]
       if n["kind"] == "leaf" and n["text"] == "IsOdd" and n["binding_kind"] == "declared_callable"]
if len(target) != 1 or not odd or graph_digest(target[0][1]) != target[0][1]["digest"]:
    raise SystemExit("Run has no single resealable ArrayMap(numbers, Triple) and IsOdd callback")
instruction, graph = target[0]
if mutation == "callback-type":
    old, new = "Triple", "IsOdd"
    leaf = [n for n in graph["nodes"] if n["kind"] == "leaf" and n["text"] == old]
    if len(leaf) != 1:
        raise SystemExit("ArrayMap has no single Triple callback leaf")
    leaf[0]["binding_syntax_id"] = odd[0]["binding_syntax_id"]
else:
    old, new = "ArrayMap", "ArrayFilter"
for node in graph["nodes"]:
    node["text"] = node["text"].replace(old, new)
    if node["call_target_name"] == old:
        node["call_target_name"] = new
instruction["expr0"] = instruction["expr0"].replace(old, new)
graph["digest"] = graph_digest(graph)
json.dump(document, open(sys.argv[3], "w", encoding="utf-8"), separators=(",", ":"))
PY
    refused "$mutation" "$WORK_REL/$mutation.mir.json" "the $mutation mutation"
done

echo "[$LABEL] PASS: ${#PROGRAMS[@]} ArrayMap/ArrayFilter programs equal to native on C (ASan, one under LeakSanitizer) and LLVM; a temporary receiver and 2 forged MIR calls refused on both backends"
