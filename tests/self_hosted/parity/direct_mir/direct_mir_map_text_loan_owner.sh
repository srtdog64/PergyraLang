#!/usr/bin/env bash
# A text `MapGet` reads belongs to the map (owned_storage_holder_owner.pgy):
# the map, or the record that holds it, is not released at an exit or a loop
# pass while a returned text, a local or a callee's result may name that text
# (owned_held_release_owner.pgy). A place declared below the map in the same
# pass keeps nothing for the next one. In the programs with a `leaves` line
# the text outlives its map, which then stays.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../../../.."
exec bash tests/self_hosted/parity/direct_mir/direct_mir_ownership_cases.sh \
    direct-mir-map-text-loan tests/self_hosted/parity/fixture/map_text_loan
