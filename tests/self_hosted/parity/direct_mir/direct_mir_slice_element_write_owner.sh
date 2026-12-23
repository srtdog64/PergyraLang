#!/usr/bin/env bash
# A write through a Slice<Int> local stores into the viewed Array on C and
# LLVM. The C artifact names the write its own slice block defines.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../../../.."
exec bash tests/self_hosted/parity/direct_mir/direct_mir_ownership_cases.sh \
    direct-mir-slice-element-write tests/self_hosted/parity/fixture/slice_element_write
