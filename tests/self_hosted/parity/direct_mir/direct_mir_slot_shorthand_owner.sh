#!/usr/bin/env bash
# A slot declared with a value, assigned, or named where a value is read is the
# slot that ClaimSlot, Write and Read spell out, and a `pin` block reads and
# writes its slot through the view it names. A written value has the type of
# the slot. A view that leaves its block, a second view beside a write view and
# a body that names the pinned slot are refused, as native refuses them.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../../../.."
exec bash tests/self_hosted/parity/direct_mir/direct_mir_ownership_cases.sh \
    direct-mir-slot-shorthand tests/self_hosted/parity/fixture/slot_shorthand
