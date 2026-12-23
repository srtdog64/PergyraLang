#!/usr/bin/env bash
# A class value and its methods on the general C and LLVM routes. A method
# writes the scalar fields of its own copy of the receiver and the caller's
# value stays as it was; a record without fields is a value of its own type.
# A method that writes a text field of its copy is refused.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../../../.."
exec bash tests/self_hosted/parity/direct_mir/direct_mir_ownership_cases.sh \
    direct-mir-receiver-record tests/self_hosted/parity/fixture/receiver_record
