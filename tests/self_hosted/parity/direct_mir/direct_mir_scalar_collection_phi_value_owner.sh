#!/usr/bin/env bash
# Collection SSA joins reuse the target-neutral PhiValue memory carrier.
set -euo pipefail
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
source "$ROOT_DIR/tests/self_hosted/parity/emitted_c_runtime_header_owner.sh"
pgy_prepend_windows_runtime_paths
LABEL="self-host-direct-mir-scalar-collection-phi-value"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
CC="${PGY_SELFHOST_CC:-gcc}"
CLANG="${PGY_SELFHOST_CLANG:-clang}"
WORK_REL=".tmp/self_hosted/direct_mir_collection_phi_value"
WORK_DIR="$ROOT_DIR/$WORK_REL"
SOURCE_REL="tests/self_hosted/fixtures/direct_mir_collection_phi_value.pgy"
MIR_REL="$WORK_REL/program.mir.json"
MIR="$ROOT_DIR/$MIR_REL"
MUTATIONS="$ROOT_DIR/tests/self_hosted/parity/direct_mir/direct_mir_scalar_collection_phi_value_mutations.py"
fail() { echo "[$LABEL] $*" >&2; exit 1; }
pgy_require_runnable_binary_here "$LABEL" "$DRIVER" || exit 1
for command in "$CC" "$CLANG" python; do command -v "$command" >/dev/null ||
    fail "missing command: $command"; done
mkdir -p "$WORK_DIR"
rm -f "$WORK_DIR"/*
(cd "$ROOT_DIR" && "$DRIVER" --emit-mir-json-verified "$SOURCE_REL" \
    -o "$MIR_REL") >"$WORK_DIR/producer.out" 2>"$WORK_DIR/producer.err" ||
    fail "MIR production failed"
[[ "$(grep -o '"kind":"phi","name":"names"' "$MIR" | wc -l)" -eq 2 ]] ||
    fail "producer omitted the Array<String> phi pair"
grep -Fq '"arg1":"inout_param"' "$MIR" ||
    fail "producer omitted the value-result indexed assignment"
for missing in cleanup return_proof; do
    (cd "$ROOT_DIR" && "$DRIVER" --emit-mir-json-verified \
        "tests/self_hosted/fixtures/direct_mir_owned_formal_rebind_without_$missing.pgy" -o "$WORK_REL/$missing.mir.json") \
        >"$WORK_DIR/$missing.producer.log" 2>&1 || fail "$missing MIR production failed"
done
printf 'b\nb\n2\n14\n25\nkept\nkept\n' >"$WORK_DIR/expected.run"
for backend in c llvm; do
    artifact="$WORK_DIR/program.$backend"
    bin="$WORK_DIR/program-$backend.exe"
    (cd "$ROOT_DIR" && "$DRIVER" "--mir-json-backend=$backend" "$MIR_REL" \
        -o "$WORK_REL/program.$backend") >"$WORK_DIR/$backend.out" \
        2>"$WORK_DIR/$backend.err" || fail "$backend projection failed"
    if [[ "$backend" == c ]]; then
        command=("$CC" -x c -std=c11 "$artifact")
        if pgy_selfhost_emitted_c_uses_runtime_headers "$artifact"; then
            command+=("-I$ROOT_DIR/src" "-I$ROOT_DIR/src/runtime" -pthread)
        fi
        command+=(-lm -o "$bin")
        "${command[@]}" || fail "C compile failed"
    else
        runtime_obj="$WORK_DIR/runtime.o"
        "$CLANG" -DPGY_LLVM_ENABLED -I"$ROOT_DIR/src" -I"$ROOT_DIR/src/runtime" \
            -c "$ROOT_DIR/src/runtime/pgy_runtime_lib.c" -o "$runtime_obj" ||
            fail "runtime ABI compile failed"
        "$CLANG" -x ir "$artifact" -x none "$runtime_obj" -pthread -lm \
            -o "$bin" || fail "LLVM compile failed"
    fi
    "$bin" | tr -d '\r' >"$WORK_DIR/$backend.run"
    cmp -s "$WORK_DIR/expected.run" "$WORK_DIR/$backend.run" ||
        fail "$backend runtime output drifted"
    for missing in cleanup return_proof; do
        if (cd "$ROOT_DIR" && "$DRIVER" "--mir-json-backend=$backend" "$WORK_REL/$missing.mir.json" \
            -o "$WORK_REL/$missing.$backend") >"$WORK_DIR/$missing.$backend.log" 2>&1; then
            fail "$backend admitted a rebind without $missing"
        fi
        [[ ! -e "$WORK_DIR/$missing.$backend" ]] || fail "$backend published a rebind without $missing"
        grep -Fq 'owned parameter replacement has no retirement proof' "$WORK_DIR/$missing.$backend.log" ||
            fail "$backend refused the rebind before reaching its lifetime check"
    done
done
for mutation in incoming-local result-type missing-incoming value-result-incoming owned-entry-parameter; do
    mutated="$WORK_DIR/$mutation.mir.json"
    python "$MUTATIONS" "$MIR" "$mutation" "$mutated"
    for backend in c llvm; do
        output="$WORK_DIR/$mutation.$backend"
        rm -f "$output"
        if (cd "$ROOT_DIR" && "$DRIVER" "--mir-json-backend=$backend" \
            "$WORK_REL/$mutation.mir.json" -o "$WORK_REL/$mutation.$backend") \
            >"$WORK_DIR/$mutation.$backend.out" \
            2>"$WORK_DIR/$mutation.$backend.err"; then
            fail "$backend accepted $mutation"
        fi
        [[ ! -e "$output" ]] || fail "$backend published $mutation"
    done
done
echo "[$LABEL] local, value-result and owned parameter phi execution and refusals on C/LLVM: PASS"
