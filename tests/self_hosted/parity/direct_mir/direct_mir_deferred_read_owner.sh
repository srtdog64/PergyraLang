#!/usr/bin/env bash
# What a deferred body reads
# (direct_mir_scalar_cfg_deferred_body_owner.pgy,
# ast_collection_deferred_use_owner.pgy). The body runs where the routine
# exits, so a local it reads has the value of that place: a later statement
# may rebind it, and a returned value is computed first. A body that reads
# text or an Array which a later statement released, replaced or gave away is
# refused by the source checks, whichever route compiles the program.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../../../.."
exec bash tests/self_hosted/parity/direct_mir/direct_mir_ownership_cases.sh \
    direct-mir-deferred-read tests/self_hosted/parity/fixture/deferred_read
