#!/usr/bin/env bash
set -euo pipefail
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
source "$ROOT_DIR/tests/portable_process_helpers.sh"
pgy_prepend_windows_runtime_paths
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
pgy_require_runnable_binary_here loop-local-collection "$PGY"
mkdir -p "$ROOT_DIR/.tmp"
WORK="$(mktemp -d "$ROOT_DIR/.tmp/loop-local-collection.XXXXXX")"
CASES="$ROOT_DIR/tests/self_hosted/parity/fixture/loop_local_collection_cleanup"
fail() { echo "[loop-local-collection] $*; evidence: $WORK" >&2; exit 1; }
# A checked independent String clone does not keep its source backing live.
pgy_run_with_timeout 45 "$WORK/indexed_clone.mir.json" "$WORK/indexed_clone.mir.err" \
    "$PGY" --native-pipeline --mir-json \
    "$(pgy_path_for_compiler "$PGY" "${CASES}_indexed_clone.pgy")" || fail "indexed clone MIR"
python3 - "$WORK/indexed_clone.mir.json" <<'PY_MIR' || fail "indexed clone cleanup missing"
import json, sys
with open(sys.argv[1], encoding="utf-8") as source:
    mir = json.load(source)
assert mir["schema"] == "pgy.mir.v1"
rows = [release for r in mir["routines"] if r.get("name") == "Main"
        for release in r["value_release_plan"]["releases"] if release["value"] == "items.1"]
assert len(rows) == 1
assert rows[0]["binding_syntax_id"] and rows[0]["type"] == "Array<String>" and rows[0]["target"] is None
PY_MIR
# The C function may keep the storage, so no plan may release it.
pgy_run_with_timeout 45 "$WORK/join_shadow.mir.json" "$WORK/join_shadow.mir.err" \
    "$PGY" --native-pipeline --mir-json \
    "$(pgy_path_for_compiler "$PGY" "${CASES}_join_shadow_invalid.pgy")" || fail "join shadow MIR"
python3 - "$WORK/join_shadow.mir.json" <<'PY_MIR' || fail "storage a C function may keep is released"
import json, sys
with open(sys.argv[1], encoding="utf-8") as source:
    mir = json.load(source)
bodies = {r["name"]: r for r in mir["routines"]}
for name in ("Join", "Main"):
    assert not (bodies[name].get("value_release_plan") or {}).get("releases")
    assert not any((i.get("collection_cleanup") or {}).get("kind") for b in bodies[name]["blocks"]
                   for i in b["instructions"] if i["kind"] == "cleanup")
PY_MIR
for backend in ${PGY_TEST_BACKENDS:-c llvm}; do
    [[ "$backend" == c || "$backend" == llvm ]] || fail "unknown backend $backend"
    for name in positive explicit sanitized declared indexed nominal join join_shadow_restored indexed_clone \
        escaped deferred indexed_escape nominal_mutation map_keys; do
        artifact="$WORK/$name.$backend.exe"
        pgy_run_with_timeout 45 "$WORK/$name.$backend.build.out" "$WORK/$name.$backend.build.err" \
            "$PGY" --native-pipeline "--backend=$backend" \
            "$(pgy_path_for_compiler "$PGY" "${CASES}_$name.pgy")" \
            -o "$(pgy_path_for_compiler "$PGY" "$artifact")" || fail "$name/$backend compile"
        pgy_run_with_timeout 10 "$WORK/$name.$backend.out" "$WORK/$name.$backend.err" \
            "$artifact" || fail "$name/$backend execution"
        [[ ! -s "$WORK/$name.$backend.err" ]] || fail "$name/$backend stderr"
        actual="$(tr -d '\r\n' < "$WORK/$name.$backend.out")"
        expected=1026
        [[ "$name" != explicit ]] || expected=3
        [[ "$name" != sanitized ]] || expected=ok
        [[ "$name" != declared ]] || expected=9
        [[ "$name" != indexed ]] || expected=row0row1row2
        [[ "$name" != indexed_clone ]] || expected=first77
        [[ "$name" != nominal ]] || expected=3
        [[ "$name" != nominal_mutation ]] || expected=6
        [[ "$name" != map_keys ]] || expected=12
        [[ "$name" != join ]] || expected=xxxx
        [[ "$name" != escaped ]] || expected=x
        [[ "$name" != deferred ]] || expected=1
        [[ "$name" != indexed_escape ]] || expected=row2
        [[ "$name" != join_shadow_restored ]] || expected=""
        [[ "$actual" == "$expected" ]] || fail "$name/$backend output $actual"
    done
done
echo "[loop-local-collection] PASS: builtin/declared reads, restored inout shadow, borrowed/owned, read-only and changed nominal carriers, continue/break/return, nested loops and explicit drops; what leaves the loop is copied or handed on; storage a C function may keep has no release; evidence: $WORK"
