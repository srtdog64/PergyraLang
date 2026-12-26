#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
pgy_prepend_windows_runtime_paths
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
pgy_require_runnable_binary_here hashmap-owned-string-provenance "$PGY"
cd "$ROOT_DIR"

WORK="$(mktemp -d .tmp/hashmap-owned-string-provenance.XXXXXX)"
for name in borrowed_string_array_deep_drop map_keys_shallow_copy map_keys_double_drop; do
    status=0
    expected_code=PGY_SEM_BORROW_ESCAPE
    if [[ "$name" != borrowed_string_array_deep_drop ]]; then
        expected_code=PGY_SEM_MOVE_FROM_RELEASED
    fi
    "$PGY" --native-pipeline --mir-json --error-format=json \
        "tests/concept_semantics/hashmap/$name.pgy" \
        >"$WORK/$name.out" 2>"$WORK/$name.err" || status=$?
    if [[ "$status" != 1 ]] || grep -Fq '"pgy.mir.v1"' "$WORK/$name.out" ||
        ! grep -Fq "$expected_code" "$WORK/$name.out" "$WORK/$name.err"; then
        echo "[hashmap-owned-string-provenance] missing refusal: $name (status $status)" >&2
        exit 1
    fi
done

"$PGY" --native-pipeline --mir-json --error-format=json \
    tests/concept_semantics/hashmap/map_keys_owned_drop_valid.pgy \
    >"$WORK/valid.out" 2>"$WORK/valid.err"
grep -Fq '"pgy.mir.v1"' "$WORK/valid.out"
[[ ! -s "$WORK/valid.err" ]]

# A mutation of a snapshot must own its operands and keep the same receiver
# through deep retirement. Check the emitted facts, including on pop.
for op in push set pop; do
    "$PGY" --native-pipeline --mir-json --error-format=json \
        "tests/concept_semantics/hashmap/map_keys_shallow_$op.pgy" \
        >"$WORK/$op.json" 2>"$WORK/$op.err"
    [[ ! -s "$WORK/$op.err" ]]
    "${PYTHON_BIN:-python3}" - "$WORK/$op.json" "$op" <<'PYTHON'
import json, sys
with open(sys.argv[1], encoding="utf-8") as src:
    program = json.load(src)
main, = [r for r in program["routines"] if r["name"] == "Main"]
steps = [i for b in main["blocks"] for i in b["instructions"]]
receipt, = [i["collection_ownership_receipt"] for i in steps if i.get("collection_ownership_receipt")]
drops = [i["collection_cleanup"] for i in steps if i.get("collection_cleanup")]
if receipt["kind"] != "owned-string-" + sys.argv[2] or [
    d["binding_syntax_id"] for d in drops if d["kind"] == 2
] != [receipt["receiver_binding_syntax_id"]]:
    raise SystemExit(f"snapshot mutation/retirement mismatch: {receipt}, {drops}")
PYTHON
done
echo "[hashmap-owned-string-provenance] borrowed drop, move and double-drop refusals + owned mutation and drop PASS"
