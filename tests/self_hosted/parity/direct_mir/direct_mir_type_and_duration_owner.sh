#!/usr/bin/env bash
# `value is Type`, Duration literals, an Int value returned as a Long and a
# method called by its function name (`Box_Value(box)`) on the general C and
# LLVM routes, printing what native prints.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../../../.."
exec bash tests/self_hosted/parity/direct_mir/direct_mir_ownership_cases.sh \
    direct-mir-type-and-duration tests/self_hosted/parity/fixture/type_and_duration
