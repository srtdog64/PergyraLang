#!/usr/bin/env bash
# The state of an identity cell (a subject, zone, world or vessel) on the
# general C and LLVM routes: a store reaches a field through any place that
# names the cell, a cell passes through branches and loops, a slot is handed
# to a function or a method, a vessel is copied where it is taken, and a zone
# starts its shared fields from their declared defaults
# (direct_mir_scalar_program_cell_operand_owner.pgy). A MIR row that
# disagrees with the cell it names is refused on both routes.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../../../.."
CASES=tests/self_hosted/parity/fixture/cell_state
bash tests/self_hosted/parity/direct_mir/direct_mir_ownership_cases.sh \
    direct-mir-cell-state "$CASES"
source tests/pgy_binary_path_helpers.sh
pgy_prepend_windows_runtime_paths
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$PWD/bin/pgy-self-driver}")"
names=()
for path in "$CASES"/*.pgy; do
    grep -q '^// prints ' "$path" || continue
    name="${path##*/}"; names+=("${name%.pgy}")
done
PYTHONDONTWRITEBYTECODE=1 python3 -B tests/self_hosted/parity/direct_mir/direct_mir_cell_state_forged.py \
    "$DRIVER" .tmp/self_hosted/direct_mir_cell_state "${names[@]}"
