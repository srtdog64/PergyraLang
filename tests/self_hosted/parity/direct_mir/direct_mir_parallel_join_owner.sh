#!/usr/bin/env bash
# The body of a parallel join runs on the worker pool, once for every index of
# its range, and the join ends when all runs have. A run writes only the
# elements at its own index and channels; everything else it takes is shared.
# A join over an array it reads stops when a written array is the same storage.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../../../.."
exec bash tests/self_hosted/parity/direct_mir/direct_mir_forged_cases.sh \
    direct-mir-parallel-join tests/self_hosted/parity/fixture/parallel_join \
    tests/self_hosted/parity/direct_mir/direct_mir_parallel_join_forged.py
