#!/usr/bin/env bash
# `Option` and `Result` types with a compiler ABI row: a match or a read of one
# gives the native result, and a value whose MIR carries another row than the
# producer's is refused on both routes
# (direct_mir_scalar_program_wrapper_abi_receipt_owner.pgy).
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../../../.."
exec bash tests/self_hosted/parity/direct_mir/direct_mir_forged_cases.sh \
    direct-mir-rowed-wrapper tests/self_hosted/parity/fixture/rowed_wrapper \
    tests/self_hosted/parity/direct_mir/direct_mir_rowed_wrapper_forged.py
