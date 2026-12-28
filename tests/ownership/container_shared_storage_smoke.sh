#!/usr/bin/env bash
# Each read of a value is an independent value
# (docs/semantics/27_ownership_clean.md section 2.1), also when it was read
# from a map, a list or `a ?? b`, when a function leaves it in two places
# the caller keeps, and when a name between the two holders was assigned
# again. It is so for two elements of one container, two parts of one value
# and two arguments of one call. The native compiler admitted these programs
# with one storage behind both holders: a later element write showed through
# the other, and a growth freed what the other still read. An element read,
# changed and stored back at its own place stays admitted. The programs and
# their output are in tests/cases/container_shared_storage/programs.tsv.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
pgy_prepend_windows_runtime_paths
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
LABEL=container-shared-storage
pgy_require_runnable_binary_here "$LABEL" "$PGY"
cd "$ROOT_DIR"
mkdir -p .tmp
WORK="$(mktemp -d .tmp/container-shared-storage.XXXXXX)"
F=tests/cases/container_shared_storage
fail() { echo "[$LABEL] $*; evidence=$WORK" >&2; exit 1; }

runs=0
for backend in ${PGY_TEST_BACKENDS:-c llvm}; do
    [[ "$backend" == c || "$backend" == llvm ]] || fail "unknown backend $backend"
    while IFS=$'\t' read -r name expected native _; do
        [[ -n "$name" && "$name" != \#* ]] || continue
        [[ -f "$F/$name.pgy" && -n "$expected" && -n "$native" ]] || fail "malformed row for $name"
        [[ " $native " == *" $backend "* ]] || continue
        runs=$((runs + 1))
        exe="$WORK/$name.$backend"
        "$PGY" --native-pipeline --backend="$backend" "$F/$name.pgy" -o "$exe" \
            >"$WORK/$name.$backend.out" 2>"$WORK/$name.$backend.err" </dev/null ||
            fail "$name ($backend): safe program refused"
        "$exe" >"$WORK/$name.$backend.run" 2>&1 </dev/null || fail "$name ($backend): exit $?"
        actual="$(tr -d '\r' <"$WORK/$name.$backend.run" | tr '\n' ' ' | sed 's/ *$//')"
        [[ "$actual" == "$expected" ]] ||
            fail "$name ($backend): printed '$actual', expected '$expected'"
    done < <(tr -d '\r' <"$F/programs.tsv")
done
[[ "$runs" -gt 0 ]] || fail "no program ran"
echo "[$LABEL] backends: ${PGY_TEST_BACKENDS:-c llvm}; $runs runs PASS"
