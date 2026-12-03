#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
pgy_prepend_windows_runtime_paths
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
LABEL=self-host-enum-payload-record-demand
pgy_require_runnable_binary_here "$LABEL" "$DRIVER"
cd "$ROOT_DIR"
mkdir -p .tmp/self_hosted
work="$(mktemp -d .tmp/self_hosted/enum-payload-record.XXXXXX)"
"$DRIVER" --emit-mir-json-verified tests/self_hosted/fixtures/direct_mir_enum_payload_record_demand.pgy -o "$work/source.json"
printf 'outcome.v1\nc\nrefused\n' > "$work/expected"

python3 - "$work/source.json" "$work/wrong-payload.json" <<'PY'
import json
import sys

with open(sys.argv[1], encoding="utf-8") as stream:
    mir = json.load(stream)
case = next(insn for routine in mir["routines"] for block in routine["blocks"]
            for insn in block["instructions"] if insn.get("match_variant") == "Rejected")
assert case["match_binding_types"] == ["PayloadRejection"]
case["match_binding_types"][0] = "PayloadReceipt"
with open(sys.argv[2], "w", encoding="utf-8") as stream:
    json.dump(mir, stream, separators=(",", ":"))
PY

for backend in c llvm; do
    "$DRIVER" "--mir-json-backend=$backend" "$work/source.json" -o "$work/valid.$backend"
    if [[ "$backend" == c ]]; then
        "${PGY_SELFHOST_CC:-gcc}" -x c -std=c11 -I src -I src/runtime \
            "$work/valid.$backend" -pthread -lm -o "$work/$backend.exe"
    else
        "${PGY_SELFHOST_CLANG:-clang}" -x ir "$work/valid.$backend" -o "$work/$backend.exe"
    fi
    "$work/$backend.exe" | tr -d '\r' > "$work/$backend.run"
    cmp "$work/expected" "$work/$backend.run"
    if "$DRIVER" "--mir-json-backend=$backend" "$work/wrong-payload.json" -o "$work/invalid.$backend" \
        > "$work/$backend.refusal" 2>&1; then
        echo "[$LABEL] $backend accepted the wrong nominal payload binding" >&2
        exit 1
    fi
    test ! -e "$work/invalid.$backend"
done
echo "[$LABEL] nested enum record construction and exact payload binding on C/LLVM: PASS"
