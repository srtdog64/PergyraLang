#!/usr/bin/env bash
# `Option<T>` and `Result<T, E>` whose layout no compiler ABI row fixes are
# tagged values with two variants, laid out like a declared enum
# (direct_mir_scalar_program_tagged_wrapper_type_owner.pgy). The right side of
# `??` runs only when the option is empty. A MIR row that disagrees with the
# type it names is refused on both routes.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../../../.."
exec bash tests/self_hosted/parity/direct_mir/direct_mir_forged_cases.sh \
    direct-mir-tagged-value tests/self_hosted/parity/fixture/tagged_value \
    tests/self_hosted/parity/direct_mir/direct_mir_tagged_value_forged.py
