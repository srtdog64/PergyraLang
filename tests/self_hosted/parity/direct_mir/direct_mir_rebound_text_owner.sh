#!/usr/bin/env bash
# A text local bound more than once releases the text it held when it takes the
# next one, and the last text at each exit (owned_text_rebind_owner.pgy,
# owned_local_lifetime_owner.pgy). Every binding must give it new or static
# text, and no use may keep a text beyond its own statement. In the programs
# with a `leaves` line one use may keep it: another name, a record, an Array,
# a cell, a slot, or a call that may return its argument.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../../../.."
exec bash tests/self_hosted/parity/direct_mir/direct_mir_ownership_cases.sh \
    direct-mir-rebound-text tests/self_hosted/parity/fixture/rebound_text
