#!/usr/bin/env bash
# A write at a place that an index leads to (rows[i].field, rows[i].items[k]):
# each index runs once, outermost first, and is checked before the store; a
# value read out of the element earlier keeps its own storage; and a write
# into an Array that another name still reads is refused when Clone has no
# whole copy of it (mir_assignment_place_owner.pgy,
# ast_collection_exclusive_element_write_copy_owner.pgy). An Array of records
# is not released yet: the bytes each program leaves are that Array's.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../../../.."
exec bash tests/self_hosted/parity/direct_mir/direct_mir_ownership_cases.sh \
    direct-mir-nested-place tests/self_hosted/parity/fixture/nested_place
