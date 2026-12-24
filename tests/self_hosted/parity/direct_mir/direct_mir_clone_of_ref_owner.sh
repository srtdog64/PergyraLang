#!/usr/bin/env bash
# `Clone` of a `ref` record or collection, returned, bound, assigned or kept
# in another value (ast_collection_member_capture_site_owner.pgy). The copy
# holds no storage of its argument: each program grows the original or the
# copy afterwards and prints the other. A `ref` value that leaves without a
# copy on some path is refused.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../../../.."
exec bash tests/self_hosted/parity/direct_mir/direct_mir_ownership_cases.sh \
    direct-mir-clone-of-ref tests/self_hosted/parity/fixture/clone_of_ref
