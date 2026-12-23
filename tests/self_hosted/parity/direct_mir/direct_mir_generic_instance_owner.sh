#!/usr/bin/env bash
# Each use of a generic function is compiled once per set of type arguments.
# Its parameters and values take the physical layout the MIR producer gives
# the same type in an ordinary function
# (direct_mir_canonical_abi_row_owner.pgy). A MIR row that disagrees with the
# type arguments of a call is refused on both routes.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../../../.."
exec bash tests/self_hosted/parity/direct_mir/direct_mir_forged_cases.sh \
    direct-mir-generic-instance tests/self_hosted/parity/fixture/generic_instance \
    tests/self_hosted/parity/direct_mir/direct_mir_generic_instance_forged.py
