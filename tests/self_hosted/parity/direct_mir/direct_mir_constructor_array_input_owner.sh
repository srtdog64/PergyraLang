#!/usr/bin/env bash
# An Array<String> given to a record whose callee pushes a text it owns
# (ast_collection_constructor_inline_literal_owner.pgy). An empty literal and
# one whose every element is a fresh text run, also through a constructor held
# in a field. On the general route the constructor ends the local's
# generation (owned_constructor_handoff_lifetime_owner.pgy). A literal with a
# static, borrowed, named or lent element, and a local used after the
# hand-over, are refused.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../../../.."
exec bash tests/self_hosted/parity/direct_mir/direct_mir_ownership_cases.sh \
    direct-mir-constructor-array-input tests/self_hosted/parity/fixture/constructor_array_input
