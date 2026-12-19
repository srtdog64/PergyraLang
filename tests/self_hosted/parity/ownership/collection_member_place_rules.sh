#!/usr/bin/env bash
# Member-place ownership falsifiers: one storage place is a root binding plus
# an exact field path at any depth. A nested Array<String> place of a readonly
# ref formal or a local may be lent for reading while no occurrence of the root or
# of a path prefix can alias, write, consume or release it. A deep-released
# aggregate keeps the release unproved while any String element or nominal
# sub-place of it may escape its reading expression, including through a lent
# callee formal. A String formal that only compares, concatenates or forwards
# its text to another such formal admits a borrowed element like a borrowed
# builtin argument. Both front ends now also admit the three text_formal
# inputs named negative (a formal that returns, rebinds or sits beside a
# writable formal); they run clean under ASan on native and the self-host
# routes (evidence 2026-12-19_semantic_owner_probe_manual_gates). A default
# aggregate field mutation is admitted as a
# moving-formal candidate; later ownership flow decides caller move, rebind or
# independent Clone. A ref field stays readonly. Current C/LLVM analyzers run;
# inputs never emit or execute.
set -euo pipefail
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd -P)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
source "$ROOT_DIR/tests/self_hosted/parity/semantic_owner_probe_owner.sh"
pgy_prepend_windows_runtime_paths
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
pgy_require_runnable_binary_here collection-member-place "$PGY"
mkdir -p "$ROOT_DIR/.tmp/self_hosted"
WORK="$(mktemp -d "$ROOT_DIR/.tmp/self_hosted/collection-member-place.XXXXXX")"
REL="${WORK#"$ROOT_DIR/"}"
cd "$ROOT_DIR"
fail() { echo "[collection-member-place] $*; evidence=$REL" >&2; exit 1; }
FIXTURES=tests/self_hosted/parity/fixture/collection_member_place
SOURCE_PROBE=tests/self_hosted/fixtures/nominal_constructor_source_arity_probe.pgy
observe() {
    "$observer" "$FIXTURES/$1.pgy" diagnostic >"$WORK/$backend-$1.raw" 2>&1 || fail "$backend observer failed: $1"
    tr -d '\r' <"$WORK/$backend-$1.raw" >"$WORK/$backend-$1.log"
}
refused() {
    local name="$1" boundary="$2"
    observe "$name"
    grep -Fxq 'body_ok=false' "$WORK/$backend-$name.log" || fail "$backend accepted $name"
    grep -Fxq -- "- boundary: $boundary" "$WORK/$backend-$name.log" || fail "$name lost its $boundary refusal"
}
for backend in c llvm; do
    observer="$WORK/observer-$backend.exe"
    pgy_semantic_owner_probe_install "$ROOT_DIR" "$PGY" "$backend" \
        nominal-constructor-source-arity "$observer" || fail "$backend observer did not compile"
    for name in nested_local_read_positive nested_ref_formal_read_positive \
        nested_default_formal_read_positive nested_prefix_readonly_lend_positive \
        nested_index_length_lend_positive nested_struct_lend_positive \
        release_after_compare_and_copy_positive text_formal_reader_element_positive \
        text_formal_forward_positive text_formal_interpolation_positive \
        own_param_field_update_positive inout_param_field_update_positive \
        default_param_field_push_move_candidate_positive \
        default_param_field_push_void_move_candidate_positive \
        release_local_last_use_before_helper_retirement_positive \
        plain_param_scalar_field_assign_positive nested_read_with_element_binding_positive \
        release_after_same_root_field_alias_positive text_formal_retaining_forward_negative \
        text_formal_tostring_binding_negative text_formal_writable_callee_negative; do
        observe "$name"
        grep -Fxq 'body_ok=true' "$WORK/$backend-$name.log" || fail "$backend refused $name"
    done
    for name in release_after_callee_element_return_negative release_after_callee_element_push_negative \
        release_after_local_element_binding_negative release_after_local_element_push_negative \
        release_after_local_safe_then_return_negative \
        release_local_use_after_helper_retirement_negative \
        release_after_constructor_capture_negative release_after_identity_call_negative \
        release_inout_root_element_binding_negative release_extracted_nested_element_negative \
        release_after_other_root_field_alias_negative; do
        refused "$name" aggregate_release_element_borrow
    done
    for name in nested_prefix_alias_negative nested_sequence_push_negative \
        nested_prefix_reassign_negative nested_formal_root_alias_negative \
        nested_prefix_lend_alias_negative nested_inout_root_negative; do
        refused "$name" unproved_formal_indexed_read_entry
    done
done
echo "[collection-member-place] PASS (C/LLVM analysis: 21 positives and 17 refusals each; not installed-driver proof); evidence=$REL"
