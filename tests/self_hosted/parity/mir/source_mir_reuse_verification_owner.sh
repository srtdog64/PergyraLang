#!/usr/bin/env bash
# Reused lookups of source-to-MIR (W1) under the verification switch.
# - The name row index (src/self_hosted/mir/name_row_index_owner.pgy) answers
#   what the row scan answers for unique, duplicate, other-kind and missing
#   names, on C and LLVM. An emptied index misses a row when verification is
#   off and stops the compile when it is on; an index read against a row
#   family of another size stops the compile.
# - The installed driver's verification mode (--emit-mir-json-verified
#   --verify-reuse) replays every indexed struct and Option type lookup and
#   every loop body assignment run, and writes the same MIR as the plain run.
set -euo pipefail
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
pgy_prepend_windows_runtime_paths
LABEL=source-mir-reuse-verification
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
PROBE_SOURCE=tests/self_hosted/fixtures/name_row_index_negative_probe.pgy
# Struct values, Option of a struct, loops that reassign struct and Array
# locals.
PROGRAMS=(
    tests/cases/backend_compare/aggregate_param_loop_phi/main.pgy
    tests/cases/function_param_flow_summary/option_payload_result_read_valid.pgy
    tests/cases/function_param_flow_summary/struct_clone_option_payload_copied_valid.pgy
    tests/self_hosted/fixtures/direct_mir_record_array_loop_phi.pgy
    tests/cases/function_param_flow_summary/by_value_getter_lend_option_string_unwrapped_valid.pgy
)
fail() { echo "[$LABEL] $*" >&2; exit 1; }
for binary in "$DRIVER" "$PGY"; do pgy_require_runnable_binary_here "$LABEL" "$binary" || exit 1; done
mkdir -p "$ROOT_DIR/.tmp/self_hosted"
WORK="$(mktemp -d "$ROOT_DIR/.tmp/self_hosted/source-mir-reuse.XXXXXX")"
REL="${WORK#"$ROOT_DIR/"}"
printf 'true\n%.0s' {1..11} >"$WORK/expected.run"
for backend in c llvm; do
    (cd "$ROOT_DIR" && timeout 90s "$PGY" --native-pipeline "--backend=$backend" \
        --opt=dev "$PROBE_SOURCE" -o "$REL/$backend.exe") \
        >"$WORK/$backend.compile.log" 2>&1 || {
        cat "$WORK/$backend.compile.log" >&2; fail "$backend probe compilation failed"; }
    timeout 30s "$WORK/$backend.exe" >"$WORK/$backend.raw" 2>"$WORK/$backend.err" ||
        fail "$backend probe failed"
    [[ ! -s "$WORK/$backend.err" ]] || fail "$backend probe emitted stderr"
    tr -d '\r' <"$WORK/$backend.raw" >"$WORK/$backend.run"
    cmp -s "$WORK/expected.run" "$WORK/$backend.run" || {
        diff -u "$WORK/expected.run" "$WORK/$backend.run" >&2
        fail "$backend name index answers differed"; }
    if timeout 30s "$WORK/$backend.exe" verify-emptied >"$WORK/$backend.verify.raw" 2>&1; then
        fail "$backend verified read through an emptied name index did not stop"
    fi
    grep -Fq 'MIR name row index differs from the row scan for B' "$WORK/$backend.verify.raw" ||
        fail "$backend verified read stopped without the index divergence"
    if timeout 30s "$WORK/$backend.exe" stale >"$WORK/$backend.stale.raw" 2>&1; then
        fail "$backend read against another row family did not stop"
    fi
    grep -Fq 'MIR name row index was not issued for these rows: B' "$WORK/$backend.stale.raw" ||
        fail "$backend stale read stopped without naming the issue"
done
for program in "${PROGRAMS[@]}"; do
    name="$(basename "$(dirname "$program")")-$(basename "$program" .pgy)"
    (cd "$ROOT_DIR" && timeout 120s "$DRIVER" --emit-mir-json-verified "$program" \
        -o "$REL/$name.plain.mir.json") >"$WORK/$name.plain.log" 2>&1 || {
        cat "$WORK/$name.plain.log" >&2; fail "$name: plain source MIR failed"; }
    (cd "$ROOT_DIR" && timeout 120s "$DRIVER" --emit-mir-json-verified "$program" \
        --verify-reuse -o "$REL/$name.verified.mir.json") >"$WORK/$name.verified.log" 2>&1 || {
        cat "$WORK/$name.verified.log" >&2; fail "$name: verified source MIR failed"; }
    cmp -s "$WORK/$name.plain.mir.json" "$WORK/$name.verified.mir.json" ||
        fail "$name: verification changed the MIR"
done
echo "[$LABEL] PASS: name index answers on C/LLVM, emptied-index divergence and stale-family refusal, and unchanged MIR for ${#PROGRAMS[@]} programs under --verify-reuse; evidence=$REL"
