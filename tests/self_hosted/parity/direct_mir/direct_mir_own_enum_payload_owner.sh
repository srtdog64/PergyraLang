#!/usr/bin/env bash
# An `own` payload enum releases what it holds only when every call gives it
# new storage and nothing outside the callee names that storage
# (owned_payload_enum_taking_owner.pgy). A payload that is a literal, a named
# local's text, or text the callee hands out is read and never released.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../../../.."
exec bash tests/self_hosted/parity/direct_mir/direct_mir_ownership_cases.sh \
    direct-mir-own-enum-payload tests/self_hosted/parity/fixture/own_enum_payload
