#!/usr/bin/env bash
# A class value and its methods on the general C and LLVM routes. A method
# with `inout self` writes the fields of the caller's value; a record without
# fields is a value of its own type.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../../../.."
exec bash tests/self_hosted/parity/direct_mir/direct_mir_ownership_cases.sh \
    direct-mir-receiver-record tests/self_hosted/parity/fixture/receiver_record
