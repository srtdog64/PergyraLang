#!/usr/bin/env bash
# HashMap source equivalence: typed refusal, valid admission, then execution.
# Invalid programs are never executed. No expected-failure allowance.
set -euo pipefail
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
pgy_prepend_windows_runtime_paths
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELFHOST_PREBUILT_DRIVER:-$ROOT_DIR/bin/pgy-self-driver}")"
pgy_require_runnable_binary_here hashmap-admission "$PGY"
pgy_require_runnable_binary_here hashmap-admission "$DRIVER"
cd "$ROOT_DIR"
mkdir -p .tmp/self_hosted
WORK="$(mktemp -d .tmp/self_hosted/hashmap-admission.XXXXXX)"
echo "[hashmap-admission] evidence: $WORK"
sha256sum "$PGY" "$DRIVER" >"$WORK/inputs.sha256"
checks=0
failures=0

# Failure-only evidence survives an unuploaded temporary directory.
failure_evidence() {
    local stem="$1" phase="$2" status="$3" artifact="$4"
    shift 4
    local path size digest
    printf '[hashmap-admission] EVIDENCE %s phase=%s status=%s\n' "$stem" "$phase" "$status" >&2
    if [[ -n "$artifact" && -f "$artifact" ]]; then
        size="$(wc -c <"$artifact")"
        digest="$(sha256sum "$artifact")"
        printf '[hashmap-admission] artifact bytes=%s sha256=%s\n' "$size" "$digest" >&2
    else
        printf '[hashmap-admission] artifact absent: %s\n' "$artifact" >&2
    fi
    for path in "$@"; do
        [[ -f "$path" ]] || continue
        size="$(wc -c <"$path")"
        digest="$(sha256sum "$path")"
        printf '[hashmap-admission] log bytes=%s sha256=%s first4096:\n' "$size" "$digest" >&2
        head -c 4096 "$path" >&2
        printf '\n[hashmap-admission] end log\n' >&2
    done
    return 0
}

# An artifact-only diagnostic distinguishes codegen from linking. Never
# substitute its exit status for the original failure or execute the output.
diagnostic_emit() {
    local name="$1" origin="$2" backend="$3" stem="$4" original_status="$5"
    if (( original_status <= 0 || original_status >= 124 )); then return 0; fi
    local suffix=c status=0
    if [[ "$backend" == llvm ]]; then suffix=ll; fi
    local artifact="$WORK/$stem.diagnostic.$suffix"
    local command=("$PGY" "tests/concept_semantics/hashmap/$name.pgy"
        "--emit-$backend" --opt=dev -o "$artifact")
    [[ "$origin" == native ]] && command+=(--native-pipeline)
    env -u PGY_NATIVE_PIPELINE PGY_DEBUG_PIPELINE_TIMING=1 PGY_SELF_DRIVER_BIN="$DRIVER" \
        timeout 15 "${command[@]}" >"$WORK/$stem.emit.out" 2>"$WORK/$stem.emit.err" || status=$?
    failure_evidence "$stem" diagnostic-emit "$status" "$artifact" "$WORK/$stem.emit.out" "$WORK/$stem.emit.err"
}

while IFS='|' read -r name native_code self_code anchor; do
    source="tests/concept_semantics/hashmap/$name.pgy"
    sha256sum "$source" >>"$WORK/inputs.sha256"
    for origin in native self; do
        checks=$((checks + 1))
        command=("$DRIVER" --emit-mir-json-verified "$source")
        diagnostic="Code: $self_code"
        if [[ "$origin" == native ]]; then
            command=("$PGY" --native-pipeline --mir-json --error-format=json "$source")
            diagnostic="$native_code"
        fi
        status=0
        timeout 30 "${command[@]}" >"$WORK/$name.$origin.out" 2>"$WORK/$name.$origin.err" || status=$?
        if [[ "$native_code" == valid ]]; then
            if [[ "$status" == 0 ]] && grep -Fq '"pgy.mir.v1"' "$WORK/$name.$origin.out"; then
                echo "[hashmap-admission] PASS $name/$origin admission"
            else
                echo "[hashmap-admission] FAIL $name/$origin valid source refused (status $status)" >&2
                failure_evidence "$name/$origin" admission "$status" "" "$WORK/$name.$origin.out" "$WORK/$name.$origin.err"
                failures=$((failures + 1))
            fi
        elif [[ "$status" != 1 ]] || grep -Fq '"pgy.mir.v1"' "$WORK/$name.$origin.out" ||
            ! grep -Fq "$diagnostic" "$WORK/$name.$origin.out" "$WORK/$name.$origin.err" ||
            { [[ "$origin" == self ]] && ! grep -Fq "$anchor" "$WORK/$name.$origin.out" "$WORK/$name.$origin.err"; }; then
            echo "[hashmap-admission] FAIL $name/$origin owned refusal absent (status $status)" >&2
            failure_evidence "$name/$origin" owned-refusal "$status" "" "$WORK/$name.$origin.out" "$WORK/$name.$origin.err"
            failures=$((failures + 1))
        else
            echo "[hashmap-admission] PASS $name/$origin owned refusal"
        fi
    done
    if [[ "$native_code" != valid ]]; then
        for backend in c llvm; do
            checks=$((checks + 1))
            stem="$name.public.$backend"
            status=0
            env -u PGY_NATIVE_PIPELINE PGY_DEBUG_PIPELINE_TIMING=1 PGY_SELF_DRIVER_BIN="$DRIVER" \
                timeout 30 "$PGY" "$source" "--backend=$backend" --opt=dev -o "$WORK/$stem.exe" \
                >"$WORK/$stem.reject" 2>&1 || status=$?
            if [[ "$status" != 1 || -e "$WORK/$stem.exe" ]] ||
                ! grep -Fq "Code: $self_code" "$WORK/$stem.reject" ||
                ! grep -Fq "$anchor" "$WORK/$stem.reject" ||
                grep -Fq '[pipeline timing]' "$WORK/$stem.reject"; then
                echo "[hashmap-admission] FAIL $stem refusal before publication absent (status $status)" >&2
                failure_evidence "$stem" refusal-before-publication "$status" "$WORK/$stem.exe" "$WORK/$stem.reject"
                failures=$((failures + 1))
            else
                echo "[hashmap-admission] PASS $stem refusal before publication"
            fi
        done
    fi
done <<'CASES'
operations_valid|valid||
key_types_valid|valid||
int_storage_stress|valid||
long_storage_stress|valid||
primitive_snapshot_index_valid|valid||
long_value_variants|valid||
bool_value_variants|valid||
string_value_variants|valid||
callable_shadow_valid|valid||
evaluation_order_valid|valid||
wrong_key|PGY_SEM_TYPE_MISMATCH|call_arg_type_mismatch|expected: String
primitive_snapshot_wrong_index|PGY_SEM_TYPE_MISMATCH|array_index_type_mismatch|expected: Int
wrong_value|PGY_SEM_TYPE_MISMATCH|call_arg_type_mismatch|expected: Int
wrong_receiver|PGY_SEM_BUILTIN_ARGS_INVALID|builtin_arg_type_mismatch|expected: HashMap<K, V>
wrong_nested_key|PGY_SEM_TYPE_MISMATCH|call_arg_type_mismatch|expected: String
wrong_arity|PGY_SEM_BUILTIN_ARGS_INVALID|call_arity_mismatch|expected: 2
unsupported_key|PGY_SEM_BUILTIN_ARGS_INVALID|builtin_arg_type_mismatch|supported stable scalar key
parameter_mutation|PGY_SEM_BUILTIN_ARGS_INVALID|value_param_collection_mutation|param: values
unresolved_constructor|PGY_SEM_INFER_COLLECTION|initializer_type_unresolved|binding: values
CASES
admission_checks=$checks
admission_failures=$failures
while IFS='|' read -r name expected; do
    printf '%s\n' "$expected" | tr ',' '\n' >"$WORK/$name.expected"
    for origin in native public; do
        for backend in c llvm; do
            checks=$((checks + 1))
            stem="$name.$origin.$backend"
            command=("$PGY" "tests/concept_semantics/hashmap/$name.pgy"
                "--backend=$backend" --opt=dev -o "$WORK/$stem.exe")
            [[ "$origin" == native ]] && command+=(--native-pipeline)
            status=0
            env -u PGY_NATIVE_PIPELINE PGY_DEBUG_PIPELINE_TIMING=1 PGY_SELF_DRIVER_BIN="$DRIVER" \
                timeout 45 "${command[@]}" >"$WORK/$stem.compile.out" 2>"$WORK/$stem.compile.err" || status=$?
            if [[ "$status" != 0 ]]; then
                echo "[hashmap-admission] FAIL $stem valid source refused" >&2
                failure_evidence "$stem" compile "$status" "$WORK/$stem.exe" "$WORK/$stem.compile.out" "$WORK/$stem.compile.err"
                diagnostic_emit "$name" "$origin" "$backend" "$stem" "$status"
                failures=$((failures + 1)); continue
            fi
            if [[ "$origin" == public ]] && grep -Fq '[pipeline timing]' "$WORK/$stem.compile.out" "$WORK/$stem.compile.err"; then
                echo "[hashmap-admission] FAIL $stem native fallback" >&2
                failure_evidence "$stem" native-fallback "$status" "$WORK/$stem.exe" "$WORK/$stem.compile.out" "$WORK/$stem.compile.err"
                failures=$((failures + 1)); continue
            fi
            status=0
            timeout 10 "$WORK/$stem.exe" >"$WORK/$stem.raw" 2>"$WORK/$stem.err" || status=$?
            if [[ "$status" != 0 ]]; then
                echo "[hashmap-admission] FAIL $stem valid execution failed" >&2
                failure_evidence "$stem" execute "$status" "$WORK/$stem.exe" "$WORK/$stem.raw" "$WORK/$stem.err"
                failures=$((failures + 1)); continue
            fi
            tr -d '\r' <"$WORK/$stem.raw" >"$WORK/$stem.actual"
            if [[ -s "$WORK/$stem.err" ]] || ! cmp -s "$WORK/$name.expected" "$WORK/$stem.actual"; then
                echo "[hashmap-admission] FAIL $stem observable result differs" >&2
                failure_evidence "$stem" output-compare "$status" "$WORK/$stem.exe" "$WORK/$name.expected" "$WORK/$stem.raw" "$WORK/$stem.err"
                failures=$((failures + 1))
            else
                echo "[hashmap-admission] PASS $stem exact $expected execution"
            fi
        done
    done
done <<'EXECUTION_CASES'
operations_valid|5,true,2,first,second,1,false,second
key_types_valid|three,-2,3,40,-9,4,1,false,true
int_storage_stress|false,258,-2147483648,2147483647,160801,true
long_storage_stress|false,258,-9223372036854775808,9223372036854775807,160801,true
primitive_snapshot_index_valid|2,-4000000001,4294967297,4294967297,2,false,true,false
long_value_variants|12,22,true,z,1,1,1,1
bool_value_variants|14,13,23,true,right,2,false,true,2,2,2
string_value_variants|12,14,22,true,new,2,anchor,drop,14
callable_shadow_valid|6
evaluation_order_valid|key,value,7
EXECUTION_CASES
echo "[hashmap-admission] admission: $admission_checks checks / $admission_failures failures"
echo "[hashmap-admission] execution: $((checks - admission_checks)) checks / $((failures - admission_failures)) failures"
echo "[hashmap-admission] $checks checks / $failures failures"
if [[ "$checks" == 96 && "$failures" == 0 ]]; then
    echo "[hashmap-admission] String-key Int/Long/Bool/String native/public C/LLVM parity 96/96 (original 86 plus snapshot-index 10)"
fi
[[ "$failures" == 0 ]]
