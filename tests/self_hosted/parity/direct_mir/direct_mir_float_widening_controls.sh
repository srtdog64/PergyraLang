#!/usr/bin/env bash
# Compile-only malformed ABI and exact artifact checks for the positive
# floating gate. The caller has already run both native oracles.
set -euo pipefail
ROOT_DIR="$1"; WORK_REL="$2"; DRIVER="$3"
WORK_DIR="$ROOT_DIR/$WORK_REL"
fail() { echo "[direct-mir-float-widening-controls] $*" >&2; exit 1; }

# Verified producers have actual narrow Float calls and independently typed
# Double boundaries. LLVM must really widen an f32 call result, not just a
# contextual literal; the behavioral probe distinguishes the widths.
python3 - "$WORK_DIR/float_widen_probes-direct.ll" "$WORK_DIR/float_widen_probes-direct.c" <<'PYWIDEN'
import re
import sys
from pathlib import Path
llvm = Path(sys.argv[1]).read_text()
c = Path(sys.argv[2]).read_text()
call_results = set(re.findall(r"(%[A-Za-z0-9_.]+) = call float @", llvm))
assert call_results and any("= fpext float " + value + " to double" in llvm for value in call_results)
assert "((double)(" in c
PYWIDEN

# Raw ABI mutation falsifiers deliberately retain the exact independently
# typed input graph. Never run any malformed target.
python3 "$ROOT_DIR/tests/self_hosted/parity/direct_mir/direct_mir_float_widening_forged.py" \
    "$WORK_DIR/float_widen_original.mir.json" "$WORK_DIR/float_widen_probes.mir.json" \
    "$WORK_DIR/widening-forged"
for backend in c llvm; do
    ext=c
    [[ "$backend" != llvm ]] || ext=ll
    for original in original probes; do
        out="$WORK_REL/widening-forged/$original-unchanged.$ext"
        (cd "$ROOT_DIR" && "$DRIVER" "--mir-json-backend=$backend" \
            "$WORK_REL/widening-forged/$original-unchanged.json" -o "$out") \
            >"$ROOT_DIR/$out.log" 2>&1 || fail "unchanged widening MIR refused on $backend"
        cmp -s "$WORK_DIR/float_widen_$original-direct.$ext" "$ROOT_DIR/$out" ||
            fail "unchanged widening MIR artifact drifted on $backend"
    done
    for bad in return-wide-abi-false return-incompatible-abi definition-narrow-abi-conflict return-false-narrow-abi; do
        out="$WORK_REL/widening-forged/$bad.$ext"
        status=0
        (cd "$ROOT_DIR" && "$DRIVER" "--mir-json-backend=$backend" \
            "$WORK_REL/widening-forged/$bad.json" -o "$out") \
            >"$ROOT_DIR/$out.log" 2>&1 || status=$?
        [[ "$status" == 1 && ! -e "$ROOT_DIR/$out" ]] ||
            fail "malformed widening ABI $bad was accepted or crashed on $backend"
        grep -Fq 'CODEGEN ERROR: direct MIR' "$ROOT_DIR/$out.log" ||
            fail "malformed widening ABI $bad refused for an unrelated reason on $backend"
    done
done
