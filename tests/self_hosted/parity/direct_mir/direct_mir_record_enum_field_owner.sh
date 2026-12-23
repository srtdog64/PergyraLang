#!/usr/bin/env bash
# A struct or class field may hold an enum with payloads, an Option or a
# Result. The C and LLVM declarations of records and tagged values stand in
# containment order (direct_mir_scalar_program_c_value_type_owner.pgy), so
# either may hold the other. A field type the MIR does not declare, and a
# record that would contain itself, are refused on both routes.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../../../.."
exec bash tests/self_hosted/parity/direct_mir/direct_mir_forged_cases.sh \
    direct-mir-record-enum-field tests/self_hosted/parity/fixture/record_enum_field \
    tests/self_hosted/parity/direct_mir/direct_mir_record_enum_field_forged.py
