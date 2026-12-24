#!/usr/bin/env bash
# The arms of a `parallel` block run as tasks of the worker pool, and the block
# ends when each has ended. One arm at most changes a name; the others read the
# number it had before the block. A subject only read is lent to every arm, a
# channel is shared, and text, slots and collections are not.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../../../.."
exec bash tests/self_hosted/parity/direct_mir/direct_mir_forged_cases.sh \
    direct-mir-parallel-block tests/self_hosted/parity/fixture/parallel_block \
    tests/self_hosted/parity/direct_mir/direct_mir_parallel_block_forged.py
