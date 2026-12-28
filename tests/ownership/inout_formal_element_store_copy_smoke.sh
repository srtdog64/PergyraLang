#!/usr/bin/env bash
# An element of an inout Array<String> formal kept past an owned ArraySet or
# ArrayPop on that formal: in a struct literal field, a constructor argument,
# a returned struct, a struct built from a String local, or a local Array the
# element is pushed into. The caller's Array owns its elements, so the
# release frees the String the kept value shares. The native checker had no
# ownership fact for a formal and stored the element shallow; each program
# read freed memory on C and LLVM and printed the filler String allocated
# after the free (docs/truth/evidence/2026-12-08_selfhost_list_string_loans.md).
# Each now keeps a copy, so it must compile and print the String it kept.
# struct_literal_field_no_release releases nothing and is admitted as before.
# In the later programs a declared function or an unknown String source carries
# the element into the stored value
# (docs/truth/decisions/2026-12-29_element_given_to_a_call_is_copied.md).
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
pgy_prepend_windows_runtime_paths
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
LABEL=inout-formal-element-store-copy
pgy_require_runnable_binary_here "$LABEL" "$PGY"
BACKENDS="${PGY_INOUT_FORMAL_ELEMENT_STORE_BACKENDS:-c llvm}"
cd "$ROOT_DIR"
mkdir -p .tmp
WORK="$(mktemp -d .tmp/inout-formal-element-store-copy.XXXXXX)"
F=tests/cases/inout_formal_element_store
fail() { echo "[$LABEL] $*; evidence=$WORK" >&2; exit 1; }

# fixture|expected stdout, one line per word
POSITIVES=(
    "struct_literal_field_then_set_copied_valid|first 77"
    "constructor_argument_then_set_copied_valid|first 77"
    "struct_literal_field_then_pop_copied_valid|first 77"
    "struct_literal_returned_then_set_copied_valid|first 77"
    "let_then_struct_literal_then_set_copied_valid|first 77"
    "pushed_into_local_then_set_copied_valid|first 77"
    "struct_literal_field_no_release_valid|first 2"
    "declared_call_keeps_element_then_set_copied_valid|first 77"
    "declared_call_fills_record_then_set_copied_valid|first 77"
    "returned_argument_stored_then_set_copied_valid|first 77"
    "to_string_stored_then_set_copied_valid|first 77"
    "getter_record_then_set_copied_valid|first 77"
    "getter_option_record_then_set_copied_valid|first 77"
    "getter_text_then_set_copied_valid|first 77"
    "getter_option_through_call_then_set_copied_valid|first 77"
    "loop_variable_record_then_set_copied_valid|first 77"
    "loop_variable_option_then_set_copied_valid|first 77"
    "local_declared_call_then_set_copied_valid|first 77"
    "local_declared_call_then_pop_copied_valid|second 77"
    "local_getter_then_set_by_call_copied_valid|first 77"
    "local_getter_then_set_copied_valid|first 77"
    "local_loop_getter_text_then_set_copied_valid|first 77"
    "kept_in_shallow_node_then_dropped_copied_valid|owned value"
    "record_of_element_then_dropped_copied_valid|owned value"
)

for backend in $BACKENDS; do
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
done
echo "[$LABEL] backends: $BACKENDS; ${#POSITIVES[@]} admissions each PASS"
