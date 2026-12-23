#!/usr/bin/env bash
# `let x = F()?;` reaches the MIR as a held wrapper, a test, a return and a
# read (src/self_hosted/mir/try_materialization_owner.pgy). The exit is a
# return like any other, so it writes `inout` values back and releases what
# the function owns. A `?` anywhere else is refused before the MIR exists.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../../../.."
exec bash tests/self_hosted/parity/direct_mir/direct_mir_ownership_cases.sh \
    direct-mir-try-operator tests/self_hosted/parity/fixture/try_operator
