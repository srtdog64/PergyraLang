#!/usr/bin/env bash
# The direct MIR sharing guard for record-held storage. Neither front end
# publishes a hand-off class for a record formal yet (decision 2026-11-16), so
# the direct MIR routes release no storage another holder can still reach and
# refuse a read through a name whose backing a callee may have moved. A read
# after a callee grew the record's storage through its by-value formal is
# refused on the default LLVM route and on both direct MIR backends without
# publishing an artifact. A formal member's returned backing stored at another
# path is refused in the front end, and both backends refuse a MIR document
# whose two stores have exchanged their paths. A local lent to a call whose result carries the loan out of the
# routine stays unreleased: the caller may read the loan. Those programs and
# the neighbours with the exact restore, a local loan and record Array fields
# run as native does under ASan, their leaks listed.
set -euo pipefail
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
source "$ROOT_DIR/tests/self_hosted/parity/linked_runtime_compile_profile_owner.sh"
pgy_selfhost_select_linked_runtime_compile_profile
pgy_prepend_windows_runtime_paths

LABEL="record-storage-sharing-guard"
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
CLANG="${PGY_SELFHOST_CLANG:-clang}"
CASES="tests/cases/function_param_flow_summary"
WORK_REL=".tmp/self_hosted/record_storage_sharing_guard"
WORK_DIR="$ROOT_DIR/$WORK_REL"

fail() { echo "[$LABEL] $*" >&2; exit 1; }
pgy_require_runnable_binary_here "$LABEL" "$PGY" || exit 1
pgy_require_runnable_binary_here "$LABEL" "$DRIVER" || exit 1
command -v "$CLANG" >/dev/null 2>&1 || fail "missing LLVM compiler: $CLANG"
mkdir -p "$WORK_DIR"
rm -rf "${WORK_DIR:?}"/*

source "$ROOT_DIR/tests/ownership/sanitizer_liveness_controls.bash"

pgy_lsan_calibrate "$WORK_DIR" llvm "$CLANG" detect_leaks=1:halt_on_error=1 use_stacks=0:use_registers=0:exitcode=0 0 -fsanitize=address || fail "LLVM sanitizer liveness calibration failed"

runtime_object="$WORK_DIR/pgy-runtime-lib.o"
"$CLANG" "${PGY_SELFHOST_RUNTIME_C_COMPILE_FLAGS[@]}" -I"$ROOT_DIR/src" -I"$ROOT_DIR/src/runtime" \
    -c "$ROOT_DIR/src/runtime/pgy_runtime_lib.c" -o "$runtime_object" >"$WORK_DIR/runtime.log" 2>&1 ||
    { cat "$WORK_DIR/runtime.log" >&2; fail "runtime object did not compile"; }

# refused NAME MESSAGE: no route publishes an artifact and each names MESSAGE.
refused() {
    local name="$1" message="$2" source="$CASES/$1.pgy" route output
    printf 'preserved:%s\n' "$name" >"$WORK_DIR/$name.default.ll"
    if (cd "$ROOT_DIR" && env -u PGY_NATIVE_PIPELINE PGY_SELF_DRIVER_BIN="$DRIVER" "$PGY" "$source" \
            --backend=llvm --emit-llvm -o "$WORK_REL/$name.default.ll") >"$WORK_DIR/$name.default.log" 2>&1; then
        fail "default LLVM admitted $name"
    fi
    # The launcher may remove the output path; it must not leave a module there.
    [[ ! -e "$WORK_DIR/$name.default.ll" ||
        "$(tr -d '\r\n' <"$WORK_DIR/$name.default.ll")" == "preserved:$name" ]] ||
        fail "default LLVM wrote an artifact for refused $name"
    grep -Fq "$message" "$WORK_DIR/$name.default.log" ||
        { tail -3 "$WORK_DIR/$name.default.log" >&2; fail "default LLVM refused $name for another reason"; }
    (cd "$ROOT_DIR" && "$DRIVER" --emit-mir-json-verified "$source" -o "$WORK_REL/$name.mir.json") \
        >"$WORK_DIR/$name.producer.log" 2>&1 || fail "the MIR producer refused $name"
    for route in c llvm; do
        output="$WORK_REL/$name.$route.artifact"
        printf 'preserved:%s:%s\n' "$name" "$route" >"$ROOT_DIR/$output"
        if (cd "$ROOT_DIR" && "$DRIVER" "--mir-json-backend=$route" "$WORK_REL/$name.mir.json" -o "$output") \
            >"$WORK_DIR/$name.$route.log" 2>&1; then
            fail "direct $route admitted $name"
        fi
        [[ "$(tr -d '\r\n' <"$ROOT_DIR/$output")" == "preserved:$name:$route" ]] ||
            fail "direct $route replaced the refused artifact of $name"
        grep -Fq "$message" "$WORK_DIR/$name.$route.log" ||
            { tail -3 "$WORK_DIR/$name.$route.log" >&2; fail "direct $route refused $name for another reason"; }
    done
}

# refused_in_source NAME BOUNDARY: the front end names BOUNDARY, so default
# LLVM and the MIR producer publish nothing.
refused_in_source() {
    local name="$1" boundary="$2" source="$CASES/$1.pgy" output
    for output in ll mir.json; do
        local -a command=("$PGY" "$source" --backend=llvm --emit-llvm)
        [[ $output == ll ]] || command=("$DRIVER" --emit-mir-json-verified "$source")
        if (cd "$ROOT_DIR" && env -u PGY_NATIVE_PIPELINE PGY_SELF_DRIVER_BIN="$DRIVER" "${command[@]}" \
                -o "$WORK_REL/$name.source.$output") >"$WORK_DIR/$name.source.$output.log" 2>&1; then
            fail "$name was admitted for $output"
        fi
        [[ ! -s "$WORK_DIR/$name.source.$output" ]] || fail "refused $name published $output"
        grep -Fq -- "- boundary: $boundary" "$WORK_DIR/$name.source.$output.log" ||
            { tail -3 "$WORK_DIR/$name.source.$output.log" >&2; fail "$name was refused for another reason"; }
    done
}

# exchanged_restore MESSAGE: a program stores a call's result where the call
# took it and a new value beside it. Both backends take its MIR and refuse the
# document in which the two stores have exchanged their paths.
exchanged_restore() {
    local message="$1" base="$WORK_DIR/exchanged_restore" rel="$WORK_REL/exchanged_restore" route
    sed 's/^    state\.left = returned;$/&\n    state.right = DeepRows([Row(3)]);/' \
        "$ROOT_DIR/$CASES/inout_member_lent_result_exact_restore_valid.pgy" >"$base.pgy"
    (cd "$ROOT_DIR" && "$DRIVER" --emit-mir-json-verified "$rel.pgy" -o "$rel.kept.json") \
        >"$base.producer.log" 2>&1 || { tail -3 "$base.producer.log" >&2; fail "the MIR producer refused the restore"; }
    python3 - "$base" <<'PY'
import json
import sys

base = sys.argv[1]
program = json.load(open(base + ".kept.json", encoding="utf-8"))
stores = {row["expr1"]: row for routine in program["routines"] for block in routine["blocks"]
          for row in block["instructions"] if row.get("expr1") in ("state.left", "state.right")}
left, right = stores["state.left"], stores["state.right"]
for lane in ("expr1", "expr1_graph"):
    left[lane], right[lane] = right[lane], left[lane]
json.dump(program, open(base + ".exchanged.json", "w", encoding="utf-8"), separators=(",", ":"))
PY
    for route in c llvm; do
        (cd "$ROOT_DIR" && "$DRIVER" "--mir-json-backend=$route" "$rel.kept.json" -o "$rel.kept.$route") \
            >"$base.kept.$route.log" 2>&1 ||
            { tail -3 "$base.kept.$route.log" >&2; fail "direct $route refused the restore"; }
        if (cd "$ROOT_DIR" && "$DRIVER" "--mir-json-backend=$route" "$rel.exchanged.json" \
                -o "$rel.exchanged.$route") >"$base.exchanged.$route.log" 2>&1; then
            fail "direct $route admitted exchanged stores"
        fi
        [[ ! -s "$base.exchanged.$route" ]] || fail "direct $route published exchanged stores"
        grep -Fq "$message" "$base.exchanged.$route.log" ||
            { tail -3 "$base.exchanged.$route.log" >&2; fail "direct $route refused the stores for another reason"; }
    done
}

# admitted PATH LEAK: default LLVM runs PATH as native does with no ASan
# error. LeakSanitizer reports exactly LEAK (empty: nothing); the listed
# leaks belong to the front-end record hand-off gap.
admitted() {
    local source="$1" expected_leak="$2" name leak
    name="$(printf '%s' "$source" | tr '/.' '__')"
    (cd "$ROOT_DIR" && "$PGY" --native-pipeline --backend=c "$source" -o "$WORK_REL/$name.native.exe") \
        >"$WORK_DIR/$name.native.log" 2>&1 || fail "native refused $source"
    "$WORK_DIR/$name.native.exe" </dev/null 2>/dev/null | tr -d '\r' >"$WORK_DIR/$name.expected" || true
    (cd "$ROOT_DIR" && env -u PGY_NATIVE_PIPELINE PGY_SELF_DRIVER_BIN="$DRIVER" "$PGY" "$source" \
        --backend=llvm --emit-llvm -o "$WORK_REL/$name.ll") >"$WORK_DIR/$name.llvm.log" 2>&1 ||
        { tail -3 "$WORK_DIR/$name.llvm.log" >&2; fail "default LLVM refused $source"; }
    sed -E 's/^(define [^{]*\))([^{]*)\{[[:space:]]*$/\1\2 sanitize_address {/' \
        "$WORK_DIR/$name.ll" >"$WORK_DIR/$name.asan.ll"
    "$CLANG" -g -O0 -fsanitize=address -x ir "$WORK_DIR/$name.asan.ll" -x none "$runtime_object" \
        -pthread -lm -o "$WORK_DIR/$name.exe" >"$WORK_DIR/$name.cc.log" 2>&1 ||
        { cat "$WORK_DIR/$name.cc.log" >&2; fail "LLVM artifact for $source did not compile"; }
    ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 LSAN_OPTIONS=use_stacks=0:use_registers=0:exitcode=0 \
        "$WORK_DIR/$name.exe" </dev/null 2>"$WORK_DIR/$name.err" | tr -d '\r' >"$WORK_DIR/$name.run" ||
        { cat "$WORK_DIR/$name.err" >&2; fail "$source failed under ASan"; }
    ! grep -Eq 'ERROR: AddressSanitizer|runtime error:' "$WORK_DIR/$name.err" ||
        { cat "$WORK_DIR/$name.err" >&2; fail "$source reported a memory error"; }
    leak="$(pgy_lsan_exact_summary "$WORK_DIR/$name.err")" ||
        { cat "$WORK_DIR/$name.err" >&2; fail "invalid sanitizer report"; }
    [[ "$leak" == "$expected_leak" ]] || fail "$source leak '$leak' differs from the listed '$expected_leak'"
    cmp -s "$WORK_DIR/$name.expected" "$WORK_DIR/$name.run" || fail "$source output differs from native"
}

# Verify source retention before MIR is published. Raw MIR is not a source proof.
# The renamed case and native-admitted controls avoid spelling-based matching
# and ensure this narrow source refusal does not become a blanket restriction.
retained_descriptor_source_admission() {
    local source="$1" expected="$2" name="$3" route rc output
    local native_message="Array argument call requires preserved array storage; a prior call may retain or rebind the descriptor"
    local diagnostic="retained_uncopyable_nominal_array_reused"
    if (cd "$ROOT_DIR" && "$PGY" "$source" --native-pipeline --emit-c -o "$WORK_REL/$name.native.c") \
        >"$WORK_DIR/$name.native.log" 2>&1; then rc=0; else rc=$?; fi
    [[ "$rc" == "$expected" ]] || fail "$name native source status $rc, expected $expected"
    if [[ "$expected" == 1 ]]; then
        [[ ! -e "$WORK_DIR/$name.native.c" ]] || fail "native published refused $name"
        grep -Fq -- "$native_message" "$WORK_DIR/$name.native.log" || fail "native diagnostic missing for $name"
    else
        [[ -s "$WORK_DIR/$name.native.c" ]] || fail "native did not publish $name"
    fi
    for route in mir c llvm; do
        output="$WORK_REL/$name.$route.artifact"
        local -a args
        case "$route" in
            mir) args=(--emit-mir-json-verified "$source" -o "$output");;
            c) args=(--emit-c-artifact-verified "$source" "$output");;
            llvm) args=(--emit-source-llvm-ir-verified "$source" -o "$output");;
        esac
        if (cd "$ROOT_DIR" && "$DRIVER" "${args[@]}") >"$WORK_DIR/$name.$route.log" 2>&1; then rc=0; else rc=$?; fi
        [[ "$rc" == "$expected" ]] || fail "$name $route source status $rc, expected $expected"
        if [[ "$expected" == 1 ]]; then
            [[ ! -e "$ROOT_DIR/$output" ]] || fail "$route published refused $name"
            grep -Fq -- "Code: borrow_boundary_escape" "$WORK_DIR/$name.$route.log" &&
                grep -Fq -- "- boundary: $diagnostic" "$WORK_DIR/$name.$route.log" ||
                fail "$route exact retained-source diagnostic missing for $name"
        else
            [[ -s "$ROOT_DIR/$output" ]] || fail "$route did not publish $name"
            ! grep -Fq -- "$diagnostic" "$WORK_DIR/$name.$route.log" || fail "$route wrongly diagnosed $name"
        fi
    done
}

retained_source="$CASES/array_descriptor_uncopyable_kept_then_read_invalid.pgy"
sed -e 's/Keep/Retain/g' -e 's/Pair/Entry/g' -e 's/Holder/BufferBox/g' -e 's/rows/entries/g' \
    -e 's/holder/box/g' -e 's/Count/CountFreshAliasShape/g' -e 's/Twice/Observe/g' \
    "$ROOT_DIR/$retained_source" >"$WORK_DIR/retained-renamed.pgy"
sed '/^    holder\.rows = rows;$/d' "$ROOT_DIR/$retained_source" >"$WORK_DIR/retained-read-only.pgy"
sed 's/return n + Count(rows) + ArrayLength(holder.rows);/return n + ArrayLength(holder.rows);/' \
    "$ROOT_DIR/$retained_source" >"$WORK_DIR/retained-no-later-read.pgy"
for variant in retained-renamed retained-read-only retained-no-later-read; do
    ! cmp -s "$ROOT_DIR/$retained_source" "$WORK_DIR/$variant.pgy" || fail "$variant transformation did not change source"
done
grep -Fq 'func CountFreshAliasShape(' "$WORK_DIR/retained-renamed.pgy" || fail "retained rename was not applied"
retained_descriptor_source_admission "$retained_source" 1 retained-original
retained_descriptor_source_admission "$WORK_REL/retained-renamed.pgy" 1 retained-renamed
retained_descriptor_source_admission "$WORK_REL/retained-read-only.pgy" 0 retained-read-only
retained_descriptor_source_admission "$WORK_REL/retained-no-later-read.pgy" 0 retained-no-later-read

refused default_aggregate_move_branch_use_invalid \
    "storage is reached through a name after its backing was grown"
refused_in_source inout_member_lent_result_wrong_restore_invalid unproved_exclusive_member_mutation
exchanged_restore \
    "member rebind stores a formal member's returned backing at another path"
admitted "$CASES/array_push_loan_past_owner_landed_valid.pgy" '68 byte(s) leaked in 3 allocation(s).'
admitted "$CASES/inout_owned_param_input_return_moves_landed_valid.pgy" '8 byte(s) leaked in 1 allocation(s).'
admitted "$CASES/option_ref_loan_returned_read_valid.pgy" '8 byte(s) leaked in 1 allocation(s).'
admitted "$CASES/inout_member_lent_result_exact_restore_valid.pgy" ''
admitted "$CASES/array_push_loan_local_view_valid.pgy" '32 byte(s) leaked in 1 allocation(s).'
admitted "$CASES/default_struct_field_move_sibling_use_valid.pgy" '136 byte(s) leaked in 2 allocation(s).'
admitted "$CASES/option_none_ref_loan_returned_landed_valid.pgy" '8 byte(s) leaked in 1 allocation(s).'
admitted tests/cases/backend_compare/class_with_array_param/main.pgy ''
admitted tests/cases/backend_compare/array_insertion_sort/main.pgy ''
admitted tests/cases/backend_compare/enum_match_array_loop/main.pgy ''

bash "$ROOT_DIR/tests/self_hosted/parity/ownership/collection_field_cleanup_owner.sh"

echo "[$LABEL] PASS: 1 record-held read refused on default LLVM and direct C/LLVM, 1 store at another path refused in the front end and in an exchanged MIR document; 10 neighbours equal to native under ASan, leaks listed; 2 retained descriptors refused and 2 source controls admitted"
