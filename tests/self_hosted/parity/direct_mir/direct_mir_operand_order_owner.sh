#!/usr/bin/env bash
# Operands run left to right on C and LLVM, as native runs them
# (direct_mir_scalar_program_c_operand_order_owner.pgy). Every program makes
# each operand of one operation append to a list and prints what it computed,
# then the list. C may take the operands of a call or an operator in another
# order: gcc -O0 ran 22 of these from right to left before the rule.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../../../.."
exec bash tests/self_hosted/parity/direct_mir/direct_mir_ownership_cases.sh \
    direct-mir-operand-order tests/self_hosted/parity/fixture/operand_order
