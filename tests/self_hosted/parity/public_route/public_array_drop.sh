#!/usr/bin/env bash
# Public storage release: executed positives and diagnostic-specific refusals.
set -euo pipefail
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
source "$ROOT_DIR/tests/self_hosted/parity/linked_runtime_compile_profile_owner.sh"
pgy_prepend_windows_runtime_paths
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
STAGE="${PGY_ARRAY_DROP_STAGE:-all}"
LABEL="public-array-drop"
fail() { echo "[$LABEL] $*" >&2; exit 1; }
[[ "$STAGE" == all || "$STAGE" == native || "$STAGE" == mir ]] || fail "unknown stage $STAGE"
pgy_require_runnable_binary_here "$LABEL" "$PGY"
if [[ "$STAGE" != native ]]; then
    pgy_require_runnable_binary_here "$LABEL" "$DRIVER"
    export PGY_SELF_DRIVER_BIN="$(pgy_path_for_compiler "$PGY" "$DRIVER")"
fi
WORK_DIR="$(mktemp -d "$ROOT_DIR/.tmp/self_hosted/public-array-drop.XXXXXX")"
WORK_REL=".tmp/self_hosted/${WORK_DIR##*/}"
FIXTURES="tests/concept_semantics/hashmap"
echo "[$LABEL] stage=$STAGE evidence=$WORK_REL launcher=$PGY driver=$DRIVER"
lanes=(native)
[[ "$STAGE" == all ]] && lanes+=(public)
if [[ "$STAGE" != mir ]]; then
for name in scalar record_empty early_return own own_bool loop read_borrow own_pair ref_result_plain inout_mutation inout_nested inout_write \
    inout_option_result; do
    expected=$'7\ntrue'
    [[ "$name" == record_empty ]] && expected=9
    [[ "$name" == early_return ]] && expected=$'4\n8'
    [[ "$name" == own ]] && expected=5
    [[ "$name" == own_bool ]] && expected=true
    [[ "$name" == loop ]] && expected=$'2\n2\n2'
    [[ "$name" == read_borrow ]] && expected=3
    [[ "$name" == own_pair ]] && expected=$'3\n4'
    [[ "$name" == ref_result_plain ]] && expected='ARRAY RESULT READ RELEASE PASS'
    [[ "$name" == inout_mutation ]] && expected='ARRAY INOUT RELEASE PASS'
    [[ "$name" == inout_nested ]] && expected='ARRAY NESTED INOUT RELEASE PASS'
    [[ "$name" == inout_write ]] && expected=7
    [[ "$name" == inout_option_result ]] && expected=$'1\nARRAY OPTION RESULT RELEASE PASS'
    for lane in "${lanes[@]}"; do
        for backend in c llvm; do
            command=("$PGY")
            [[ "$lane" == native ]] && command+=(--native-pipeline)
            output="$WORK_REL/$name-$lane-$backend.exe"
            (cd "$ROOT_DIR" && env -u PGY_NATIVE_PIPELINE "${command[@]}" "$FIXTURES/public_array_drop_$name.pgy" \
                "--backend=$backend" -o "$output") >"$WORK_DIR/$name-$lane-$backend.build" 2>&1 ||
                fail "$name $lane $backend build refused; see evidence"
            "$ROOT_DIR/$output" >"$WORK_DIR/$name-$lane-$backend.run"
            actual="$(tr -d '\r' <"$WORK_DIR/$name-$lane-$backend.run")"
            [[ "$actual" == "$expected" ]] || fail "$name $lane $backend output mismatch"
        done
    done
done
# Populated logical-record arrays are executable in native C/LLVM and public
# source-C. Public LLVM currently admits only the empty logical-record-array
# frontier, so do not confuse its pre-release ArrayPush limitation with the
# storage-release claim above.
record_lanes=(native-c native-llvm)
[[ "$STAGE" != all ]] || record_lanes+=(public-c)
for name in record read_value inout_record; do
for lane_backend in "${record_lanes[@]}"; do
    lane="${lane_backend%-*}"
    backend="${lane_backend#*-}"
    command=("$PGY")
    [[ "$lane" == native ]] && command+=(--native-pipeline)
    output="$WORK_REL/$name-$lane-$backend.exe"
    expected=9
    [[ "$name" != read_value ]] || expected=$'6\n10'
    [[ "$name" != inout_record ]] || expected='ARRAY RECORD INOUT RELEASE PASS'
    (cd "$ROOT_DIR" && env -u PGY_NATIVE_PIPELINE "${command[@]}" "$FIXTURES/public_array_drop_$name.pgy" \
        "--backend=$backend" -o "$output") >"$WORK_DIR/$name-$lane-$backend.build" 2>&1 ||
        fail "$name $lane $backend build refused; see evidence"
    "$ROOT_DIR/$output" >"$WORK_DIR/$name-$lane-$backend.run"
    [[ "$(tr -d '\r' <"$WORK_DIR/$name-$lane-$backend.run")" == "$expected" ]] ||
        fail "$name $lane $backend output mismatch"
done
done
# Native inout preservation is decided after every body is checked, so a callee
# declared after its caller, or one that forwards to such a callee, keeps the
# verdict a same-order program gets; a later retaining callee still refuses.
for name in inout_forward_declared inout_late_forward; do
    expected='ARRAY FORWARD DECLARED INOUT RELEASE PASS'
    [[ "$name" == inout_late_forward ]] && expected=$'1\nARRAY LATE FORWARD INOUT RELEASE PASS'
    for backend in c llvm; do
        output="$WORK_REL/$name-native-$backend.exe"
        (cd "$ROOT_DIR" && env -u PGY_NATIVE_PIPELINE "$PGY" --native-pipeline "$FIXTURES/public_array_drop_$name.pgy" \
            "--backend=$backend" -o "$output") >"$WORK_DIR/$name-native-$backend.build" 2>&1 ||
            fail "$name native $backend build refused; see evidence"
        "$ROOT_DIR/$output" >"$WORK_DIR/$name-native-$backend.run"
        [[ "$(tr -d '\r' <"$WORK_DIR/$name-native-$backend.run")" == "$expected" ]] ||
            fail "$name native $backend output mismatch"
    done
done
for name in inout_forward_retain_negative inout_map_retain_negative; do
    output="$WORK_REL/$name-native.c"
    printf 'preserved:%s:native\n' "$name" >"$ROOT_DIR/$output"
    if (cd "$ROOT_DIR" && env -u PGY_NATIVE_PIPELINE "$PGY" --error-format=json --native-pipeline \
            "$FIXTURES/public_array_drop_$name.pgy" --backend=c --emit-c -o "$output") \
        >"$WORK_DIR/$name-native.out" 2>"$WORK_DIR/$name-native.err"; then
        fail "native accepted $name"
    fi
    [[ "$(tr -d '\r\n' <"$ROOT_DIR/$output")" == "preserved:$name:native" ]] ||
        fail "native replaced rejected artifact $name"
    grep -Eqi 'PGY_SEM_BORROW_ESCAPE' "$WORK_DIR/$name-native.out" "$WORK_DIR/$name-native.err" ||
        fail "native refusal lacked borrow-escape diagnostic for $name"
    grep -Eqi 'ArrayDrop requires preserved array storage' "$WORK_DIR/$name-native.out" "$WORK_DIR/$name-native.err" ||
        fail "native refusal lacked release diagnostic for $name"
done
for name in negative double_negative default_negative ref_negative inout_negative \
    alias_negative alias_receiver_negative escape_negative slice_negative temporary_negative \
    owned_string_negative nested_resource_negative conditional_negative private_negative shadow_negative \
    own_alias_negative builtin_alias_negative call_result_negative option_escape_negative \
    enum_escape_negative own_conditional_negative return_alias_escape_negative inout_rebind_negative literal_escape_negative \
    own_double_negative own_duplicate_argument_negative own_borrow_argument_negative ref_result_resource_negative \
    inout_alias_negative inout_nested_rebind_negative inout_option_alias_negative option_resource_negative; do
    source="$FIXTURES/public_array_drop_$name.pgy"
    [[ "$name" == negative ]] && source="$FIXTURES/public_array_drop_negative.pgy"
    for lane in "${lanes[@]}"; do
        # Native returns a formal Array as a copy, so dropping either side
        # leaves the other readable. The default route still refuses it.
        if [[ "$lane" == native && "$name" =~ ^(call_result|return_alias_escape)_negative$ ]]; then
            expected=41
            [[ "$name" == call_result_negative ]] || expected=1
            for backend in c llvm; do
                output="$WORK_REL/$name-$lane-$backend.exe"
                (cd "$ROOT_DIR" && env -u PGY_NATIVE_PIPELINE "$PGY" --native-pipeline "$source" \
                    "--backend=$backend" -o "$output") >"$WORK_DIR/$name-$lane-$backend.build" 2>&1 ||
                    fail "$name $lane $backend build refused; see evidence"
                "$ROOT_DIR/$output" >"$WORK_DIR/$name-$lane-$backend.run"
                [[ "$(tr -d '\r' <"$WORK_DIR/$name-$lane-$backend.run")" == "$expected" ]] ||
                    fail "$name $lane $backend output mismatch"
            done
            continue
        fi
        command=("$PGY" --error-format=json)
        [[ "$lane" == native ]] && command+=(--native-pipeline)
        output="$WORK_REL/$name-$lane.c"
        printf 'preserved:%s:%s\n' "$name" "$lane" >"$ROOT_DIR/$output"
        if (cd "$ROOT_DIR" && env -u PGY_NATIVE_PIPELINE "${command[@]}" "$source" --backend=c --emit-c -o "$output") \
            >"$WORK_DIR/$name-$lane.out" 2>"$WORK_DIR/$name-$lane.err"; then
            fail "$lane accepted $name"
        fi
        [[ "$(tr -d '\r\n' <"$ROOT_DIR/$output")" == "preserved:$name:$lane" ]] ||
            fail "$lane replaced rejected artifact $name"
        pattern='(borrow_boundary_escape|BORROW_ESCAPE|ArrayDrop (requires|cannot|storage|release|conditional))'
        case "$name" in
            negative|double_negative|own_double_negative|own_duplicate_argument_negative|own_borrow_argument_negative|conditional_negative|own_conditional_negative)
                pattern='(move_from_released|MOVE_FROM_RELEASED|ArrayDrop conditional)' ;;
            slice_negative) pattern='(slice_storage_invalidation|SLICE_STORAGE_INVALIDATION|ArrayDrop cannot change Array storage.*Slice)' ;;
            temporary_negative) pattern='(array_drop_storage_requires_binding|ArrayDrop requires one named)' ;;
            owned_string_negative|nested_resource_negative|option_resource_negative) pattern='ArrayDrop requires plain value elements' ;;
            private_negative) pattern='(compiler_internal_builtin|CompilerRetireArrayStorage is restricted)' ;;
            shadow_negative) pattern='(reserved_builtin_name|builtin_name_reserved|PGY_SEM_REDECLARATION)' ;;
        esac
        grep -Eqi "$pattern" "$WORK_DIR/$name-$lane.out" "$WORK_DIR/$name-$lane.err" ||
            fail "$lane refusal lacked release diagnostic for $name"
    done
done
fi
if [[ "$STAGE" != native ]]; then
    pgy_selfhost_select_linked_runtime_compile_profile || fail "runtime compiler profile is invalid"
    "${PGY_SELFHOST_CLANG:-clang}" "${PGY_SELFHOST_RUNTIME_C_COMPILE_FLAGS[@]}" \
        "-I$ROOT_DIR/src" "-I$ROOT_DIR/src/runtime" -c "$ROOT_DIR/src/runtime/pgy_runtime_lib.c" \
        -o "$WORK_DIR/runtime.o" >"$WORK_DIR/runtime.compile.out" 2>"$WORK_DIR/runtime.compile.err" ||
        { cat "$WORK_DIR/runtime.compile.err" >&2; fail "runtime object compilation failed; evidence=$WORK_REL"; }
    cat >"$WORK_DIR/compiler-retirement.pgy" <<'PGY'
import "../../../tests/self_hosted/semantic/fixture/retired_owner/src/self_hosted/semantic/ast_collection/ast_collection_indexed_string_borrow_storage_lifetime_owner.pgy";

struct DropPair { first: Array<Int>; second: Array<Int>; }

func RetireFields(own pair: DropPair) -> Void {
    let first: Array<Int> = pair.first;
    let second: Array<Int> = pair.second;
    SemanticAstIndexedStringBorrowSourceStorageRetire(first);
    SemanticAstIndexedStringBorrowSourceStorageRetire(second);
}

func Main() -> Int {
    let flags: Array<Bool> = [true, false];
    let ids: Array<Int> = [4, 5];
    SemanticAstIndexedStringBorrowInvalidationStorageRetire(flags);
    SemanticAstIndexedStringBorrowSourceStorageRetire(ids);
    let left: Array<Int> = [1];
    let right: Array<Int> = [2];
    let pair: DropPair = DropPair(left, right);
    RetireFields(pair);
    Log(23);
    return 0;
}
PGY
    # A release on one path and an escape, alias or tail-call release on a
    # path that never reaches it.
    cat >"$WORK_DIR/release-paths.pgy" <<'PGY'
struct DropBox { values: Array<Int>; }

func MakeBox(stop: Bool) -> DropBox {
    let values: Array<Int> = [7];
    if stop { ArrayDrop(values); return DropBox([]); }
    let box: DropBox = DropBox(values);
    Log(box.values[0]);
    return box;
}

func Retire(own values: Array<Int>) -> Int {
    let first: Int = values[0];
    ArrayDrop(values);
    return first;
}

func Forward(own values: Array<Int>) -> Int { return Retire(values); }

func LocalTail() -> Int {
    let values: Array<Int> = [6];
    return Retire(values);
}

func Hold(own values: Array<Int>) -> Int {
    let spare: Array<Int> = [1];
    let box: DropBox = DropBox(spare);
    Log(box.values[0]);
    return Retire(values);
}

func LateRead(own values: Array<Int>) -> Int {
    let spare: Array<Int> = [9];
    let box: DropBox = DropBox(spare);
    ArrayDrop(values);
    return box.values[0];
}

func Doubled(own values: Array<Int>) -> Array<Int> {
    let first: Int = values[0];
    ArrayDrop(values);
    return [first, first];
}

func Tail(own values: Array<Int>, size: Int) -> Array<Int> {
    let first: Int = values[0];
    ArrayDrop(values);
    return [first, size];
}

func Main() -> Void {
    let empty: DropBox = MakeBox(true);
    Log(ArrayLength(empty.values));
    let full: DropBox = MakeBox(false);
    Log(full.values[0]);
    let forwarded: Array<Int> = [5];
    Log(Forward(forwarded));
    Log(LocalTail());
    let held: Array<Int> = [8];
    Log(Hold(held));
    let late: Array<Int> = [1];
    Log(LateRead(late));
    let seed: Array<Int> = [4];
    let twice: Array<Int> = Doubled(seed);
    Log(twice[1]);
    let head: Array<Int> = [3];
    let other: Array<Int> = [2, 2];
    let tail: Array<Int> = Tail(head, ArrayLength(other));
    Log(tail[1]);
}
PGY
    # On Linux every MIR input also runs under ASan.
    sanitize=()
    [[ "$(uname -s)" != Linux ]] || sanitize=(-fsanitize=address)
    # run_mir NAME EXPECTED: both general projections of one MIR input run.
    run_mir() {
        local name="$1" expected="$2" mir_hash backend suffix artifact executable
        local -a compile
        mir_hash="$(sha256sum "$WORK_DIR/$name.mir.json" | cut -d' ' -f1)"
        for backend in c llvm; do
            suffix=c
            [[ "$backend" == llvm ]] && suffix=ll
            artifact="$WORK_REL/$name-direct.$suffix"
            executable="$WORK_DIR/$name-direct-$backend.exe"
            (cd "$ROOT_DIR" && "$DRIVER" "--mir-json-backend=$backend" \
                "$WORK_REL/$name.mir.json" -o "$artifact") \
                >"$WORK_DIR/$name-direct-$backend.out" 2>"$WORK_DIR/$name-direct-$backend.err" ||
                fail "$name direct $backend projection refused"
            compile=("${PGY_SELFHOST_CC:-gcc}" -std=c11 -O0 -fwrapv -fno-strict-aliasing ${sanitize[@]+"${sanitize[@]}"} \
                "-I$ROOT_DIR/src" "-I$ROOT_DIR/src/runtime" -pthread "$ROOT_DIR/$artifact")
            if [[ "$backend" == llvm ]]; then
                [[ "${#sanitize[@]}" == 0 ]] || sed -i -E \
                    's/^(define [^{]*\))([^{]*)\{[[:space:]]*$/\1\2 sanitize_address {/' "$ROOT_DIR/$artifact"
                compile=("${PGY_SELFHOST_CLANG:-clang}" ${sanitize[@]+"${sanitize[@]}"} -x ir "$ROOT_DIR/$artifact" \
                    -x none "$WORK_DIR/runtime.o" -pthread -lm)
            fi
            "${compile[@]}" -o "$executable" >"$WORK_DIR/$name-direct-$backend.compile" 2>&1 ||
                fail "$name direct $backend compilation failed"
            ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 "$executable" \
                >"$WORK_DIR/$name-direct-$backend.run" 2>"$WORK_DIR/$name-direct-$backend.run.err" ||
                { cat "$WORK_DIR/$name-direct-$backend.run.err" >&2; fail "$name direct $backend run failed"; }
            [[ "$(tr -d '\r' <"$WORK_DIR/$name-direct-$backend.run")" == "$expected" ]] ||
                fail "$name direct $backend output mismatch"
            [[ "$(sha256sum "$WORK_DIR/$name.mir.json" | cut -d' ' -f1)" == "$mir_hash" ]] ||
                fail "$name direct $backend mutated producer MIR"
        done
    }
    for name in scalar own own_bool own_pair inout_write compiler-retirement release-paths; do
        source="$FIXTURES/public_array_drop_$name.pgy"
        [[ "$name" != compiler-retirement && "$name" != release-paths ]] || source="$WORK_REL/$name.pgy"
        (cd "$ROOT_DIR" && "$DRIVER" --emit-mir-json-verified \
            "$source" -o "$WORK_REL/$name.mir.json") \
            >"$WORK_DIR/$name.mir.out" 2>"$WORK_DIR/$name.mir.err" ||
            fail "$name public MIR producer refused"
        expected=5
        [[ "$name" == scalar ]] && expected=$'7\ntrue'
        [[ "$name" == own_bool ]] && expected=true
        [[ "$name" == own_pair ]] && expected=$'3\n4'
        [[ "$name" == inout_write ]] && expected=7
        [[ "$name" == compiler-retirement ]] && expected=23
        [[ "$name" == release-paths ]] && expected=$'0\n7\n7\n5\n6\n1\n8\n9\n4\n2'
        run_mir "$name" "$expected"
    done
    "${PYTHON_BIN:-python3}" - "$WORK_DIR" <<'PY'
import json
from pathlib import Path
import sys

work = Path(sys.argv[1])
artifact = json.loads((work / "compiler-retirement.mir.json").read_text(encoding="utf-8"))
routine = next(row for row in artifact["routines"]
               if row["name"] == "SemanticAstIndexedStringBorrowInvalidationStorageRetire")
routine["source_module_path"] = "tests/unregistered_owner.pgy"
(work / "mir-unregistered-retirement.mir.json").write_text(json.dumps(artifact), encoding="utf-8")
PY
    "${PYTHON_BIN:-python3}" "$ROOT_DIR/tests/self_hosted/parity/public_route/public_array_drop_mir_mutations.py" \
        "$WORK_DIR/scalar.mir.json" "$WORK_DIR/own.mir.json" "$WORK_DIR/own_pair.mir.json" "$WORK_DIR" \
        --paths "$WORK_DIR/release-paths.mir.json" --fields "$WORK_DIR/compiler-retirement.mir.json"
    run_mir mir-unread-holder $'0\n7\n7\n5\n6\n8\n8\n9\n4\n2'
    run_mir mir-operand-read-first $'0\n7\n7\n5\n6\n1\n8\n9\n4\n1'
    for mutation in mir-double-drop mir-use-after-drop mir-borrowed-forward mir-use-after-transfer mir-duplicate-own-argument \
        mir-escape-reaches-drop mir-holder-read-after mir-shared-fields mir-unregistered-retirement; do
        expected_stage=program_readiness=28
        [[ "$mutation" != mir-unregistered-retirement ]] || expected_stage=stage=builtin-call
        for backend in c llvm; do
            output="$WORK_REL/$mutation.$backend"
            printf 'preserved:%s:%s\n' "$mutation" "$backend" >"$ROOT_DIR/$output"
            if (cd "$ROOT_DIR" && "$DRIVER" "--mir-json-backend=$backend" \
                "$WORK_REL/$mutation.mir.json" -o "$output") \
                >"$WORK_DIR/$mutation-$backend.out" 2>"$WORK_DIR/$mutation-$backend.err"; then
                fail "direct $backend accepted $mutation"
            fi
            [[ "$(tr -d '\r\n' <"$ROOT_DIR/$output")" == "preserved:$mutation:$backend" ]] ||
                fail "direct $backend replaced rejected artifact $mutation"
            grep -Fq "$expected_stage" \
                "$WORK_DIR/$mutation-$backend.out" "$WORK_DIR/$mutation-$backend.err" ||
                fail "direct $backend refusal did not reach storage lifetime admission for $mutation"
        done
    done
fi
if [[ "$STAGE" == mir ]]; then
    echo "[$LABEL] PASS stage=mir (7 issued and 2 forged MIR inputs executed and 9 preserved-artifact refusals per C/LLVM backend; no source gate claimed)"
else
    echo "[$LABEL] PASS stage=$STAGE (native C/LLVM: 18 positives each, 2 of them declaration-order; all-stage source-C: 16 and public LLVM: 13; 32 preserved-artifact refusals per lane plus 2 native declaration-order refusals; all-stage also executes 7 issued and 2 forged MIR inputs and checks 9 MIR refusals per backend)"
fi
