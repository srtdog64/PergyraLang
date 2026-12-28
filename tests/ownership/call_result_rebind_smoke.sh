#!/usr/bin/env bash
# `x = F(x)`: the native checker kept what F may have done to the old Array
# as a fact about the new one, and refused the next call that took x. The
# fact now ends at the assignment when F cannot return the Array it was given
# and its result owns its storage. A callee that keeps the Array and returns
# it leaves both holders on one storage and is still refused. A map assigned
# from MapNew takes its types from the target.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
pgy_prepend_windows_runtime_paths
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
LABEL=call-result-rebind
pgy_require_runnable_binary_here "$LABEL" "$PGY"
cd "$ROOT_DIR"
mkdir -p .tmp
WORK="$(mktemp -d .tmp/call-result-rebind.XXXXXX)"
F=tests/cases/call_result_rebind
fail() { echo "[$LABEL] $*; evidence=$WORK" >&2; exit 1; }

# fixture|expected stdout, one line per word
POSITIVES=(
    "replaced_then_passed_valid|3 28"
    "replaced_while_alias_lives_valid|1 7"
    "old_kept_result_fresh_valid|1 6"
    "map_replaced_valid|false 2"
)
REFUSAL='requires preserved array storage'
NEGATIVES=(old_kept_and_returned_invalid)

for backend in ${PGY_TEST_BACKENDS:-c llvm}; do
    [[ "$backend" == c || "$backend" == llvm ]] || fail "unknown backend $backend"
    for entry in "${POSITIVES[@]}"; do
        IFS='|' read -r name expected <<<"$entry"
        exe="$WORK/$name.$backend"
        "$PGY" --native-pipeline --backend="$backend" "$F/$name.pgy" -o "$exe" \
            >"$WORK/$name.$backend.out" 2>"$WORK/$name.$backend.err" ||
            fail "$name ($backend): safe program refused"
        "$exe" >"$WORK/$name.$backend.run" 2>&1 || fail "$name ($backend): exit $?"
        actual="$(tr -d '\r' <"$WORK/$name.$backend.run" | tr '\n' ' ' | sed 's/ *$//')"
        [[ "$actual" == "$expected" ]] ||
            fail "$name ($backend): printed '$actual', expected '$expected'"
    done
    for name in "${NEGATIVES[@]}"; do
        exe="$WORK/$name.$backend"
        status=0
        "$PGY" --native-pipeline --backend="$backend" "$F/$name.pgy" -o "$exe" \
            >"$WORK/$name.$backend.out" 2>"$WORK/$name.$backend.err" || status=$?
        [[ "$status" == 1 && ! -e "$exe" ]] || fail "$name ($backend): exit $status"
        grep -Fq "$REFUSAL" "$WORK/$name.$backend.err" "$WORK/$name.$backend.out" ||
            fail "$name ($backend): refused for another reason"
    done
done
echo "[$LABEL] backends: ${PGY_TEST_BACKENDS:-c llvm}; ${#POSITIVES[@]} admissions and ${#NEGATIVES[@]} refusal each PASS"
