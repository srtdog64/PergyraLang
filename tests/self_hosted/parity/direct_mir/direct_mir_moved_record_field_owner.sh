#!/usr/bin/env bash
# `return r.name` for a record local `r` hands the text to the caller, and that
# exit releases every other part of `r`
# (direct_mir_scalar_program_moved_record_field_owner.pgy,
# owned_moved_field_exit_owner.pgy). The programs without a `leaves` line free
# everything. In the ones with a `leaves` line another place keeps the text or
# the record, or no recipe owns the field, so no exit releases that record.
# A deferred body that reads the record is refused.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../../../.."
exec bash tests/self_hosted/parity/direct_mir/direct_mir_ownership_cases.sh \
    direct-mir-moved-record-field tests/self_hosted/parity/fixture/moved_record_field
