#!/usr/bin/env bash
# Verify real descriptor writeback and retirement after both MIR projections.
set -euo pipefail
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
cd "$ROOT_DIR"
source tests/pgy_binary_path_helpers.sh
source tests/self_hosted/parity/linked_runtime_compile_profile_owner.sh
pgy_prepend_windows_runtime_paths
pgy_selfhost_select_linked_runtime_compile_profile

DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
CLANG="${PGY_SELFHOST_CLANG:-clang}"
cases=tests/self_hosted/parity/fixture/collection_field_cleanup
mkdir -p .tmp/self_hosted
work="$(mktemp -d .tmp/self_hosted/collection-field-cleanup.XXXXXX)"
echo "[collection-field-cleanup] evidence $work"
flags=(-g -O0 -fwrapv -fno-strict-aliasing -fsanitize=address,undefined -fno-omit-frame-pointer -Isrc -Isrc/runtime -pthread)
"$CLANG" "${PGY_SELFHOST_RUNTIME_C_COMPILE_FLAGS[@]}" "${flags[@]}" -c src/runtime/pgy_runtime_lib.c \
    -o "$work/runtime.o" >"$work/runtime.log" 2>&1 || { cat "$work/runtime.log" >&2; exit 1; }

# check_output NAME OUTPUT [LEAK]: LEAK is LeakSanitizer's exact summary.
check_output() {
    local name="$1" base="$work/$1" backend listed="${3:-}" leak lsan=use_stacks=0:use_registers=0
    [[ -z "$listed" ]] || lsan="$lsan:exitcode=0"
    printf '%b\n' "$2" >"$base.expected"
    if [[ $name != loop_generation ]]; then
        "$PGY" --native-pipeline --backend=c "$cases/$name.pgy" -o "$base.native" \
            >"$base.native.log" 2>&1 || { cat "$base.native.log" >&2; exit 1; }
        "$base.native" | tr -d '\r' >"$base.native.run"
        diff -u "$base.expected" "$base.native.run"
    fi
    "$DRIVER" --emit-mir-json-verified "$cases/$name.pgy" -o "$base.json"
    for backend in c llvm; do
        "$DRIVER" "--mir-json-backend=$backend" "$base.json" -o "$base.$backend"
        if [[ $backend == c ]]; then
            inputs=(-x c "$base.c")
        else
            sed -E 's/^(define [^{]*\))([^{]*)\{[[:space:]]*$/\1\2 sanitize_address {/' \
                "$base.llvm" >"$base.asan.ll"
            inputs=(-x ir "$base.asan.ll" -x none "$work/runtime.o")
        fi
        "$CLANG" "${flags[@]}" "${inputs[@]}" -lm -o "$base.$backend.exe" \
            >"$base.$backend.build" 2>&1 || { cat "$base.$backend.build" >&2; exit 1; }
        ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 LSAN_OPTIONS="$lsan" \
            UBSAN_OPTIONS=halt_on_error=1 "$base.$backend.exe" 2>"$base.$backend.err" |
            tr -d '\r' >"$base.$backend.run" || { cat "$base.$backend.err" >&2; exit 1; }
        diff -u "$base.expected" "$base.$backend.run"
        leak="$(sed -n -E 's/^SUMMARY: AddressSanitizer: ([0-9]+ byte.*)$/\1/p' "$base.$backend.err")"
        [[ "$leak" == "$listed" ]] || { echo "$name $backend leak '$leak' differs from the listed '$listed'" >&2; exit 1; }
    done
    echo "[collection-field-cleanup] $name C and LLVM passed"
}

refuse_source() {
    local base="$work/$1"
    printf 'keep\n' >"$base.json"
    if "$DRIVER" --emit-mir-json-verified "$cases/$1.pgy" -o "$base.json" >"$base.log" 2>&1; then
        echo "unexpected source admission for $1" >&2
        exit 1
    fi
    grep -Fq "$2" "$base.log" || { cat "$base.log" >&2; exit 1; }
    [[ $(cat "$base.json") == keep ]]
}

refuse_projection() {
    "$DRIVER" --emit-mir-json-verified "$cases/$1.pgy" -o "$work/$1.json"
    refuse_mir "$1" "$2"
}

refuse_mir() {
    local base="$work/$1" backend
    for backend in c llvm; do
        printf 'keep\n' >"$base.$backend"
        if "$DRIVER" "--mir-json-backend=$backend" "$base.json" -o "$base.$backend" \
                >"$base.$backend.log" 2>&1; then
            echo "unexpected $backend admission for $1" >&2
            exit 1
        fi
        grep -Fq "$2" "$base.$backend.log" || { cat "$base.$backend.log" >&2; exit 1; }
        [[ $(cat "$base.$backend") == keep ]]
    done
}

check_output nested_forward 'before\nitem16\nother'
check_output returned_rebind 'before\nnew'
check_output returned_value 'before\nnew'
check_output local_return 'initial\nnew'
check_output owned_string_result 'item1'
check_output map_growth '100\n801'
check_output map_string_arguments 'name8'
# Native transition validation rejects the next empty birth in this variant.
check_output loop_generation '1\n1\n2\n2'
check_output loop_return '0\n1\n1\n1\n1\n-1'
check_output loop_nested '0\n1\n1\n1\n1\n-1'
check_output loop_view '0\n1\n1\n1\n1\n-1'
check_output slot_read 'before!\nbefore'
check_output slot_return 'before\nbefore'
check_output match_independent 'local note\n7'
check_output log_results 'row1\nkeep\nborrowed'
check_output fresh_text '9\nabcdef'
check_output own_int_ref '2'
check_output phi_release '5'
check_output selector_binding '14'
check_output selector_live '14'
python3 - "$work" <<'PYMIR'
import json
import sys
from pathlib import Path

work = Path(sys.argv[1])
program = json.loads((work / "selector_live.json").read_text())
routine = next(r for r in program["routines"] if r["name"] == "Sum")
ops = [op for block in routine["blocks"] for op in block["instructions"]]
binding = next(op["local_ref"] for op in ops
               if op["kind"] == "loop-init" and op["arg0"] == "binding")
row, selector = next((op, node["right"]) for op in ops
    if any(r["ref"] == binding for r in op.get("expr0_local_refs", []))
    for node in (op.get("expr0_graph") or {}).get("nodes", [])
    if node["kind"] == "member_access")
refs = row["expr0_local_refs"]
[iterator] = [r for r in refs if r["ref"] == binding]
if iterator["node"] == selector:
    raise SystemExit("member name stole the loop reference")
for name, changed in [
    ("selector_forged", refs + [{"node": selector, "ref": binding}]),
    ("iteration_missing", [r for r in refs if r != iterator]),
]:
    row["expr0_local_refs"] = sorted(changed, key=lambda r: r["node"])
    (work / (name + ".json")).write_text(json.dumps(program, separators=(",", ":")))
PYMIR
refuse_mir selector_forged 'range LocalRef binding is invalid'
refuse_mir iteration_missing 'range LocalRef binding is invalid'
refuse_source phi_released_read 'ArrayDrop: binding was moved or released'
refuse_source phi_rebind 'ArrayDrop cannot release an aliased or escaped descriptor'
check_output own_inout '2\n9'
check_output own_record '3\n4'
check_output map_consume '0\n1\n3'
check_output map_inout 'true\n86'
refuse_source static_text 'Code: borrow_boundary_escape'
refuse_projection map_later 'target_name=Consume'
refuse_projection map_write 'target_name=Consume'
refuse_projection map_escape 'target_name=Forward'
refuse_projection map_repeat 'target_name=Consume'
refuse_projection slot_write 'scalar terminal return is invalid: routine=2'
refuse_projection slot_forward 'scalar terminal return is invalid: routine=2'
refuse_projection slot_compound 'scalar terminal return is invalid: routine=2'
refuse_projection slot_alias 'stage=direct-call'
refuse_projection match_loan 'cell Clone backing has an unproved use outside its frame'
refuse_projection loop_view_borrow 'stage=collection_ownership_transition'
refuse_projection loop_mixed 'stage=collection_ownership_transition'
refuse_source loop_return_later 'Code: move_from_released'
refuse_source live_alias 'Code: move_from_released'
refuse_source readonly 'Code: immutable_field_write'
refuse_source shared_map 'Code: borrow_boundary_escape'
refuse_source temporary 'Code: ast_artifact_invalid'
refuse_source loop_carried 'Code: borrow_boundary_escape'
# Nobody returns the grown field, so no exit releases it. The caller may not
# read the field its callee may have moved.
check_output discarded_owner 'put' '144 byte(s) leaked in 4 allocation(s).'
refuse_projection discarded_owner_read 'storage is reached through a name after its backing was grown'
refuse_projection live_source 'storage is reached through a name after its backing was grown'
echo '[collection-field-cleanup] refusals preserved prior outputs'
