#!/usr/bin/env bash
# A local array, or the array of a local record, pushed, popped, written or
# lent to an `inout` callee in a routine with a `defer`
# (ast_collection_unshared_local_owner.pgy). A deferred body runs at the exit,
# so written order proves nothing there: the change is admitted when no other
# name can hold the buffer at any point. A buffer another value keeps, one a
# deferred body changes after it was returned, and one it reads after it was
# dropped are refused.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../../../.."
exec bash tests/self_hosted/parity/direct_mir/direct_mir_ownership_cases.sh \
    direct-mir-deferred-change tests/self_hosted/parity/fixture/deferred_change
