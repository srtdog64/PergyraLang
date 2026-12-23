#!/usr/bin/env bash
# A callable signature is admitted parameter by parameter
# (direct_mir_scalar_program_callable_signature_owner.pgy): any mix of
# parameters a routine may have, with any type it may return. A signature row
# no routine can have is refused on both routes.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../../../.."
exec bash tests/self_hosted/parity/direct_mir/direct_mir_forged_cases.sh \
    direct-mir-callable-signature tests/self_hosted/parity/fixture/callable_signature \
    tests/self_hosted/parity/direct_mir/direct_mir_callable_signature_forged.py
