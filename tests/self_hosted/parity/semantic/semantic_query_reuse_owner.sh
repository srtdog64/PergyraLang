#!/usr/bin/env bash
# Same-generation reuse controls for the expression-graph owner index, the
# inout surface readiness, the call identity index, the sealed statement type
# row index, the MIR receipt readiness, the arena subtree ranges, the
# exclusive other-branch test, the constructor field input readiness, the
# release plan call-row index and the parameter node index, read through the
# shared semantic owner probe on C and LLVM: production and verification
# reads equal the per-node scan or parent walk, a forged entry and an in-place
# change are refused only by the replay, grown rows, roots or arenas and
# unsealed indexes are refused, a node shared inside one lane walk falls back,
# a slot with no valid start is replicated, and unordered statement rows,
# non-pre-order arenas and parent cycles are scanned or walked.
set -euo pipefail
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd -P)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
source "$ROOT_DIR/tests/self_hosted/parity/semantic_owner_probe_owner.sh"
pgy_prepend_windows_runtime_paths
LABEL=self-host-semantic-query-reuse
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
pgy_require_runnable_binary_here "$LABEL" "$PGY" || exit 1
fail() { echo "[$LABEL] $*" >&2; exit 1; }
mkdir -p "$ROOT_DIR/.tmp/self_hosted"
WORK="$(mktemp -d "$ROOT_DIR/.tmp/self_hosted/semantic-query-reuse.XXXXXX")"
REL="${WORK#"$ROOT_DIR/"}"
cd "$ROOT_DIR"
INPUTS=(tests/self_hosted/fixtures/semantic_query_reuse_input.pgy
    tests/self_hosted/parity/fixture/inout_owned_string_writeback.pgy)
printf 'true\n' >"$WORK/expected"
runs=0
for backend in c llvm; do
    probe="$WORK/$backend-probe.exe"
    pgy_semantic_owner_probe_install "$ROOT_DIR" "$PGY" "$backend" \
        semantic-query-reuse "$probe" || fail "$backend probe install failed"
    for input in "${INPUTS[@]}"; do
        name="$(basename "$input" .pgy)"
        for mutation in $(seq 0 30); do
            run="$WORK/$backend-$name-$mutation"
            timeout 120 "$probe" "$input" "$mutation" >"$run.raw" 2>"$run.err" ||
                fail "$backend $name mutation $mutation exited $?"
            [[ ! -s "$run.err" ]] || fail "$backend $name mutation $mutation wrote stderr"
            tr -d '\r' <"$run.raw" >"$run.run"
            cmp -s "$WORK/expected" "$run.run" || {
                cat "$run.run" >&2
                fail "$backend $name mutation $mutation verdict differed"
            }
            runs=$((runs + 1))
        done
    done
    if "$probe" "${INPUTS[0]}" 31 >"$WORK/$backend-unknown.raw" 2>&1; then
        fail "$backend accepted an unknown mutation"
    fi
done
echo "[$LABEL] PASS: $runs runs; owner index, inout readiness, call identity index, statement type row index, receipt readiness, subtree ranges, other-branch test, constructor input readiness, call-row index and parameter node index equal the scan or walk, replay-only refusal of forged/mutated reuse, grown rows, roots and arenas and unsealed indexes refused, shared walk falls back, broken slot replicated, unordered rows scan, non-pre-order arena and parent cycle walk; evidence=$REL"
