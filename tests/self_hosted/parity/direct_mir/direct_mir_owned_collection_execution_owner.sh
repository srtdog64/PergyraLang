#!/usr/bin/env bash
# Native stage-0 typed MIR -> Pergyra admission only. Never emit/run malformed MIR.
# The probe is the `identity` program of the shared semantic owner probe build
# (docs/truth/decisions/2026-11-11_semantic_owner_probes_merge_into_one_build.md),
# run in its `owned-collection` and `signature-projection` modes; run this gate
# through `make self-host-direct-mir-owned-collection-execution-test-smoke`.
set -Eeuo pipefail
if [[ -n "${SOURCE_PROBE_DIR:-}" || -n "${PGY_COLLECTION_EFFECT_PROBE_DIR:-}" ]]; then
    echo '[direct-owned-collection] source analyzer reuse does not identify this distinct MIR admission target' >&2
    exit 2
fi
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd -P)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
source "$ROOT_DIR/tests/self_hosted/parity/semantic_owner_probe_owner.sh"
pgy_prepend_windows_runtime_paths
PYTHON="${PYTHON_BIN:-python3}"
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
pgy_require_runnable_binary_here direct-owned-collection "$PGY"
cd "$ROOT_DIR"
mkdir -p .tmp/self_hosted
WORK="$(mktemp -d .tmp/self_hosted/direct-owned-collection.XXXXXX)"
trap 'status=$?; echo "[direct-owned-collection] failed line=$LINENO status=$status receipt=$WORK" >&2; printf "[direct-owned-collection] backend=%s case=%s mode=%s type_mode=%s\n" "${backend:-not-started}" "${case_name:-not-started}" "${mode:-not-started}" "${type_mode:-not-started}" >&2' ERR
PROBE=tests/self_hosted/parity/fixture/identity_cell_receiver_probe.pgy
MUTATOR=tests/self_hosted/parity/direct_mir/direct_mir_owned_collection_execution_mutations.py
REFUSAL_PROTOCOL=tests/self_hosted/parity/direct_mir/direct_mir_owned_collection_refusal_protocol.sh
source "$REFUSAL_PROTOCOL"
owned_collection_refusal_selftest "$WORK"
TYPE_MUTATOR=tests/self_hosted/parity/direct_mir/direct_mir_semantic_type_projection_mutations.py
FIXTURES=tests/self_hosted/parity/fixture/collection_field_lifetime
cases=(live retired clone balanced_loop fresh_loop_live branch_unborn)
modes=(flip-final delete-drop duplicate-drop receiptless-second-drop wrong-receipt-op wrong-receipt-root wrong-receipt-source missing-declaration wrong-declaration wrong-declaration-role duplicate-definition wrong-producer wrong-operand-type)
# Accepted presentations of the retired control: semantic type spelling, and a
# typed drop without its receipt (the operation carries every receipt field).
positive_modes=(compact-semantic-types spaced-semantic-types receiptless-drop)
modes+=(malformed-type-angle malformed-type-comma unknown-source-type unknown-map-value-type coherent-wrong-key-type coherent-wrong-value-type wrong-key-argument wrong-value-argument wrong-call-arity wrong-call-identity)
sha256sum "$PGY" >"$WORK/native.sha256"
find src/self_hosted -name '*.pgy' -type f -print | LC_ALL=C sort | xargs sha256sum >"$WORK/source.sha256"
sha256sum "$PROBE" "$MUTATOR" "$REFUSAL_PROTOCOL" "$TYPE_MUTATOR" "${BASH_SOURCE[0]}" >"$WORK/inputs.sha256"
# The seventh input owns a projection-only target. Its unsupported HashMap
# routine route is not presented as a passing whole-program GraphPlan.
for case_name in "${cases[@]}" parameter_return; do
    fixture="$FIXTURES/direct_owned_collection_${case_name}_positive.pgy"
    sha256sum "$fixture" >>"$WORK/inputs.sha256"
    timeout 120 "$PGY" --native-pipeline --mir-json "$fixture" >"$WORK/$case_name.json" 2>"$WORK/$case_name.native.err"
    sha256sum "$WORK/$case_name.json" >>"$WORK/typed-inputs.sha256"
done
for backend in c llvm; do
    probe="$(pgy_semantic_owner_probe_binary "$ROOT_DIR" "$PGY" "$backend" identity)"
    sha256sum "$probe" >>"$WORK/probes.sha256"
    printf '#!/usr/bin/env bash\nexec %q "$1" signature-projection\n' "$probe" >"$WORK/$backend-type-probe"
    printf '#!/usr/bin/env bash\nexec %q "$1" owned-collection\n' "$probe" >"$WORK/$backend-probe"
    chmod +x "$WORK/$backend-type-probe" "$WORK/$backend-probe"
    timeout 30 "$WORK/$backend-type-probe" "$WORK/parameter_return.json" >"$WORK/$backend-type.baseline" 2>"$WORK/$backend-type.baseline.err"
    [[ "$(tr -d '\r\n' <"$WORK/$backend-type.baseline")" == true && ! -s "$WORK/$backend-type.baseline.err" ]]
    for type_mode in unknown-return parameter-abi-mismatch signature-mismatch; do
        timeout 30 "$WORK/$backend-type-probe" "$WORK/parameter_return.json" >"$WORK/$backend-$type_mode.baseline" 2>"$WORK/$backend-$type_mode.baseline.err"
        [[ "$(tr -d '\r\n' <"$WORK/$backend-$type_mode.baseline")" == true && ! -s "$WORK/$backend-$type_mode.baseline.err" ]]
        "$PYTHON" "$TYPE_MUTATOR" "$WORK/parameter_return.json" "$type_mode" "$WORK/$type_mode.json"
        timeout 30 "$WORK/$backend-type-probe" "$WORK/$type_mode.json" >"$WORK/$backend-$type_mode.run" 2>"$WORK/$backend-$type_mode.err"
        [[ "$(tr -d '\r\n' <"$WORK/$backend-$type_mode.run")" == false && ! -s "$WORK/$backend-$type_mode.err" ]]
    done
    for case_name in "${cases[@]}"; do
        timeout 30 "$WORK/$backend-probe" "$WORK/$case_name.json" >"$WORK/$backend-$case_name.run" 2>"$WORK/$backend-$case_name.err"
        [[ "$(tr -d '\r\n' <"$WORK/$backend-$case_name.run")" == true && ! -s "$WORK/$backend-$case_name.err" ]]
    done
    for mode in "${positive_modes[@]}"; do
        timeout 30 "$WORK/$backend-probe" "$WORK/retired.json" >"$WORK/$backend-$mode.baseline" 2>"$WORK/$backend-$mode.baseline.err"
        [[ "$(tr -d '\r\n' <"$WORK/$backend-$mode.baseline")" == true && ! -s "$WORK/$backend-$mode.baseline.err" ]]
        "$PYTHON" "$MUTATOR" "$WORK/retired.json" "$mode" "$WORK/$mode.json"
        timeout 30 "$WORK/$backend-probe" "$WORK/$mode.json" >"$WORK/$backend-$mode.run" 2>"$WORK/$backend-$mode.err"
        [[ "$(tr -d '\r\n' <"$WORK/$backend-$mode.run")" == true && ! -s "$WORK/$backend-$mode.err" ]]
    done
    for mode in "${modes[@]}"; do
        control=retired
        # A real baseline must pass immediately before each malformed check.
        timeout 30 "$WORK/$backend-probe" "$WORK/$control.json" >"$WORK/$backend-$mode.baseline" 2>"$WORK/$backend-$mode.baseline.err"
        [[ "$(tr -d '\r\n' <"$WORK/$backend-$mode.baseline")" == true && ! -s "$WORK/$backend-$mode.baseline.err" ]]
        "$PYTHON" "$MUTATOR" "$WORK/$control.json" "$mode" "$WORK/$mode.json"
        status=0
        timeout 30 "$WORK/$backend-probe" "$WORK/$mode.json" >"$WORK/$backend-$mode.run" 2>"$WORK/$backend-$mode.err" || status=$?
        owned_collection_refusal_ready "$mode" "$status" "$WORK/$backend-$mode.run" "$WORK/$backend-$mode.err"
        if [[ "$mode" == flip-final ]]; then
            timeout 30 "$WORK/$backend-probe" "$WORK/live.json" >"$WORK/$backend-$mode-live.baseline" 2>"$WORK/$backend-$mode-live.baseline.err"
            [[ "$(tr -d '\r\n' <"$WORK/$backend-$mode-live.baseline")" == true && ! -s "$WORK/$backend-$mode-live.baseline.err" ]]
            "$PYTHON" "$MUTATOR" "$WORK/live.json" "$mode" "$WORK/$mode-live.json"
            status=0
            timeout 30 "$WORK/$backend-probe" "$WORK/$mode-live.json" >"$WORK/$backend-$mode-live.run" 2>"$WORK/$backend-$mode-live.err" || status=$?
            owned_collection_refusal_ready flip-final-live "$status" "$WORK/$backend-$mode-live.run" "$WORK/$backend-$mode-live.err"
        fi
    done
done
for manifest in native source inputs probes typed-inputs; do sha256sum --quiet -c "$WORK/$manifest.sha256"; done
echo "[direct-owned-collection] stage-0 validation-only 6 fullgraph controls + 3 accepted presentations + 23 faults; separate signature/parameter projection 1 control + 3 faults per backend PASS; $WORK"
