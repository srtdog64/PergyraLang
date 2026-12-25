#!/usr/bin/env bash
set -Eeuo pipefail
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd -P)"
cd "$ROOT_DIR"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
source "$ROOT_DIR/tests/self_hosted/parity/semantic_owner_probe_owner.sh"
pgy_prepend_windows_runtime_paths
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
pgy_require_runnable_binary_here formal-element-copy-stage1 "$PGY"
mkdir -p .tmp/self_hosted
WORK="$(mktemp -d .tmp/self_hosted/formal-element-copy-stage1.XXXXXX)"
trap 'echo "formal-element-copy-stage1 failed: $WORK" >&2' ERR
F=tests/self_hosted/parity/fixture/formal_element_copy_stage1
O=tests/cases/inout_formal_element_store/constructor_argument_then_set_copied_valid.pgy
for backend in c llvm; do
    pgy_semantic_owner_probe_install "$ROOT_DIR" "$PGY" "$backend" formal-element-copy-stage1 "$WORK/$backend.exe"
    for name in original renamed index1 explicit indexexpr multifield; do
        src="$F/$name.pgy"; want=1; mode=facts
        if [[ "$name" == original ]]; then src="$O"; fi
        if [[ "$name" == explicit ]]; then want=0; fi
        if [[ "$name" == indexexpr || "$name" == multifield ]]; then want=0; mode=outside; fi
        timeout --signal=TERM --kill-after=2s 30 "$WORK/$backend.exe" "$src" "$want" "$mode" \
            >"$WORK/$backend-$name.out" 2>"$WORK/$backend-$name.err"
        test ! -s "$WORK/$backend-$name.err"
        if [[ "$mode" == outside ]]; then
            grep -x 'BODY_REFUSED borrow_boundary_escape' "$WORK/$backend-$name.out"
        elif [[ "$want" == 1 ]]; then
            printf 'COPY_COUNT 1\nCOPY 4 6 0 9 10 5 5 4 5 1 1 3 11 4 13\nEFFECTS 2 2\n' | cmp - "$WORK/$backend-$name.out"
        else
            printf 'COPY_COUNT 0\n' | cmp - "$WORK/$backend-$name.out"
        fi
    done
    for mode in field constructor formal consumer mutation aux ordinal generation duplicate remove-all receipt; do
        timeout --signal=TERM --kill-after=2s 30 "$WORK/$backend.exe" "$O" 1 "$mode" \
            >"$WORK/$backend-$mode.out" 2>"$WORK/$backend-$mode.err"
        test ! -s "$WORK/$backend-$mode.err"
        printf 'COPY_COUNT 1\nCOPY 4 6 0 9 10 5 5 4 5 1 1 3 11 4 13\nEFFECTS 2 2\nMUTATION_REJECTED %s\n' "$mode" | cmp - "$WORK/$backend-$mode.out"
    done
done
echo "formal-element-copy-stage1: both merged probes pass; evidence=$WORK"
