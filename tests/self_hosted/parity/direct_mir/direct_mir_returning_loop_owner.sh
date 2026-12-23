#!/usr/bin/env bash
# A `while` whose body leaves on every path has no back edge, and one left
# only by `break` has no false successor. The loop summary's header block
# makes each a loop on the C and LLVM routes. A summary that names another
# header or another kind of loop is refused or changes nothing in the artifact.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../../../.."
exec bash tests/self_hosted/parity/direct_mir/direct_mir_forged_cases.sh \
    direct-mir-returning-loop tests/self_hosted/parity/fixture/returning_loop \
    tests/self_hosted/parity/direct_mir/direct_mir_returning_loop_forged.py
