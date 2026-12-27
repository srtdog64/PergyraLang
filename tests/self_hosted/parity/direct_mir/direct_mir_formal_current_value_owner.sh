#!/usr/bin/env bash
# A by-value formal the routine writes is read back with its new value. The
# general C and LLVM routes keep the current value of a written formal in one
# local, set from the formal at entry. A read used to name the formal itself,
# so a field assignment was lost for the reads after it: `pair.right =
# pair.left` stored the caller's value and a loop on the field never ended.
# Each program prints its stdout on both routes under ASan; those marked 1
# also run under LSan. The two marked "refused or" printed the old value and
# may be refused for want of a release proof, but never print it again.
# The write-identity case renames the written local in the MIR to another formal.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
pgy_prepend_windows_runtime_paths

LABEL="direct-mir-formal-current-value"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
WORK_REL=".tmp/self_hosted/direct_mir_formal_current_value"
WORK_DIR="$ROOT_DIR/$WORK_REL"
CC="${PGY_SELFHOST_CC:-gcc}"; CLANG="${PGY_SELFHOST_CLANG:-clang}"; PYTHON="${PYTHON:-python3}"

fail() { echo "[$LABEL] $*" >&2; exit 1; }
pgy_require_runnable_binary_here "$LABEL" "$DRIVER" || exit 1
mkdir -p "$WORK_DIR"
rm -rf "${WORK_DIR:?}"/*

"$CLANG" -g -O0 -fsanitize=address -DPGY_LLVM_ENABLED -D_POSIX_C_SOURCE=200809L -D_XOPEN_SOURCE=700 -D_DEFAULT_SOURCE \
    -std=c11 -pthread -I"$ROOT_DIR/src" -I"$ROOT_DIR/src/runtime" \
    -c "$ROOT_DIR/src/runtime/pgy_runtime_lib.c" -o "$WORK_DIR/runtime.o" 2>"$WORK_DIR/runtime.log" ||
    { cat "$WORK_DIR/runtime.log" >&2; fail "runtime object did not compile"; }

PRELUDE='struct Pair { left: Int; right: Int; }
struct Rows { ids: Array<Int>; ends: Array<Int>; tag: Int; }
struct Hold { kept: Rows; count: Int; }

func Twice(value: Int) -> Int { return value * 2; }
func Sum(ref pair: Pair) -> Int { return pair.left + pair.right; }

func Seed(value: Int) -> Rows {
    let ids: Array<Int> = [value];
    let ends: Array<Int> = [];
    return Rows(ids, ends, value);
}

func Numbers(value: Int) -> Array<Int> {
    var out: Array<Int> = [];
    ArrayPush(out, value);
    ArrayPush(out, value + 1);
    return out;
}'

# produce NAME: the program on stdin after the prelude, and its MIR.
produce() {
    { printf '%s\n' "$PRELUDE"; cat; } >"$WORK_DIR/$1.pgy"
    (cd "$ROOT_DIR" && "$DRIVER" --emit-mir-json-verified "$WORK_REL/$1.pgy" -o "$WORK_REL/$1.mir.json") \
        >"$WORK_DIR/$1.producer.log" 2>&1 ||
        { tail -3 "$WORK_DIR/$1.producer.log" >&2; fail "$1: MIR production failed"; }
}

# runs NAME LEAKS STDOUT [refused]: LEAKS is 1 when the program must also
# free all. With "refused" a route may refuse the program instead.
runs() {
    local name="$1" leaks="$2" may="${4:-}" backend status
    produce "$name"
    printf '%s\n' "$3" >"$WORK_DIR/$name.expected"
    for backend in c llvm; do
        (cd "$ROOT_DIR" && "$DRIVER" "--mir-json-backend=$backend" "$WORK_REL/$name.mir.json" -o "$WORK_REL/$name.$backend") \
            >"$WORK_DIR/$name.$backend.log" 2>&1 ||
            {
                [[ "$may" == refused ]] && grep -q 'CODEGEN ERROR' "$WORK_DIR/$name.$backend.log" && continue
                tail -3 "$WORK_DIR/$name.$backend.log" >&2
                fail "$backend refused $name"
            }
        if [[ "$backend" == c ]]; then
            "$CC" -x c -std=c11 -O0 -g -fsanitize=address,undefined -fno-omit-frame-pointer -D_POSIX_C_SOURCE=200809L \
                -I"$ROOT_DIR/src" -I"$ROOT_DIR/src/runtime" -pthread "$WORK_DIR/$name.c" -o "$WORK_DIR/$name-c.exe" -lm \
                >"$WORK_DIR/$name.c.build" 2>&1 || { cat "$WORK_DIR/$name.c.build" >&2; fail "C of $name did not compile"; }
        else
            sed -E 's/^(define [^{]*\))([^{]*)\{[[:space:]]*$/\1\2 sanitize_address {/' "$WORK_DIR/$name.llvm" >"$WORK_DIR/$name.ll"
            "$CLANG" -g -O0 -fsanitize=address -x ir "$WORK_DIR/$name.ll" -x none "$WORK_DIR/runtime.o" -pthread -lm \
                -o "$WORK_DIR/$name-llvm.exe" >"$WORK_DIR/$name.llvm.build" 2>&1 ||
                { cat "$WORK_DIR/$name.llvm.build" >&2; fail "LLVM of $name did not compile"; }
        fi
        status=0
        ASAN_OPTIONS="detect_leaks=$leaks:halt_on_error=1" LSAN_OPTIONS=use_stacks=0:use_registers=0 \
            "$WORK_DIR/$name-$backend.exe" </dev/null >"$WORK_DIR/$name.$backend.raw" 2>"$WORK_DIR/$name.$backend.err" || status=$?
        [[ "$status" == 0 ]] && ! grep -Eq 'ERROR: (Address|Leak)Sanitizer|runtime error:' "$WORK_DIR/$name.$backend.err" ||
            { cat "$WORK_DIR/$name.$backend.err" >&2; fail "$name: $backend run failed with status $status"; }
        tr -d '\r' <"$WORK_DIR/$name.$backend.raw" | cmp -s "$WORK_DIR/$name.expected" - ||
            { cat "$WORK_DIR/$name.$backend.raw" >&2; fail "$name: $backend printed other output"; }
    done
}

runs field_reads_field 1 $'11 13' <<'PGY'
func Shift(pair: Pair, by: Int) -> Pair {
    pair.left = pair.left + by;
    pair.right = pair.left + pair.right;
    return pair;
}

func Main() -> Void {
    let got: Pair = Shift(Pair(1, 2), 10);
    Log("${got.left} ${got.right}");
}
PGY

runs field_reads_itself 1 $'22 2' <<'PGY'
func Shift(pair: Pair, by: Int) -> Pair {
    pair.left = pair.left + by;
    pair.left = pair.left * 2;
    return pair;
}

func Main() -> Void {
    let got: Pair = Shift(Pair(1, 2), 10);
    Log("${got.left} ${got.right}");
}
PGY

runs field_as_argument 1 $'11 22' <<'PGY'
func Shift(pair: Pair, by: Int) -> Pair {
    pair.left = pair.left + by;
    pair.right = Twice(pair.left);
    return pair;
}

func Main() -> Void {
    let got: Pair = Shift(Pair(1, 2), 10);
    Log("${got.left} ${got.right}");
}
PGY

runs record_as_ref_argument 1 $'11 13' <<'PGY'
func Shift(pair: Pair, by: Int) -> Pair {
    pair.left = pair.left + by;
    pair.right = Sum(pair);
    return pair;
}

func Main() -> Void {
    let got: Pair = Shift(Pair(1, 2), 10);
    Log("${got.left} ${got.right}");
}
PGY

runs field_in_condition 1 $'11 11' <<'PGY'
func Shift(pair: Pair, by: Int) -> Pair {
    pair.left = pair.left + by;
    if pair.left > 10 { pair.right = pair.left; }
    return pair;
}

func Main() -> Void {
    let got: Pair = Shift(Pair(1, 2), 10);
    Log("${got.left} ${got.right}");
}
PGY

runs field_ends_loop 1 $'13 29' <<'PGY'
func Shift(pair: Pair, by: Int) -> Pair {
    while pair.left < by {
        pair.left = pair.left + 4;
        pair.right = pair.right + pair.left;
    }
    return pair;
}

func Main() -> Void {
    let got: Pair = Shift(Pair(1, 2), 10);
    Log("${got.left} ${got.right}");
}
PGY

runs written_in_branch 1 $'7 7' <<'PGY'
func Shift(pair: Pair, by: Int) -> Pair {
    if by > 5 { pair.left = 7; }
    pair.right = pair.left;
    return pair;
}

func Main() -> Void {
    let got: Pair = Shift(Pair(1, 2), 10);
    Log("${got.left} ${got.right}");
}
PGY

runs branch_not_taken 1 $'1 1' <<'PGY'
func Shift(pair: Pair, by: Int) -> Pair {
    if by > 50 { pair.left = 7; }
    pair.right = pair.left;
    return pair;
}

func Main() -> Void {
    let got: Pair = Shift(Pair(1, 2), 10);
    Log("${got.left} ${got.right}");
}
PGY

runs rebound_then_field 1 $'10 21' <<'PGY'
func Shift(pair: Pair, by: Int) -> Pair {
    pair = Pair(by, by + 1);
    pair.right = pair.left + pair.right;
    return pair;
}

func Main() -> Void {
    let got: Pair = Shift(Pair(1, 2), 10);
    Log("${got.left} ${got.right}");
}
PGY

runs stored_after_field_write 0 $'8 1' <<'PGY'
func Store(inout hold: Hold, rows: Rows) -> Void {
    rows.tag = rows.tag + 1;
    hold.kept = rows;
}

func Main() -> Void {
    let rows: Rows = Seed(7);
    var hold: Hold = Hold(Seed(3), 0);
    Store(hold, rows);
    Log("${hold.kept.tag} ${ArrayLength(hold.kept.ids)}");
}
PGY

runs array_rebound_in_branch 0 $'2 2' refused <<'PGY'
func Pick(values: Array<Int>, count: Int) -> Array<Int> {
    if count > 1 { values = Numbers(count); }
    return values;
}

func Main() -> Void {
    let first: Array<Int> = Numbers(3);
    let got: Array<Int> = Pick(first, 2);
    Log("${ArrayLength(got)} ${got[0]}");
}
PGY

runs array_rebound_from_itself 0 $'3 3' refused <<'PGY'
func Longer(values: Array<Int>) -> Array<Int> {
    var out: Array<Int> = Clone(values);
    ArrayPush(out, 9);
    return out;
}

func Pick(values: Array<Int>, count: Int) -> Array<Int> {
    if count > 1 { values = Longer(values); }
    return values;
}

func Main() -> Void {
    let first: Array<Int> = Numbers(3);
    let got: Array<Int> = Pick(first, 2);
    Log("${ArrayLength(got)} ${got[0]}");
}
PGY

# A write whose MIR names another formal's local than its target expression.
produce two_formals <<'PGY'
func Shift(pair: Pair, other: Pair) -> Pair {
    pair.left = 5;
    other.left = 6;
    return pair;
}

func Main() -> Void {
    let got: Pair = Shift(Pair(1, 2), Pair(3, 4));
    Log("${got.left} ${got.right}");
}
PGY
"$PYTHON" - "$WORK_DIR/two_formals.mir.json" "$WORK_DIR/renamed.mir.json" <<'PY'
import json, sys
mir = json.load(open(sys.argv[1], encoding="utf-8"))
shift = next(r for r in mir["routines"] if r["name"] == "Shift")
first, second, last = shift["blocks"][0]["instructions"]
assert (first["result"], second["arg0"]) == ("pair.1", "other")
second.update(result="pair.2", arg0="pair", uses=["pair.1"])
last["uses"] = ["pair.2"]
json.dump(mir, open(sys.argv[2], "w", encoding="utf-8"), separators=(",", ":"))
PY
for backend in c llvm; do
    if (cd "$ROOT_DIR" && "$DRIVER" "--mir-json-backend=$backend" "$WORK_REL/renamed.mir.json" -o "$WORK_REL/renamed.$backend") \
        >"$WORK_DIR/renamed.$backend.log" 2>&1; then
        fail "$backend accepted a write to another formal's local"
    fi
    grep -q 'CODEGEN ERROR' "$WORK_DIR/renamed.$backend.log" || fail "$backend stopped without a refusal"
done

# An indexed store reads two different formals at the same instruction.
# Leave the declarations, expression graphs and first lane intact.
runs formal_lanes 1 71 <<'PGY'
func PutAt(inout items: Array<Int>, position: Int, payload: Int) -> Int {
    ArrayPush(items, 1);
    items[position] = payload;
    return items[position];
}
func Main() -> Int {
    var items: Array<Int> = [3];
    Print(ToString(PutAt(items, 0, 7)));
    Log(ToString(items[1]));
    return 0;
}
PGY
"$PYTHON" - "$WORK_DIR" <<'PY'
import json
import sys
from pathlib import Path

work = Path(sys.argv[1])
mir = json.loads((work / "formal_lanes.mir.json").read_bytes())
put, = (r for r in mir["routines"] if r["name"] == "PutAt")
main, = (r for r in mir["routines"] if r["name"] == "Main")
owner, foreign = put["source_syntax_id"], main["source_syntax_id"]
if owner == foreign or min(owner, foreign) <= 0:
    raise ValueError("expected two distinct routine owners")
params = put["params"]
if [p["name"] for p in params] != ["items", "position", "payload"]:
    raise ValueError("unexpected formals")
ins, = (i for b in put["blocks"] for i in b["instructions"]
        if i.get("expr0_local_refs") and i.get("expr1_local_refs"))
def occurrence(lane):
    refs = ins[f"expr{lane}_local_refs"]
    graph = ins[f"expr{lane}_graph"]["nodes"]
    row, = (r for r in refs if r["ref"] in (f"parameter:{owner}:1", f"parameter:{owner}:2"))
    leaf = graph[row["node"]]
    ordinal = leaf["binding_ordinal"]
    if (leaf["binding_kind"] != "formal_parameter" or ordinal not in (1, 2)
            or leaf["binding_syntax_id"] != params[ordinal]["source_syntax_id"]
            or row["ref"] != f"parameter:{owner}:{ordinal}"):
        raise ValueError("expected an exact formal reference")
    return row, ordinal

first, left = occurrence(0)
second, right = occurrence(1)
if left == right:
    raise ValueError("expected two different formals")
rows = ins["expr1_local_refs"]
def emit(tag, refs):
    if refs:
        ins["expr1_local_refs"] = refs
    else:
        del ins["expr1_local_refs"]
    (work / f"{tag}.mir.json").write_text(json.dumps(mir, separators=(",", ":")), encoding="utf-8")

def replaced(identity):
    return [dict(r, ref=identity) if r is second else r for r in rows]

emit("cross", replaced(first["ref"]))
emit("foreign", replaced(f"parameter:{foreign}:{right}"))
emit("duplicate", [*rows, second])
emit("missing", [r for r in rows if r is not second])
PY
for tag in missing cross foreign duplicate; do
    for backend in c llvm; do
        log="$WORK_DIR/$tag.$backend.log"
        status=0
        (cd "$ROOT_DIR" && "$DRIVER" "--mir-json-backend=$backend" "$WORK_REL/$tag.mir.json" -o "$WORK_REL/$tag.$backend") \
            >"$log" 2>&1 || status=$?
        [[ "$status" == 1 && ! -e "$WORK_DIR/$tag.$backend" ]] &&
            grep -Eq '^CODEGEN ERROR:.*stage=formal-wire-identity([^[:alnum:]_-]|$)' "$log" ||
            { tail -3 "$log" >&2; fail "$backend: wrong outcome for second-lane $tag"; }
    done
done

echo "[$LABEL] 11 programs read the new value under ASan on C and LLVM, 2 do or are refused, 1 renamed write and 4 invalid second-lane references refused: PASS"
