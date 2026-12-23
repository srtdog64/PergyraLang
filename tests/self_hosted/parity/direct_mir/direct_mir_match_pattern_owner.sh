#!/usr/bin/env bash
# A match reads its patterns the way the native compiler does: a pattern may
# name its enum, list several variants or carry a condition, and the matched
# value may be a call. A condition runs after the pattern matched, so it never
# reads a binding of a failed test. A case with a condition covers nothing.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../../../.."
exec bash tests/self_hosted/parity/direct_mir/direct_mir_forged_cases.sh \
    direct-mir-match-pattern tests/self_hosted/parity/fixture/match_pattern \
    tests/self_hosted/parity/direct_mir/direct_mir_match_pattern_forged.py
