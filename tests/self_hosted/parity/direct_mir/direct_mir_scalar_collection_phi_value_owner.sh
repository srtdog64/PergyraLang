#!/usr/bin/env bash
# Collection SSA joins reuse the target-neutral PhiValue memory carrier. A
# store into an `own` formal releases nothing, so it is admitted only when the
# old value went whole into the call that builds the new one.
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
for rebind in carried without_cleanup from_reader; do
    (cd "$ROOT_DIR" && "$DRIVER" --emit-mir-json-verified \
        "tests/self_hosted/fixtures/direct_mir_owned_formal_rebind_$rebind.pgy" -o "$WORK_REL/$rebind.mir.json") \
        >"$WORK_DIR/$rebind.producer.log" 2>&1 || fail "$rebind MIR production failed"
done
printf 'b\nb\n2\n14\n25\nkept\nkept\n' >"$WORK_DIR/expected.run"
printf 'made 4 4\nmade 7 10\n' >"$WORK_DIR/carried.expected"
runtime_obj="$WORK_DIR/runtime.o"
"$CLANG" -DPGY_LLVM_ENABLED -I"$ROOT_DIR/src" -I"$ROOT_DIR/src/runtime" \
    -c "$ROOT_DIR/src/runtime/pgy_runtime_lib.c" -o "$runtime_obj" || fail "runtime ABI compile failed"
# project NAME BACKEND: publish one program's artifact from its MIR.
project() {
    (cd "$ROOT_DIR" && "$DRIVER" "--mir-json-backend=$2" "$WORK_REL/$1.mir.json" -o "$WORK_REL/$1.$2") \
        >"$WORK_DIR/$1.$2.log" 2>&1
}
# execute NAME BACKEND EXPECTED: compile the artifact under ASan, compare its run.
execute() {
    local artifact="$WORK_DIR/$1.$2" bin="$WORK_DIR/$1-$2.exe"
    if [[ "$2" == c ]]; then
        local command=("$CC" -x c -std=c11 -fsanitize=address,undefined -fno-omit-frame-pointer "$artifact")
        if pgy_selfhost_emitted_c_uses_runtime_headers "$artifact"; then
            command+=("-I$ROOT_DIR/src" "-I$ROOT_DIR/src/runtime" -pthread)
        fi
        "${command[@]}" -lm -o "$bin" || fail "$1: C compile failed"
    else
        sed -E 's/^(define [^{]*\))([^{]*)\{[[:space:]]*$/\1\2 sanitize_address {/' "$artifact" >"$WORK_DIR/$1.asan.ll"
        "$CLANG" -fsanitize=address -x ir "$WORK_DIR/$1.asan.ll" -x none "$runtime_obj" -pthread -lm \
            -o "$bin" || fail "$1: LLVM compile failed"
    fi
    ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 "$bin" 2>"$WORK_DIR/$1.$2.run.err" | tr -d '\r' >"$WORK_DIR/$1.$2.run" ||
        { cat "$WORK_DIR/$1.$2.run.err" >&2; fail "$1: $2 run failed"; }
    cmp -s "$WORK_DIR/$3" "$WORK_DIR/$1.$2.run" || fail "$1: $2 runtime output drifted"
}
for backend in c llvm; do
    project program "$backend" || { cat "$WORK_DIR/program.$backend.log" >&2; fail "$backend projection failed"; }
    execute program "$backend" expected.run
    project carried "$backend" || { cat "$WORK_DIR/carried.$backend.log" >&2; fail "$backend refused a carried rebind"; }
    execute carried "$backend" carried.expected
    for rebind in without_cleanup from_reader; do
        if project "$rebind" "$backend"; then fail "$backend admitted the rebind $rebind"; fi
        [[ ! -e "$WORK_DIR/$rebind.$backend" ]] || fail "$backend published the rebind $rebind"
        grep -Fq 'owned parameter replacement has no retirement proof' "$WORK_DIR/$rebind.$backend.log" ||
            fail "$backend refused the rebind $rebind before reaching its lifetime check"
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
