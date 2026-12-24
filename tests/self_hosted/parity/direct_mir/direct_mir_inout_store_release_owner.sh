#!/usr/bin/env bash
# A callee may leave static text, another owner's storage, or storage two
# places take in an inout formal (owned_formal_store_owner.pgy). Its caller's
# release withholds that member. The driver before this rule freed it, and 42
# of these programs ended in a double free or a free of static text. An owned
# set or pop that would reach a withheld text is refused, and so is a String
# result that may be another owner's text. A result that may be static text
# runs: its release skips the literals.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../../../.."
exec bash tests/self_hosted/parity/direct_mir/direct_mir_ownership_cases.sh \
    direct-mir-inout-store-release tests/self_hosted/parity/fixture/inout_store_release
