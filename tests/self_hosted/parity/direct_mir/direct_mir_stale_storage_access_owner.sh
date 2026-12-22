#!/usr/bin/env bash
# Growing an Array or a map can move its backing, and every other name of
# that backing is stale from then on. The general C and LLVM routes follow
# what each name holds (owned_stale_storage_access_owner.pgy) and refuse a
# program that reaches moved storage through a stale name. They also refuse
# to release an element in place once a Slice has lent its text and the text
# was kept without a copy. A program they admit without a proof of one owner
# keeps the storage unreleased.
set -euo pipefail
exec bash "$(dirname "${BASH_SOURCE[0]}")/direct_mir_ownership_cases.sh" \
    direct-mir-stale-storage-access tests/self_hosted/parity/fixture/stale_storage_access
