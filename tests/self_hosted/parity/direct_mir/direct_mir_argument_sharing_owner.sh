#!/usr/bin/env bash
# Two names of one storage are two values: two arguments of one call, two parts
# of a result, or a holder and the value it was built from. What changes through
# one does not show through the other. The one that changes takes the Clone
# (ast_collection_exclusive_shared_argument_copy_owner.pgy and
# ast_collection_exclusive_place_change_copy_owner.pgy), and where no whole
# Clone exists the program is refused. A Clone given to a callee, or kept in a
# record, is not freed yet, which the `leaves` lines record.
# tests/self_hosted/parity/direct_mir/default_route_native_runtime_parity_owner.sh
# runs the same programs on the default routes.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../../../.."
exec bash tests/self_hosted/parity/direct_mir/direct_mir_ownership_cases.sh \
    direct-mir-argument-sharing tests/self_hosted/parity/fixture/argument_sharing
