#!/usr/bin/env bash
# Every text literal of a program lives in one static object, and a text release
# skips an address inside it (direct_mir_scalar_program_static_text_owner.pgy).
# So a text or a record field that is a literal on one path and new text on
# another is released like any other. In the programs with a `leaves` line
# another place keeps the text, or no recipe owns the record. A record local
# that is bound again and an allocator left without its finish are refused.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../../../.."
exec bash tests/self_hosted/parity/direct_mir/direct_mir_ownership_cases.sh \
    direct-mir-static-text tests/self_hosted/parity/fixture/static_text
