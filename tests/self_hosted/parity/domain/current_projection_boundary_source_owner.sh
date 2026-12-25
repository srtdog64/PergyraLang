#!/usr/bin/env bash
# Mandatory real diagnostic + installed baseline/current route ratchet.
# Args: probe, candidate driver, exact baseline driver, actual tree-relative
# manifest, tree-relative fresh evidence dir; cwd exact isolated repo tree.
set -euo pipefail
[[ "$#" == 5 ]]
exec python3 tests/self_hosted/parity/domain/current_projection_boundary_source_owner.py "$@"
