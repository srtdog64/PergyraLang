#!/usr/bin/env bash
# A callable signature is admitted parameter by parameter
# (direct_mir_scalar_program_callable_signature_owner.pgy): any mix of
# parameters a routine may have, with any type it may return. A signature row
# no routine can have is refused on both routes.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../../../.."
CASES=tests/self_hosted/parity/fixture/callable_signature
bash tests/self_hosted/parity/direct_mir/direct_mir_ownership_cases.sh \
    direct-mir-callable-signature "$CASES"
source tests/pgy_binary_path_helpers.sh
pgy_prepend_windows_runtime_paths
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$PWD/bin/pgy-self-driver}")"
names=()
for path in "$CASES"/*.pgy; do
    grep -q '^// prints ' "$path" || continue
    name="${path##*/}"; names+=("${name%.pgy}")
done
PYTHONDONTWRITEBYTECODE=1 python3 -B tests/self_hosted/parity/direct_mir/direct_mir_callable_signature_forged.py \
    "$DRIVER" .tmp/self_hosted/direct_mir_callable_signature "${names[@]}"
