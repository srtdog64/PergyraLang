#!/usr/bin/env bash
# Same-generation reuse controls for the expression-graph owner index, the
# inout surface readiness, the call identity index, the sealed statement type
# row index, the MIR receipt readiness, the arena subtree ranges, the
# exclusive other-branch test, the constructor field input readiness, the
# release plan call-row index with its edge rows, the parameter node index and
# the surface order readiness, read through the shared semantic owner probe on
# C and LLVM: production and verification reads equal the per-node scan or
# parent walk, a forged entry and an in-place change are refused only by the
# replay, grown rows, roots or arenas and unsealed indexes are refused, a node
# shared inside one lane walk falls back, a slot with no valid start is
# replicated, unordered statement rows, surfaces, non-pre-order arenas and
# parent cycles are scanned or walked, and named vacant inputs replay with a
# verification readiness and with a walk of every lane.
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
VACANT=tests/self_hosted/parity/fixture/collection_field_lifetime/empty_capture_two_fields_positive.pgy
printf 'true\n' >"$WORK/expected"
runs=0
for backend in c llvm; do
    probe="$WORK/$backend-probe.exe"
    pgy_semantic_owner_probe_install "$ROOT_DIR" "$PGY" "$backend" \
        semantic-query-reuse "$probe" || fail "$backend probe install failed"
    for input in "${INPUTS[@]}"; do
        name="$(basename "$input" .pgy)"
        for mutation in $(seq 0 37); do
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
    run="$WORK/$backend-vacant-38"
    timeout 120 "$probe" "$VACANT" 38 >"$run.raw" 2>"$run.err" ||
        fail "$backend named vacancy mutation 38 exited $?"
    [[ ! -s "$run.err" ]] || fail "$backend named vacancy mutation 38 wrote stderr"
    tr -d '\r' <"$run.raw" >"$run.run"
    cmp -s "$WORK/expected" "$run.run" || {
        cat "$run.run" >&2
        fail "$backend named vacancy mutation 38 verdict differed"
    }
    runs=$((runs + 1))
    if "$probe" "${INPUTS[0]}" 39 >"$WORK/$backend-unknown.raw" 2>&1; then
        fail "$backend accepted an unknown mutation"
    fi
done
echo "[$LABEL] PASS: $runs runs; owner index, inout readiness, call identity index, statement type row index, receipt readiness, subtree ranges, other-branch test, constructor input readiness, call-row index with edge rows, parameter node index and surface order readiness equal the scan or walk, replay-only refusal of forged/mutated reuse, grown rows, roots and arenas and unsealed indexes refused, shared walk falls back, broken slot replicated, unordered rows and surfaces scan, non-pre-order arena and parent cycle walk, named vacancy replays; evidence=$REL"
