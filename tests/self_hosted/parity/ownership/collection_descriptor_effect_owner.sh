#!/usr/bin/env bash
# Native analyzers inspect unsafe supplied sources without executing them.
set -Eeuo pipefail
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd -P)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
source "$ROOT_DIR/tests/self_hosted/parity/semantic_owner_probe_owner.sh"
pgy_prepend_windows_runtime_paths
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
pgy_require_runnable_binary_here collection-descriptor-effect "$PGY"
cd "$ROOT_DIR"
mkdir -p .tmp/self_hosted
WORK="$(mktemp -d .tmp/self_hosted/collection-descriptor-effect.XXXXXX)"
trap 'status=$?; echo "[collection-descriptor-effect] failed at $LINENO status=$status evidence=$WORK" >&2' ERR
SOURCE=tests/self_hosted/fixtures/nominal_constructor_source_arity_probe.pgy
UNIT=tests/self_hosted/fixtures/collection_descriptor_effect_identity_unit.pgy
FIXTURES=tests/self_hosted/parity/fixture/collection_field_lifetime
inputs=(
    descriptor_text_escape_read_positive.pgy
    descriptor_text_escape_loop_positive.pgy
    descriptor_text_escape_forward_positive.pgy
    descriptor_text_escape_recursive_positive.pgy
    descriptor_text_escape_mixed_negative.pgy
    descriptor_text_escape_forward_mixed_negative.pgy
    descriptor_text_escape_owned_drop_negative.pgy
    descriptor_text_escape_opaque_negative.pgy
    owned_element_text_escapes_result_negative.pgy
    inout_element_escape_drop_negative.pgy
    formal_read_cycle_escape_negative.pgy
    inout_index_after_drop_negative.pgy
    inout_index_string_lambda_negative.pgy
    inout_index_string_async_negative.pgy
)
sha256sum "$PGY" >"$WORK/native.sha256"
find src/self_hosted -name '*.pgy' -type f -print0 | sort -z | xargs -0 sha256sum >"$WORK/imports.sha256"
sha256sum "$SOURCE" "$UNIT" "${BASH_SOURCE[0]}" "${inputs[@]/#/$FIXTURES/}" >"$WORK/inputs.sha256"
for backend in c llvm; do
    pgy_semantic_owner_probe_install "$ROOT_DIR" "$PGY" "$backend" \
        nominal-constructor-source-arity "$WORK/$backend-source.exe"
    pgy_semantic_owner_probe_install "$ROOT_DIR" "$PGY" "$backend" \
        collection-descriptor-effect-identity "$WORK/$backend-unit.exe"
    sha256sum "$WORK/$backend-source.exe" "$WORK/$backend-unit.exe" >>"$WORK/binaries.sha256"
    for input in "${inputs[@]}"; do
        status=0
        timeout 30 "$WORK/$backend-source.exe" "$FIXTURES/$input" diagnostic \
            >"$WORK/$backend-$input.raw" 2>"$WORK/$backend-$input.err" || status=$?
        tr -d '\r' <"$WORK/$backend-$input.raw" >"$WORK/$backend-$input.run"
        [[ ! -s "$WORK/$backend-$input.err" ]]
        expected_status=0
        case "$input" in
            descriptor_text_escape_read_positive.pgy|descriptor_text_escape_loop_positive.pgy|descriptor_text_escape_forward_positive.pgy)
                # Self-host generality gaps that collection_inout_effect_owner.sh
                # also lists: native admits them and runs them clean under ASan;
                # the self-host refuses the later read of the array a call
                # returned an element of. Admitting one fails here so that it
                # moves back to the positives and the identity input.
                printf 'body_ok=false\nbody_diagnostic=borrow_boundary_escape\n- boundary: unproved_indexed_read_entry\n' ;;
            descriptor_text_escape_opaque_negative.pgy|inout_index_string_lambda_negative.pgy)
                # A lambda is an expression only the native pipeline runs, and
                # it is refused by that name before the body is checked.
                expected_status=2
                printf 'expression_native_pipeline_only\n' ;;
            *_positive.pgy) printf 'body_ok=true\n' ;;
            *) printf 'body_ok=false\nbody_diagnostic=borrow_boundary_escape\n' ;;
        esac >"$WORK/$backend-$input.expected"
        [[ "$status" == "$expected_status" ]]
        while IFS= read -r line; do
            grep -Fxq -- "$line" "$WORK/$backend-$input.run"
        done <"$WORK/$backend-$input.expected"
    done
    # The recursive input is the admitted one with separate payload and
    # descriptor effects on one formal.
    for mode in 0 1 2 3 4 5 6 7; do
        timeout 30 "$WORK/$backend-unit.exe" "$FIXTURES/descriptor_text_escape_recursive_positive.pgy" "$mode" \
            >"$WORK/$backend-unit-$mode.raw" 2>"$WORK/$backend-unit-$mode.err"
        tr -d '\r' <"$WORK/$backend-unit-$mode.raw" >"$WORK/$backend-unit-$mode.run"
        [[ ! -s "$WORK/$backend-unit-$mode.err" ]]
        [[ "$(cat "$WORK/$backend-unit-$mode.run")" == true ]]
    done
done
sha256sum --quiet -c "$WORK/native.sha256"
sha256sum --quiet -c "$WORK/imports.sha256"
sha256sum --quiet -c "$WORK/inputs.sha256"
sha256sum --quiet -c "$WORK/binaries.sha256"
echo "[collection-descriptor-effect] PASS C/LLVM: 14 source verdicts (3 known self-host refusals of native positives) and 8 identity checks; $WORK"
