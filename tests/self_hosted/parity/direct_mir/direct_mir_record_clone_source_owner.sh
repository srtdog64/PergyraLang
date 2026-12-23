#!/usr/bin/env bash
# `Clone` of a record value on the general C and LLVM routes. The copy reads
# its source once per field; a source that is not a place (a call, a
# constructor, an unwrapped call result) is computed once before the reads
# (direct_mir_scalar_program_c_shared_value_owner.pgy).
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../../../.."
exec bash tests/self_hosted/parity/direct_mir/direct_mir_ownership_cases.sh \
    direct-mir-record-clone-source tests/self_hosted/parity/fixture/record_clone_source
