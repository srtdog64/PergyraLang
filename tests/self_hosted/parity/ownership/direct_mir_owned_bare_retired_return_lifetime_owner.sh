#!/usr/bin/env bash
# Branch returns transfer the callee's Array. A copied push operand ends at
# the call. Cleanup follows the reached exit even when the result is the same.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
pgy_prepend_windows_runtime_paths
LABEL="self-host-owned-bare-retired-return-lifetime"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
CC="${PGY_SELFHOST_CC:-gcc}"
CLANG="${PGY_SELFHOST_CLANG:-clang}"
SOURCE="tests/self_hosted/fixtures/direct_mir_owned_array_string_bare_retired_return.pgy"
fail() { echo "[$LABEL] $*" >&2; exit 1; }
pgy_require_runnable_binary_here "$LABEL" "$DRIVER" || exit 1
for command_name in "$CC" "$CLANG" python3 timeout cmp; do
    command -v "$command_name" >/dev/null 2>&1 || fail "missing $command_name"
done
mkdir -p "$ROOT_DIR/.tmp/self_hosted"
WORK_DIR="$(mktemp -d "$ROOT_DIR/.tmp/self_hosted/owned_bare_retired_return.XXXXXX")"
WORK_REL="${WORK_DIR#"$ROOT_DIR"/}"
cd "$ROOT_DIR"
"$DRIVER" --emit-mir-json-verified "$SOURCE" -o "$WORK_REL/program.mir.json" \
    >"$WORK_DIR/producer.log" 2>&1 || fail "source-to-MIR refused"
cat >"$WORK_DIR/live-exit.pgy" <<'PGY'
func Count(skip: Bool) -> Int {
    var names: Array<String> = [];
    ArrayPushOwnedString(names, "entry");
    if skip { return 0; }
    let result: Int = ArrayLength(names);
    ArrayDropOwnedStrings(names);
    return result;
}
func Main() -> Int {
    Log(Count(true));
    Log(Count(false));
    return 0;
}
PGY
"$DRIVER" --emit-mir-json-verified "$WORK_REL/live-exit.pgy" -o "$WORK_REL/live-exit.mir.json" \
    >"$WORK_DIR/live-exit.producer.log" 2>&1 || fail "live exit no longer reaches CFG replay"
cat >"$WORK_DIR/field-publication.pgy" <<'PGY'
struct NameTable { names: Array<String>; }
func Publish(inout table: NameTable, publish: Bool) -> Bool {
    var next: Array<String> = [];
    ArrayPushOwnedString(next, "new");
    if !publish {
        ArrayDropOwnedStrings(next);
        return false;
    }
    table.names = next;
    return false;
}
func Main() -> Int {
    var unchanged: NameTable = NameTable(["still borrowed"]);
    Log(Publish(unchanged, false));
    Log(unchanged.names[0]);
    var table: NameTable = NameTable(["kept"]);
    Log(Publish(table, false));
    Log(table.names[0]);
    Log(Publish(table, true));
    Log(table.names[0]);
    Log(Publish(table, true));
    Log(table.names[0]);
    return 0;
}
PGY
"$DRIVER" --emit-mir-json-verified "$WORK_REL/field-publication.pgy" -o "$WORK_REL/field-publication.mir.json" \
    >"$WORK_DIR/field-publication.producer.log" 2>&1 || fail "field publication no longer reaches CFG replay"
cat >"$WORK_DIR/field-replacement.pgy" <<'PGY'
struct Names { values: Array<String>; }
struct Holder { names: Names; }

func Replace(inout holder: Holder, publish: Bool) -> Bool {
    var candidate: Array<String> = [];
    ArrayPushOwnedString(candidate, "new");
    if !publish { return false; }
    holder.names.values = candidate;
    return false;
}

func Forward(inout holder: Holder, publish: Bool) -> Bool {
    return Replace(holder, publish);
}

func Guarded(inout holder: Holder, enabled: Bool, publish: Bool) -> Bool {
    if enabled && !Forward(holder, publish) { return true; }
    return false;
}

func Main() -> Int {
    var holder: Holder = Holder(Names(["kept"]));
    Log(Guarded(holder, false, true));
    Log(holder.names.values[0]);
    Log(Guarded(holder, true, false));
    Log(holder.names.values[0]);
    Log(Guarded(holder, true, true));
    Log(holder.names.values[0]);
    Log(Guarded(holder, true, true));
    Log(holder.names.values[0]);
    return 0;
}
PGY
"$DRIVER" --emit-mir-json-verified "$WORK_REL/field-replacement.pgy" \
    -o "$WORK_REL/field-replacement.mir.json" >"$WORK_DIR/field-replacement.producer.log" 2>&1 ||
    fail "owned field replacement did not reach MIR"
python3 - "$WORK_DIR/live-exit.mir.json" "$WORK_DIR/false-retired-exit.mir.json" <<'PY'
import json
import sys

with open(sys.argv[1], encoding="utf-8") as source:
    program = json.load(source)
routine = next(row for row in program["routines"] if row["name"] == "Count")
[fact] = routine["collection_ownership_facts"]
if fact["origin"] != "empty-literal" or fact["disposition"] != "live":
    raise SystemExit("expected a fresh local still owned at one exit")
fact["disposition"] = "retired"
fact["element_ownership"] = "retired"
with open(sys.argv[2], "w", encoding="utf-8") as output:
    json.dump(program, output)
PY
python3 - "$WORK_DIR/program.mir.json" "$WORK_DIR/forged.mir.json" \
    "$WORK_DIR/missing-result.mir.json" "$WORK_DIR/missing-push.mir.json" \
    "$WORK_DIR/wrong-callee.mir.json" "$WORK_DIR/missing-exit-drop.mir.json" <<'PY'
import json
import sys

document = json.load(open(sys.argv[1], encoding="utf-8"))
build = next(row for row in document["routines"] if row["name"] == "Build")
facts = build["collection_ownership_facts"]
if len(facts) != 1 or facts[0]["origin"] != "empty-literal" or \
        facts[0]["disposition"] != "retired" or \
        facts[0]["element_ownership"] != "retired":
    raise SystemExit("source did not produce the retired return-transfer claim")
forward = next(row for row in document["routines"] if row["name"] == "Forward")
fallback = next(row for row in document["routines"] if row["name"] == "BuildFallback")
forwarded = forward["collection_ownership_facts"]
by_callee = {row["origin_syntax_id"]: row for row in forwarded}
if len(forwarded) != 2 or set(by_callee) != {
    build["source_syntax_id"], fallback["source_syntax_id"]
} or any(
    row["origin"] != "call-result" or
    row["element_ownership"] != "retired" or row["disposition"] != "retired"
    for row in forwarded
):
    raise SystemExit("source did not carry exact result ownership on both branches")
facts[0]["origin"] = "call-result"
json.dump(document, open(sys.argv[2], "w", encoding="utf-8"))
facts[0]["origin"] = "empty-literal"
omitted = forwarded.pop()
forward["collection_ownership_fact_count"] -= 1
json.dump(document, open(sys.argv[3], "w", encoding="utf-8"))
forwarded.append(omitted)
forward["collection_ownership_fact_count"] += 1
grown = by_callee[build["source_syntax_id"]]
grown["origin_syntax_id"] = fallback["source_syntax_id"]
json.dump(document, open(sys.argv[5], "w", encoding="utf-8"))
grown["origin_syntax_id"] = build["source_syntax_id"]
pushes = [
    instruction
    for block in forward["blocks"]
    for instruction in block["instructions"]
    if instruction.get("collection_ownership_receipt") is not None
    and instruction["collection_ownership_receipt"]["kind"] == "owned-string-push"
]
if len(pushes) != 1 or (
    pushes[0]["collection_ownership_receipt"]["receiver_binding_syntax_id"]
    != grown["binding_syntax_id"]
):
    raise SystemExit("source did not tie the branch push to the returned binding")
push_receipt = pushes[0]["collection_ownership_receipt"]
pushes[0]["collection_ownership_receipt"] = None
json.dump(document, open(sys.argv[4], "w", encoding="utf-8"))
pushes[0]["collection_ownership_receipt"] = push_receipt
split = next(row for row in document["routines"] if row["name"] == "RetireOnOneExit")
drop = next(
    instruction
    for block in split["blocks"]
    for instruction in block["instructions"]
    if (instruction.get("collection_ownership_receipt") or {}).get("kind") == "drop"
)
drop["collection_ownership_receipt"] = None
json.dump(document, open(sys.argv[6], "w", encoding="utf-8"))
PY
printf '3\nab\nfixed\nbranch\n1\nfallback\n0\n0\n5\n0\n5\n0\n0\n0\nlive\n' >"$WORK_DIR/program.expected"
printf 'false\nkept\ntrue\nkept\ntrue\nnew\ntrue\nnew\n' >"$WORK_DIR/field-replacement.expected"
printf 'false\nstill borrowed\nfalse\nkept\nfalse\nnew\nfalse\nnew\n' >"$WORK_DIR/field-publication.expected"
"$CLANG" -DPGY_LLVM_ENABLED -Isrc -Isrc/runtime -O0 -g \
    -fsanitize=address -fno-omit-frame-pointer -c src/runtime/pgy_runtime_lib.c \
    -o "$WORK_DIR/runtime.o" >"$WORK_DIR/runtime.compile.log" 2>&1 ||
    fail "LLVM runtime did not compile"
for backend in c llvm; do
    extension=c
    [[ "$backend" != llvm ]] || extension=ll
    for name in program field-replacement field-publication; do
        artifact="$WORK_DIR/$name.$extension"
        executable="$WORK_DIR/$name.$backend.exe"
        "$DRIVER" "--mir-json-backend=$backend" "$WORK_REL/$name.mir.json" \
            -o "$WORK_REL/$name.$extension" >"$WORK_DIR/$name.$backend.project.log" 2>&1 ||
            fail "$backend refused $name"
        [[ -s "$artifact" ]] || fail "$backend emitted no $name artifact"
        if [[ "$backend" == c ]]; then
            "$CC" -x c -std=c11 -O0 -g -fsanitize=address -fno-omit-frame-pointer \
                -Isrc -Isrc/runtime -pthread "$artifact" -lm -o "$executable" \
                >"$WORK_DIR/$name.c.compile.log" 2>&1 || fail "C $name artifact did not compile"
        else
            sed -E 's/^(define [^{]*\))([^{]*)\{[[:space:]]*$/\1\2 sanitize_address {/' \
                "$artifact" >"$WORK_DIR/$name.asan.ll"
            "$CLANG" -x ir -O0 -g -fsanitize=address -fno-omit-frame-pointer \
                "$WORK_DIR/$name.asan.ll" -x none "$WORK_DIR/runtime.o" -pthread -lm \
                -o "$executable" >"$WORK_DIR/$name.llvm.compile.log" 2>&1 ||
                fail "LLVM $name artifact did not compile"
        fi
        ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 timeout 30 "$executable" \
            >"$WORK_DIR/$name.$backend.run" 2>"$WORK_DIR/$name.$backend.sanitizer.log" ||
            fail "$backend $name leaked or failed under ASan/LSan"
        cmp -s "$WORK_DIR/$name.expected" "$WORK_DIR/$name.$backend.run" ||
            fail "$backend $name runtime output drifted"
    done
    if "$DRIVER" "--mir-json-backend=$backend" "$WORK_REL/false-retired-exit.mir.json" \
        -o "$WORK_REL/false-retired-exit.$extension" >"$WORK_DIR/$backend.live-exit.log" 2>&1; then
        fail "$backend accepted an all-exit retirement claim with a live exit"
    fi
    [[ ! -e "$WORK_DIR/false-retired-exit.$extension" ]] || fail "$backend published the false retirement"
    grep -Fq 'stage=collection_ownership_transition' "$WORK_DIR/$backend.live-exit.log" ||
        fail "$backend live exit did not reach ownership replay"
    for invalid in forged missing-result missing-push wrong-callee missing-exit-drop; do
        if "$DRIVER" "--mir-json-backend=$backend" "$WORK_REL/$invalid.mir.json" \
            -o "$WORK_REL/$invalid.$extension" >"$WORK_DIR/$backend.$invalid.log" 2>&1; then
            fail "$backend accepted $invalid result ownership evidence"
        fi
        [[ ! -e "$WORK_DIR/$invalid.$extension" ]] ||
            fail "$backend published an artifact for $invalid evidence"
        grep -Fq 'CODEGEN ERROR:' "$WORK_DIR/$backend.$invalid.log" ||
            fail "$backend lost the $invalid refusal diagnostic"
    done
done
python3 - "$WORK_DIR/program.c" "$WORK_DIR/omitted-retire.c" <<'PY'
from pathlib import Path
import sys

text = Path(sys.argv[1]).read_text()
release = 'pgy_text_release(pgy_owned_push_value);'
if text.count(release) != 1:
    raise SystemExit("expected one fresh push source to retire")
Path(sys.argv[2]).write_text(text.replace(release, '', 1))
PY
"$CC" -x c -std=c11 -O0 -g -fsanitize=address -fno-omit-frame-pointer \
    -Isrc -Isrc/runtime -pthread "$WORK_DIR/omitted-retire.c" -lm \
    -o "$WORK_DIR/omitted-retire.exe" >"$WORK_DIR/mutant.compile.log" 2>&1 ||
    fail "omitted-retire mutant did not compile"
if ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 timeout 30 \
        "$WORK_DIR/omitted-retire.exe" >"$WORK_DIR/mutant.run" \
        2>"$WORK_DIR/mutant.sanitizer.log"; then
    fail "omitted-retire mutant escaped LSan"
fi
grep -Fq 'LeakSanitizer: detected memory leaks' "$WORK_DIR/mutant.sanitizer.log" ||
    fail "mutant failed for a reason other than its leaked source"
echo "[$LABEL] C/LLVM returned cleanup, exit-specific retirement, field replacement, and receipt refusals: PASS"
