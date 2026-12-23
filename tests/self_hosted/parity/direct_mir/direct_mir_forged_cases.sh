#!/usr/bin/env bash
# direct_mir_forged_cases.sh LABEL DIRECTORY FORGED_ROWS_SCRIPT
# Runs the programs of DIRECTORY (direct_mir_ownership_cases.sh), then gives
# the MIR of each program that prints something to the script, which changes
# one row at a time (direct_mir_forged_rows.py).
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../../../.."
LABEL="${1:?label}"; CASES="${2:?case directory}"; FORGED="${3:?forged rows script}"
bash tests/self_hosted/parity/direct_mir/direct_mir_ownership_cases.sh "$LABEL" "$CASES"
source tests/pgy_binary_path_helpers.sh
pgy_prepend_windows_runtime_paths
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$PWD/bin/pgy-self-driver}")"
names=()
for path in "$CASES"/*.pgy; do
    grep -q '^// prints ' "$path" || continue
    name="${path##*/}"; names+=("${name%.pgy}")
done
PYTHONDONTWRITEBYTECODE=1 python3 -B "$FORGED" "$DRIVER" ".tmp/self_hosted/${LABEL//-/_}" "${names[@]}"
