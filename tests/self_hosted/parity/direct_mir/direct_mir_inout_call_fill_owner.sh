#!/usr/bin/env bash
# The texts a callee pushes into an inout Array<String> belong to the
# caller's Array (direct_mir_scalar_program_array_string_call_fill_owner.pgy),
# so its exits release them with the buffer. A text the caller lends out of a
# statement keeps the earlier rule.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../../../.."
exec bash tests/self_hosted/parity/direct_mir/direct_mir_ownership_cases.sh \
    direct-mir-inout-call-fill tests/self_hosted/parity/fixture/inout_call_fill
