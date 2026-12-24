#!/usr/bin/env bash
# A channel is one runtime object that its local owns. The send, receive and
# query calls name it, `select` asks its cases in source order, a sent text is
# copied into the buffer and a received one belongs to the receiver. The buffer
# and the texts left in it are released at the exit of the block.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../../../.."
exec bash tests/self_hosted/parity/direct_mir/direct_mir_forged_cases.sh \
    direct-mir-channel tests/self_hosted/parity/fixture/channel \
    tests/self_hosted/parity/direct_mir/direct_mir_channel_forged.py
