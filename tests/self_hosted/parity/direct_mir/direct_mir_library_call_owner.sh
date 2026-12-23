#!/usr/bin/env bash
# A builtin that is one runtime library function over scalar values: text
# windows, short text spellings, file handles, the clock and character codes
# (direct_mir_scalar_program_library_call_owner.pgy). Its arguments run left
# to right, and a text result belongs to the caller. A call of the wrong
# arity or argument type is refused.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../../../.."
exec bash tests/self_hosted/parity/direct_mir/direct_mir_ownership_cases.sh \
    direct-mir-library-call tests/self_hosted/parity/fixture/library_call
