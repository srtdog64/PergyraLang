#!/usr/bin/env bash
# An `Option` of a record is the tagged value every other wrapper is: matches,
# reads and calls give the native result, and a value whose MIR names another
# type or carries a layout row is refused on both routes
# (direct_mir_scalar_program_tagged_wrapper_type_owner.pgy).
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../../../.."
exec bash tests/self_hosted/parity/direct_mir/direct_mir_forged_cases.sh \
    direct-mir-option-record tests/self_hosted/parity/fixture/option_record \
    tests/self_hosted/parity/direct_mir/direct_mir_declared_option_forged.py
