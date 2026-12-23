#!/usr/bin/env bash
# A routine may take a `ref String` whatever it returns and wherever the text
# goes. The caller frees its argument only when the callee neither keeps nor
# returns it (owned_text_formal_retention_owner.pgy), and a String routine
# that returns the formal by name returns a copy.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../../../.."
exec bash tests/self_hosted/parity/direct_mir/direct_mir_ownership_cases.sh \
    direct-mir-readonly-string-formal tests/self_hosted/parity/fixture/readonly_string_formal
