#!/usr/bin/env bash
# `value is Type`, Duration literals, an Int value returned as a Long and a
# method called by its function name (`Box_Value(box)`) on the general C and
# LLVM routes, printing what native prints. The default C route has to take the
# same emitter for a type test or a Duration: its round trip has neither.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../../../.."
LABEL=direct-mir-type-and-duration
CASES=tests/self_hosted/parity/fixture/type_and_duration
bash tests/self_hosted/parity/direct_mir/direct_mir_ownership_cases.sh "$LABEL" "$CASES"

source tests/pgy_binary_path_helpers.sh
pgy_prepend_windows_runtime_paths
fail() { echo "[$LABEL] $*" >&2; exit 1; }
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$PWD/bin/pgy}")"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$PWD/bin/pgy-self-driver}")"
pgy_require_runnable_binary_here "$LABEL" "$PGY" || exit 1
WORK=.tmp/self_hosted/type_and_duration_default_c
rm -rf "$WORK"; mkdir -p "$WORK"
for name in duration_in_a_record duration_literals duration_past_int type_of_scalars type_test_runs_its_value; do
    env -u PGY_NATIVE_PIPELINE PGY_SELF_DRIVER_BIN="$DRIVER" "$PGY" "$CASES/$name.pgy" \
        --backend=c -o "$WORK/$name.exe" >"$WORK/$name.log" 2>&1 ||
        { cat "$WORK/$name.log" >&2; fail "default C refused $name"; }
    sed -n '1s,^// prints ,,p' "$CASES/$name.pgy" | tr -d '\r' | tr '|' '\n' >"$WORK/$name.expected"
    timeout 20 "$WORK/$name.exe" | tr -d '\r' >"$WORK/$name.out" || fail "default C $name did not finish"
    diff "$WORK/$name.expected" "$WORK/$name.out" >&2 || fail "default C $name printed other output"
done
echo "[$LABEL] default C runs the five programs with a type test or a Duration: PASS"
