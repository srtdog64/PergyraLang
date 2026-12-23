#!/usr/bin/env bash
# `Option<T>` and `Result<T, E>` whose layout no compiler ABI row fixes are
# tagged values with two variants, laid out like a declared enum
# (direct_mir_scalar_program_tagged_wrapper_type_owner.pgy). A MIR row that
# disagrees with the type it names is refused on both routes.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../../../.."
CASES=tests/self_hosted/parity/fixture/tagged_value
bash tests/self_hosted/parity/direct_mir/direct_mir_ownership_cases.sh \
    direct-mir-tagged-value "$CASES"
source tests/pgy_binary_path_helpers.sh
pgy_prepend_windows_runtime_paths
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$PWD/bin/pgy-self-driver}")"
names=()
for path in "$CASES"/*.pgy; do
    grep -q '^// prints ' "$path" || continue
    name="${path##*/}"; names+=("${name%.pgy}")
done
PYTHONDONTWRITEBYTECODE=1 python3 -B tests/self_hosted/parity/direct_mir/direct_mir_tagged_value_forged.py \
    "$DRIVER" .tmp/self_hosted/direct_mir_tagged_value "${names[@]}"
