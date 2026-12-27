#!/usr/bin/env bash
# The state of an identity cell (a subject, zone, world or vessel) on the
# general C and LLVM routes: a store reaches a field through any place that
# names the cell, a cell passes through branches and loops, a slot is handed
# to a function or a method, a vessel is copied where it is taken, a field
# holds a number, an enum or a record of such values in place, and a zone
# starts its shared fields from their declared defaults
# (direct_mir_scalar_program_cell_operand_owner.pgy). A MIR row that
# disagrees with the cell it names is refused on both routes.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../../../.."
bash tests/self_hosted/parity/direct_mir/direct_mir_forged_cases.sh \
    direct-mir-cell-state tests/self_hosted/parity/fixture/cell_state \
    tests/self_hosted/parity/direct_mir/direct_mir_cell_state_forged.py

# Require the source entrypoints to preserve the sanitized plan, including
# stores reached through parameters, projection slots and loop backedges.
source tests/pgy_binary_path_helpers.sh
pgy_prepend_windows_runtime_paths
driver="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$PWD/bin/pgy-self-driver}")"
cases=tests/self_hosted/parity/fixture/cell_state
work=.tmp/self_hosted/direct_mir_cell_state
snapshots=(
    array_in_subject_clone cell_buffer_bool cell_buffers_loop
    nested_record param_text_store record_from_param record_in_loop record_read_out
    text_branch_store text_built_stored_through_param text_from_ref_param text_in_vessel
    text_in_world_shared text_in_zone_slot text_local_stored_in_caller_cell
    text_read_then_replaced text_record_clone_subject text_record_kept text_record
    world_shared_store world_text_loop world_text zone_default_in_loop zone_defaults
    text_copyout_before_replacement cell_member_call_own class_field
)
for backend in c llvm; do
    for name in "${snapshots[@]}" text_copyout_kept_by_alias cell_buffer_borrowed cell_buffer_escape cell_buffer_slot; do
        path="$cases/$name.pgy"
        out="$work/$name.source.$backend"
        args=(--emit-c-artifact-verified "$path")
        if [[ "$backend" == llvm ]]; then args=(--emit-source-llvm-ir-verified "$path" -o); fi
        status=0
        "$driver" "${args[@]}" "$out" >"$out.log" 2>&1 || status=$?
        refusal="$(sed -nE 's,^// (refused|unproduced) (.*)$,\2,p' "$path" | tr -d '\r')"
        if [[ -n "$refusal" ]]; then
            [[ "$status" != 0 && ! -e "$out" ]] && grep -Fq "$refusal" "$out.log" ||
                { cat "$out.log" >&2; echo "$backend: expected terminal refusal for $name" >&2; exit 1; }
        else
            [[ "$status" == 0 ]] && cmp "$out" "$work/$name.$backend" ||
                { cat "$out.log" >&2; echo "$backend: $name lost its verified plan" >&2; exit 1; }
        fi
    done
done
echo "[direct-mir-cell-state] ${#snapshots[@]} identical source projections and terminal copy-out and buffer refusals on C and LLVM: PASS"
