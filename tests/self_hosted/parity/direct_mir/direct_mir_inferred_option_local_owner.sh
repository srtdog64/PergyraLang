#!/usr/bin/env bash
# Option source-local admission after complete SSA type consensus. A local
# declared `Option<T>` and initialized with None is `Option<T>` in the source
# locals, as in native MIR; a record payload is the case the general route
# could not admit before.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
source "$ROOT_DIR/tests/self_hosted/parity/emitted_c_runtime_header_owner.sh"
pgy_prepend_windows_runtime_paths
LABEL="self-host-direct-mir-inferred-option-local"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
CC="${PGY_SELFHOST_CC:-gcc}"
CLANG="${PGY_SELFHOST_CLANG:-clang}"
WORK_REL=".tmp/self_hosted/direct_mir_inferred_option_local"
WORK_DIR="$ROOT_DIR/$WORK_REL"
SOURCE_REL="tests/self_hosted/fixtures/direct_mir_inferred_option_local.pgy"
MIR_REL="$WORK_REL/program.mir.json"
MIR="$ROOT_DIR/$MIR_REL"
MUTATIONS="$ROOT_DIR/tests/self_hosted/parity/direct_mir/direct_mir_inferred_option_local_mutations.py"

fail() { echo "[$LABEL] $*" >&2; exit 1; }
for file in "$MUTATIONS"; do
    [[ -f "$file" ]] || fail "missing owner: ${file#"$ROOT_DIR/"}"
done
pgy_require_runnable_binary_here "$LABEL" "$DRIVER" || exit 1
command -v "$CC" >/dev/null 2>&1 || fail "missing C compiler: $CC"
command -v "$CLANG" >/dev/null 2>&1 || fail "missing LLVM compiler: $CLANG"

mkdir -p "$WORK_DIR"
rm -f "$WORK_DIR"/*
(cd "$ROOT_DIR" && "$DRIVER" --emit-mir-json-verified \
    "$SOURCE_REL" -o "$MIR_REL") >"$WORK_DIR/producer.out" \
    2>"$WORK_DIR/producer.err" || {
        cat "$WORK_DIR/producer.out" "$WORK_DIR/producer.err" >&2
        fail "MIR production failed"
    }
grep -Fq '"name":"selected","type":"Option<Int>"' "$MIR" ||
    fail "producer did not record the declared Option<Int> type of selected"
grep -Fq '"name":"chosen","type":"Option<String>"' "$MIR" ||
    fail "producer did not record the declared Option<String> type of chosen"
grep -Fq '"name":"picked","type":"Option<Pick>"' "$MIR" ||
    fail "producer did not record the declared Option<Pick> type of picked"
grep -Fq '"result":"selected.1"' "$MIR" ||
    fail "producer omitted the initial selected definition"
grep -Fq '"abi_type_name":"Option<Int>"' "$MIR" ||
    fail "producer omitted concrete Option<Int> SSA evidence"
[[ "$(grep -o '"abi_type_name":"Option<Int>"' "$MIR" | wc -l)" -ge 2 ]] ||
    fail "producer omitted multiple concrete Option<Int> definitions"
grep -Fq '"kind":"phi","name":"selected"' "$MIR" ||
    fail "producer omitted the selected Option<Int> phi"
grep -Fq '"kind":"phi","name":"chosen"' "$MIR" ||
    fail "producer omitted the chosen Option<String> phi"
grep -Fq '"local_ref":"declaration:' "$MIR" ||
    fail "consumer fixture omitted declaration LocalRef identities"

printf '29\n11\nright\nleft\nrecord\nnone\n' >"$WORK_DIR/expected.run"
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
    [[ -s "$artifact" ]] || fail "$backend projection emitted no artifact"
    if [[ "$backend" == c ]]; then
        command=("$CC" -x c -std=c11 "$artifact")
        if pgy_selfhost_emitted_c_uses_runtime_headers "$artifact"; then
            command+=("-I$ROOT_DIR/src" "-I$ROOT_DIR/src/runtime" -pthread)
        fi
        command+=(-lm -o "$binary")
        "${command[@]}" >"$WORK_DIR/c.compile.out" 2>"$WORK_DIR/c.compile.err" ||
            fail "C artifact did not compile"
    else
        # UnwrapOption's failing path reports through the runtime panic export.
        grep -Fq 'declare void @pgy_runtime_panic_internal_invariant_export(ptr)' "$artifact" ||
            fail "LLVM Option unwrap lost the runtime panic ABI"
        "$CLANG" -DPGY_LLVM_ENABLED -I"$ROOT_DIR/src" \
            -I"$ROOT_DIR/src/runtime" -c "$ROOT_DIR/src/runtime/pgy_runtime_lib.c" \
            -o "$WORK_DIR/runtime.o" || fail "runtime object did not compile"
        "$CLANG" -x ir "$artifact" -x none "$WORK_DIR/runtime.o" -pthread -lm -o "$binary" \
            >"$WORK_DIR/llvm.compile.out" 2>"$WORK_DIR/llvm.compile.err" ||
            fail "LLVM artifact did not compile"
    fi
    "$binary" | tr -d '\r' >"$WORK_DIR/$backend.run"
    cmp -s "$WORK_DIR/expected.run" "$WORK_DIR/$backend.run" ||
        fail "$backend runtime output drifted"
done

legacy_rel="$WORK_REL/record-untyped-source-local.mir.json"
python "$MUTATIONS" "$MIR" record-untyped-source-local "$ROOT_DIR/$legacy_rel"
for backend in c llvm; do
    legacy_artifact="$WORK_REL/record-untyped-source-local.$backend"
    (cd "$ROOT_DIR" && "$DRIVER" "--mir-json-backend=$backend" \
        "$legacy_rel" -o "$legacy_artifact") >"$WORK_DIR/$backend.legacy.out" \
        2>"$WORK_DIR/$backend.legacy.err" || {
            cat "$WORK_DIR/$backend.legacy.out" "$WORK_DIR/$backend.legacy.err" >&2
            fail "$backend refused the record Option with complete SSA types"
        }
    cmp -s "$WORK_DIR/program.$backend" "$ROOT_DIR/$legacy_artifact" ||
        fail "$backend record Option changed under the older source-local row"
done

for mutation in source-type-mismatch foreign-local-identity mixed-concrete-types \
    wrong-phi-incoming-type duplicate-phi-incoming missing-phi-incoming \
    string-mixed-concrete-types record-conflicting-untyped-local; do
    mutated_rel="$WORK_REL/$mutation.mir.json"
    mutated="$ROOT_DIR/$mutated_rel"
    python "$MUTATIONS" "$MIR" "$mutation" "$mutated"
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

echo "[$LABEL] inferred Option local C/LLVM parity + identity/type negatives: PASS"
