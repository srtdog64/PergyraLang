#!/usr/bin/env bash
# The state of an identity cell (a subject, zone, world or vessel) on the
# general C and LLVM routes: a store reaches a field through any place that
# names the cell, a cell passes through branches and loops, a slot is handed
# to a function or a method, a vessel is copied where it is taken, a field
# holds a number, an enum or a record of such values in place, and a zone
# starts its shared fields from their declared defaults
# (direct_mir_scalar_program_cell_operand_owner.pgy). A MIR row that
# disagrees with the cell it names is refused on both routes.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../../../.."
exec bash tests/self_hosted/parity/direct_mir/direct_mir_forged_cases.sh \
    direct-mir-cell-state tests/self_hosted/parity/fixture/cell_state \
    tests/self_hosted/parity/direct_mir/direct_mir_cell_state_forged.py
