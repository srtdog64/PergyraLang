#!/usr/bin/env bash
# An `Option` of an enum with payloads is the tagged value every other wrapper
# is, in a local, a call, a record field and a cell field: matches, reads and
# copies give the native result, and a value whose MIR names another type or
# carries a layout row is refused on both routes
# (direct_mir_scalar_program_tagged_copy_plan_owner.pgy). An Array that only a
# payload names is laid out from its canonical row
# (direct_mir_scalar_program_record_field_array_abi_owner.pgy).
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../../../.."
exec bash tests/self_hosted/parity/direct_mir/direct_mir_forged_cases.sh \
    direct-mir-option-enum tests/self_hosted/parity/fixture/option_enum \
    tests/self_hosted/parity/direct_mir/direct_mir_declared_option_forged.py
