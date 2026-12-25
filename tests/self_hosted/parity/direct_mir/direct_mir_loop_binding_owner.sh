#!/usr/bin/env bash
# The variable of a `for` loop has a type like any other name, so a generic
# call, or a match on one of its members, reads that type in the loop body.
# Outside the loop the name means nothing and the program is refused.
# The storage a loop iterates may have no name of its own: a literal, a call
# result or a member.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../../../.."
bash tests/self_hosted/parity/direct_mir/direct_mir_ownership_cases.sh \
    direct-mir-loop-binding tests/self_hosted/parity/fixture/loop_binding
exec bash tests/self_hosted/parity/direct_mir/direct_mir_signed_range_owner.sh
