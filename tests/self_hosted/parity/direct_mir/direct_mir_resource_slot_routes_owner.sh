#!/usr/bin/env bash
# A resource slot on the general C and LLVM routes. In an expression a slot
# is the address of its container, so an argument kept in order in a
# temporary still names the caller's container
# (direct_mir_scalar_program_c_resource_slot_owner.pgy). A text a slot holds
# is kept, because the runtime frees nothing on Release. A written value has
# the slot's type: a number literal takes its width and any other type is
# refused by the source checks. A slot of a record or an Array, a slot passed
# by value and a statement with slots of two types are refused.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../../../.."
exec bash tests/self_hosted/parity/direct_mir/direct_mir_ownership_cases.sh \
    direct-mir-resource-slot-routes tests/self_hosted/parity/fixture/resource_slot_routes
