#!/usr/bin/env bash
# A callee that only reads its own formal leaves the storage with its caller,
# which releases it at its exits (owned_local_call_carriage_owner.pgy, the
# "own:N" read proof). A callee that hands a text of it out keeps the storage
# unreleased: freeing it would end a text the result still names.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../../../.."
exec bash tests/self_hosted/parity/direct_mir/direct_mir_ownership_cases.sh \
    direct-mir-own-formal-release tests/self_hosted/parity/fixture/own_formal_release
