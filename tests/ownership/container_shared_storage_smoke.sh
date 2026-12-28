#!/usr/bin/env bash
# Each read of a value is an independent value
# (docs/semantics/27_ownership_clean.md section 2.1), also when it was read
# from a map, a list or `a ?? b`, when a function leaves it in two places
# the caller keeps, and when a name between the two holders was assigned
# again. It is so for two elements of one container, two parts of one value
# and two arguments of one call. The native compiler admitted these programs
# with one storage behind both holders: a later element write showed through
# the other, and a growth freed what the other still read. An element read,
# changed and stored back at its own place stays admitted.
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

# fixture|expected stdout, one line per word|backends when not all
CASES=(
    "map_value_read_then_grown_valid|1 1 5"
    "list_value_read_then_changed_valid|1 9"
    "stored_in_map_and_returned_valid|1 5"
    "stored_in_field_and_returned_valid|4 9"
    "one_value_in_two_places_valid|2 3"
    "clone_beside_its_parts_valid|1 8 1 4"
    "coalesced_value_changed_valid|1 9"
    "middle_holder_replaced_valid|1 3 4 5"
    "new_value_holds_old_storage_valid|1 2"
    "fields_exchanged_valid|2 1 1"
    "inout_storage_in_result_valid|2 2 9"
    # LLVM does not store into an element of an element yet.
    "array_elements_independent_valid|1 2 3 45 66|c"
    "nested_parts_independent_valid|11 12 13 14 15"
    "element_put_back_valid|51 15 4 89 87"
    "replaced_element_keeps_copies_valid|511 516 511 521 115 59"
    "argument_read_before_later_change_valid|27 2 215 219 287"
    "none_argument_before_a_call_valid|3 4 7"
    "arguments_share_a_field_valid|221 2 291"
    "members_shared_with_inout_place_valid|1 1 82 1"
    # LLVM has no layout for a Result that holds an Array yet.
    "result_value_read_then_changed_valid|1 1 7|c"
)

for backend in ${PGY_TEST_BACKENDS:-c llvm}; do
    [[ "$backend" == c || "$backend" == llvm ]] || fail "unknown backend $backend"
    for entry in "${CASES[@]}"; do
        IFS='|' read -r name expected only <<<"$entry"
        [[ -z "$only" || "$only" == "$backend" ]] || continue
        exe="$WORK/$name.$backend"
        "$PGY" --native-pipeline --backend="$backend" "$F/$name.pgy" -o "$exe" \
            >"$WORK/$name.$backend.out" 2>"$WORK/$name.$backend.err" ||
            fail "$name ($backend): safe program refused"
        "$exe" >"$WORK/$name.$backend.run" 2>&1 || fail "$name ($backend): exit $?"
        actual="$(tr -d '\r' <"$WORK/$name.$backend.run" | tr '\n' ' ' | sed 's/ *$//')"
        [[ "$actual" == "$expected" ]] ||
            fail "$name ($backend): printed '$actual', expected '$expected'"
    done
done
echo "[$LABEL] backends: ${PGY_TEST_BACKENDS:-c llvm}; ${#CASES[@]} programs PASS"
