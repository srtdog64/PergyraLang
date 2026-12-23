#!/usr/bin/env bash
# Shapes the compiler's own source uses that stopped it on its general route:
# - moved_member_push_: a copying push into an Array<String> that was moved
#   out of an `inout` member and is stored back. The Array owns its elements,
#   so the push copies the text, also one read from a `ref` record.
# - beside_: a plain value read from the storage an `inout` argument of the
#   same call changes. It is its own copy, so no Clone lands on it. A value
#   with storage still takes one, and a `ref` or a map is refused.
# - map_: a HashMap local that is assigned again on some paths.
# - taken_: a new Array handed to a record constructor whose record another
#   routine then grows. From the constructor on only the record holds the
#   Array. The record's release frees it where one owner is proved, and
#   nothing frees it elsewhere (the listed leaks). A use of the Array after
#   the constructor is refused, and so is a constructor on one branch only.
# - record_, stdin_: a Long record field, and ReadStdin, which the installed
#   driver's debug session calls.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../../../.."
exec bash tests/self_hosted/parity/direct_mir/direct_mir_ownership_cases.sh \
    direct-mir-compiler-source-shape tests/self_hosted/parity/fixture/compiler_source_shape
