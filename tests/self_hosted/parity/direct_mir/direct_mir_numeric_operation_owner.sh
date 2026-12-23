#!/usr/bin/env bash
# Int, Long and Float operations of the general route: ordered Long
# comparison, Abs, Min, Max and Clamp of each width, and a cast to the
# operand's own type. An enum variant named where an Int is asked for is its
# ordinal. Clamp of mixed widths and any Double cast are refused, as native
# refuses the cast.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../../../.."
exec bash tests/self_hosted/parity/direct_mir/direct_mir_ownership_cases.sh \
    direct-mir-numeric-operation tests/self_hosted/parity/fixture/numeric_operation
