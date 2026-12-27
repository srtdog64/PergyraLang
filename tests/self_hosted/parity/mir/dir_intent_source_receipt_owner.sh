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
# Capture only controlled stage/fixture labels, never the environment or raw
# shell command text. ERR retains the original failure status.
stage=setup
label=not-started
backend=not-started
trap 'status=$?; printf "status=%s line=%s label=%s backend=%s stage=%s\n" "$status" "$LINENO" "$label" "$backend" "$stage" >>"$WORK/failure.run" || :; echo "dir-intent-source-receipt failed: $WORK" >&2; exit "$status"' ERR
sha256sum "$PGY" >"$WORK/typed-inputs.sha256"
printf 'DIR INTENT SOURCE RECEIPT PASS\n' >"$WORK/expected"
while IFS='|' read -r label src domain intents steps terminals; do
    backend=not-started
    stage=case-receipt
    printf 'source=%s domain=%s intents=%s steps=%s terminals=%s\n' "$src" "$domain" "$intents" "$steps" "$terminals" >"$WORK/$label.case.run"
    sha256sum "$src" >>"$WORK/typed-inputs.sha256"
    # Actual independent native admission before the source probe runs.
    stage=native-air
    "$PGY" --native-pipeline --air-json "$src" >"$WORK/$label.air.json" 2>"$WORK/$label.air.err"
    stage=air-check
    python3 - "$WORK/$label.air.json" "$steps" >"$WORK/$label.air.check.out" 2>"$WORK/$label.air.check.err" <<'PY'
import json, sys
with open(sys.argv[1], encoding="utf-8") as stream:
    doc = json.load(stream)
summary = doc["summary"]
# Narrow typed counts/booleans only; do not include the AIR document or source.
keys = ("mir_evidence_collection_started", "mir_evidence_bound",
        "mir_evidence_binding_fingerprint", "drift_count")
observed = {key: summary.get(key) if type(summary.get(key)) in (int, bool) else None
            for key in keys}
observed["intent_count"] = len(doc["intents"])
observed["expected_intent_count"] = int(sys.argv[2])
print(json.dumps(observed, sort_keys=True), flush=True)
assert summary["mir_evidence_collection_started"] and summary["mir_evidence_bound"]
assert summary["mir_evidence_binding_fingerprint"] and summary["drift_count"] == 0
assert len(doc["intents"]) == int(sys.argv[2])
PY
    for backend in c llvm; do
        probe="$WORK/$backend.exe"
        if [[ ! -x "$probe" ]]; then
            stage=probe-install
            pgy_semantic_owner_probe_install "$ROOT_DIR" "$PGY" "$backend" dir-intent-source-receipt "$probe" \
                >"$WORK/$label.$backend.install.out" 2>"$WORK/$label.$backend.install.err"
        fi
        stage=probe-run
        timeout --signal=TERM --kill-after=2s 30 "$probe" "$src" "$domain" "$intents" "$steps" "$terminals" \
            >"$WORK/$label.$backend.raw" 2>"$WORK/$label.$backend.err"
        stage=probe-stderr
        test ! -s "$WORK/$label.$backend.err"
        stage=probe-normalize
        tr -d '\r' <"$WORK/$label.$backend.raw" >"$WORK/$label.$backend.out"
        stage=probe-output
        cmp "$WORK/expected" "$WORK/$label.$backend.out"
    done
done <<'CASES'
ordinary|examples/basic.pgy|0|0|0|0
domain|tests/cases/backend_compare/zone_minimal/main.pgy|1|0|0|0
typed|tests/self_hosted/parity/fixture/intent_typed_outcome_compensation.pgy|1|1|2|3
CASES
echo "dir-intent-source-receipt: both merged probes passed; evidence=$WORK"
