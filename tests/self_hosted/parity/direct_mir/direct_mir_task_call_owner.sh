#!/usr/bin/env bash
# A routine started with spawn and the call that awaits it
# (direct_mir_scalar_cfg_program_task_block_owner.pgy). The task takes a copy
# of each String it is given, so its starter may release or rebind the text
# before the await, and an awaited String is storage of the routine that
# awaits. A task that would share an Array, a record or a ref with its
# starter, or give back anything but a number, a Bool or a String, is refused.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../../../.."
exec bash tests/self_hosted/parity/direct_mir/direct_mir_ownership_cases.sh \
    direct-mir-task-call tests/self_hosted/parity/fixture/task_call
