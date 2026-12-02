#!/usr/bin/env bash
# CFG-dominating record member rebinds across mutually exclusive branches.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
source "$ROOT_DIR/tests/self_hosted/parity/emitted_c_runtime_header_owner.sh"
pgy_prepend_windows_runtime_paths
LABEL="self-host-direct-mir-logical-record-branch-member-rebind"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
CC="${PGY_SELFHOST_CC:-gcc}"
CLANG="${PGY_SELFHOST_CLANG:-clang}"
WORK_REL=".tmp/self_hosted/direct_mir_logical_record_branch_member_rebind"
WORK_DIR="$ROOT_DIR/$WORK_REL"
SOURCE_REL="tests/self_hosted/fixtures/direct_mir_logical_record_bool_first_rebind.pgy"
MIR_REL="$WORK_REL/program.mir.json"
MIR="$ROOT_DIR/$MIR_REL"
MUTATIONS="$ROOT_DIR/tests/self_hosted/parity/direct_mir/direct_mir_scalar_logical_record_branch_member_rebind_mutations.py"

fail() { echo "[$LABEL] $*" >&2; exit 1; }
pgy_require_runnable_binary_here "$LABEL" "$DRIVER" || exit 1
for command in "$CC" "$CLANG" python; do command -v "$command" >/dev/null ||
    fail "missing command: $command"; done
for file in "$MUTATIONS"; do [[ -f "$file" ]] ||
    fail "missing owner: ${file#"$ROOT_DIR/"}"; done

mkdir -p "$WORK_DIR"
rm -f "$WORK_DIR"/*
(cd "$ROOT_DIR" && "$DRIVER" --emit-mir-json-verified \
    "$SOURCE_REL" -o "$MIR_REL") >"$WORK_DIR/producer.out" \
    2>"$WORK_DIR/producer.err" || fail "MIR production failed"
grep -Fq '"expr1":"state.ok"' "$MIR" ||
    fail "producer omitted the branch-local Bool member write"
grep -Fq '"expr1":"state.last_row"' "$MIR" ||
    fail "producer omitted the alternate Int member write"
grep -Fq '"name":"DisableStateCopy"' "$MIR" ||
    fail "producer omitted the by-value record copy canary"
grep -Fq '"arg0":"state","arg1":"default_param"' "$MIR" ||
    fail "producer omitted the by-value parameter member write"
grep -Fq '"arg0":"state","arg1":"local"' "$MIR" ||
    fail "producer omitted the mutable local member-write mode"
python - "$MIR" <<'PY' || fail "producer confused a member name with its same-spelled formal"
import json
import sys

with open(sys.argv[1], encoding="utf-8") as source:
    program = json.load(source)
routine = next(row for row in program["routines"] if row["name"] == "BuildStateFromFormal")
assignment = next(
    instruction
    for block in routine["blocks"]
    for instruction in block["instructions"]
    if instruction.get("expr1") == "state.last_row"
)
member = assignment["expr1_graph"]["nodes"][1]
rhs = assignment["expr0_graph"]["nodes"][0]
assert member["text"] == "last_row"
assert member["binding_kind"] == "none" and member["binding_ordinal"] is None
assert member["binding_syntax_id"] == 0
assert rhs["text"] == "last_row"
assert rhs["binding_kind"] == "formal_parameter" and rhs["binding_ordinal"] == 0
assert rhs["binding_syntax_id"] > 0
PY
printf 'record-bool-rebind-ready\n' >"$WORK_DIR/expected.run"

sanitize=()
if [[ "$(uname -s)" == Linux ]]; then
    sanitize=(-O0 -g -fsanitize=address -fno-omit-frame-pointer)
fi
for backend in c llvm; do
    artifact_rel="$WORK_REL/program.$backend"
    artifact="$ROOT_DIR/$artifact_rel"
    binary="$WORK_DIR/program-$backend.exe"
    (cd "$ROOT_DIR" && "$DRIVER" "--mir-json-backend=$backend" \
        "$MIR_REL" -o "$artifact_rel") >"$WORK_DIR/$backend.project.out" \
        2>"$WORK_DIR/$backend.project.err" || {
            cat "$WORK_DIR/$backend.project.out" "$WORK_DIR/$backend.project.err" >&2
            fail "$backend projection failed"
        }
    [[ -s "$artifact" ]] || fail "$backend emitted no artifact"
    if [[ "$backend" == c ]]; then
        command=("$CC" -x c -std=c11 "${sanitize[@]}" "$artifact")
        if pgy_selfhost_emitted_c_uses_runtime_headers "$artifact"; then
            command+=("-I$ROOT_DIR/src" "-I$ROOT_DIR/src/runtime" -pthread)
        fi
        command+=(-lm -o "$binary")
        "${command[@]}" >"$WORK_DIR/c.compile.out" 2>"$WORK_DIR/c.compile.err" ||
            fail "C artifact did not compile"
    else
        "$CLANG" -x ir "${sanitize[@]}" "$artifact" -o "$binary" \
            >"$WORK_DIR/llvm.compile.out" 2>"$WORK_DIR/llvm.compile.err" ||
            fail "LLVM artifact did not compile"
    fi
    ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
        LSAN_OPTIONS=use_registers=0:use_stacks=0 \
        "$binary" | tr -d '\r' >"$WORK_DIR/$backend.run"
    cmp -s "$WORK_DIR/expected.run" "$WORK_DIR/$backend.run" ||
        fail "$backend runtime output drifted"
done

for mutation in non-dominating-prefix missing-target-local-ref \
    foreign-target-local-ref wrong-rhs-type wrong-default-carriage \
    wrong-default-binding member-name-binding immutable-local-target \
    nested-missing-path same-type-foreign-target; do
    mutated_rel="$WORK_REL/$mutation.mir.json"
    python "$MUTATIONS" "$MIR" "$mutation" "$ROOT_DIR/$mutated_rel"
    for backend in c llvm; do
        output_rel="$WORK_REL/$mutation.$backend"
        output="$ROOT_DIR/$output_rel"
        rm -f "$output"
        if (cd "$ROOT_DIR" && "$DRIVER" "--mir-json-backend=$backend" \
            "$mutated_rel" -o "$output_rel") \
            >"$WORK_DIR/$mutation.$backend.out" \
            2>"$WORK_DIR/$mutation.$backend.err"; then
            fail "$backend accepted $mutation"
        fi
        [[ ! -e "$output" ]] || fail "$backend published $mutation"
    done
done

echo "[$LABEL] branch-exclusive member rebind C/LLVM parity + negatives: PASS"
