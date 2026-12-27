#!/usr/bin/env bash
# The canonical entrypoint must fit in a single installed-driver process.
# Each producer gets the full-MIR process owner's existing 14 GiB / 30 min
# budget. A source request must never replay a saved MIR file on failure.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../../../.."
driver="${PGY_SELF_DRIVER_BIN:-bin/pgy-self-driver}"
src=src/self_hosted/compiler/driver
boundary=tests/self_hosted/parity/mir/full_mir_phase_process_owner.py
mkdir -p .tmp/self_hosted
out="$(mktemp -d .tmp/self_hosted/installed-source.XXXXXXXX)"
timer="$(type -P gtime || type -P time)" || {
    echo "[installed-source] GNU time is required" >&2
    exit 1
}
echo "[installed-source] $out"
sha256sum "$driver"

# Only the bootstrap root needs the explicit full-fixpoint observation.
status=0
timeout -k 5 30 "$driver" --emit-mir-json-verified "$src/driver_bootstrap_main.pgy" \
    -o "$out/unobserved.json" >"$out/refusal.log" 2>&1 || status=$?
if [[ $status != 1 || -e "$out/unobserved.json" ]] ||
    ! grep -Fxq 'full driver MIR production requires pressure observation' "$out/refusal.log"; then
    cat "$out/refusal.log" >&2
    echo "[installed-source] missing bootstrap pressure refusal (exit $status)" >&2
    exit 1
fi

run_source_request() {
    local target=$1
    shift
    local receipt="$out/$target.process.json"
    "$timer" -f "[installed-source] $target wall=%e peak_kib=%M" \
        python3 "$boundary" --receipt "$receipt" -- "$driver" "$@"
    python3 "$boundary" --validate-receipt "$receipt"
    test -s "$out/driver.$target"
    sha256sum "$out/driver.$target"
}

run_source_request c --emit-c-artifact-verified "$src/driver_rung2_main.pgy" "$out/driver.c"
gcc -std=c11 -Isrc -Isrc/runtime -pthread -fsyntax-only "$out/driver.c"
run_source_request ll --emit-source-llvm-ir-verified "$src/driver_rung2_main.pgy" -o "$out/driver.ll"
opt -passes=verify -disable-output "$out/driver.ll"
echo '[installed-source] C and LLVM verified'
