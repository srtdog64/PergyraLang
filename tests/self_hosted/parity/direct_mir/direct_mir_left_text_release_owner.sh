#!/usr/bin/env bash
# A callee that neither keeps nor returns a String formal leaves the text with
# its caller (owned_text_formal_retention_owner.pgy). The caller's local then
# keeps its exit release, and a fresh argument without a name is freed after
# the call. The keep_ and return_ programs hand the text to a place that
# outlives the call, so freeing it there would read freed text under ASan.
# The rows_ programs do the same with the Array<String> a routine returns.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../../../.."
exec bash tests/self_hosted/parity/direct_mir/direct_mir_ownership_cases.sh \
    direct-mir-left-text-release tests/self_hosted/parity/fixture/left_text_release
