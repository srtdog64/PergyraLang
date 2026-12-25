#!/usr/bin/env bash
# The shared native C/LLVM semantic probe already has compiler/input/binary
# receipts. No additional full compiler build or historical driver is needed.
set -Eeuo pipefail
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd -P)"
cd "$ROOT_DIR"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
source "$ROOT_DIR/tests/self_hosted/parity/semantic_owner_probe_owner.sh"
pgy_prepend_windows_runtime_paths
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
pgy_require_runnable_binary_here dir-intent-source-receipt "$PGY"
mkdir -p .tmp/self_hosted
WORK="$(mktemp -d .tmp/self_hosted/dir-intent-source-receipt.XXXXXX)"
trap 'echo "dir-intent-source-receipt failed: $WORK" >&2' ERR
printf 'DIR INTENT SOURCE RECEIPT PASS\n' >"$WORK/expected"
while IFS='|' read -r label src domain intents steps terminals; do
    # Actual independent native admission before the source probe runs.
    "$PGY" --native-pipeline --air-json "$src" >"$WORK/$label.air.json" 2>"$WORK/$label.air.err"
    python3 - "$WORK/$label.air.json" "$steps" <<'PY'
import json, sys
with open(sys.argv[1], encoding="utf-8") as stream:
    doc = json.load(stream)
summary = doc["summary"]
assert summary["mir_evidence_collection_started"] and summary["mir_evidence_bound"]
assert summary["mir_evidence_binding_fingerprint"] and summary["drift_count"] == 0
assert len(doc["intents"]) == int(sys.argv[2])
PY
    for backend in c llvm; do
        probe="$WORK/$backend.exe"
        if [[ ! -x "$probe" ]]; then
            pgy_semantic_owner_probe_install "$ROOT_DIR" "$PGY" "$backend" dir-intent-source-receipt "$probe"
        fi
        timeout --signal=TERM --kill-after=2s 30 "$probe" "$src" "$domain" "$intents" "$steps" "$terminals" \
            >"$WORK/$label.$backend.raw" 2>"$WORK/$label.$backend.err"
        test ! -s "$WORK/$label.$backend.err"
        tr -d '\r' <"$WORK/$label.$backend.raw" >"$WORK/$label.$backend.out"
        cmp "$WORK/expected" "$WORK/$label.$backend.out"
    done
done <<'CASES'
ordinary|examples/basic.pgy|0|0|0|0
domain|tests/cases/backend_compare/zone_minimal/main.pgy|1|0|0|0
typed|tests/self_hosted/parity/fixture/intent_typed_outcome_compensation.pgy|1|1|2|3
CASES
echo "dir-intent-source-receipt: both merged probes passed; evidence=$WORK"
