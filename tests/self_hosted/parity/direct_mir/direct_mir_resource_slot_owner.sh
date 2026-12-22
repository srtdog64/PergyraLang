#!/usr/bin/env bash
# Slot<T> values on the general MIR route of the installed driver's default
# LLVM leg. A slot local's storage comes from the MIR ABI-layout row its
# definition carries; ClaimSlot/Read/Write/Release call the runtime-call
# registry rows the instruction carries; a `ref` slot parameter passes the
# container's address. This gate checks that:
# - programs the general route refused (locals, ref parameters, loops, each
#   scalar payload width) compile on the default LLVM leg and print what
#   native LLVM prints;
# - projected MIR whose slot definition lost its ABI-layout row, carries a
#   mutated layout ID, or lost the Read row of a nested call is refused by
#   --mir-json-backend=c and =llvm and publishes nothing.
set -euo pipefail

unset PGY_NATIVE_PIPELINE

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
pgy_prepend_windows_runtime_paths

LABEL="self-host-direct-mir-resource-slot"
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
PYTHON_BIN="${PYTHON_BIN:-$(command -v python3 || command -v python || true)}"
WORK_REL=".tmp/self_hosted/direct_mir_resource_slot"
WORK_DIR="$ROOT_DIR/$WORK_REL"

fail() { echo "[$LABEL] $*" >&2; exit 1; }
pgy_require_runnable_binary_here "$LABEL" "$PGY" || exit 1
pgy_require_runnable_binary_here "$LABEL" "$DRIVER" || exit 1
[[ -n "$PYTHON_BIN" ]] || fail "python is required"

rm -rf "$WORK_DIR"
mkdir -p "$WORK_DIR"

FIXTURE=tests/self_hosted/fixtures/resource_slot_general_route.pgy
PROGRAMS=(
    "$FIXTURE"
    tests/self_hosted/fixtures/resource_slot_loop_claim.pgy
    examples/ownership_demo.pgy
    tests/cases/backend_compare/three_slots_cross_update/main.pgy
    tests/cases/backend_compare/while_loop_slot_read/main.pgy
    tests/cases/backend_compare/helper_ref_slot_in_while/main.pgy
    tests/cases/backend_compare/early_return_while_slot/main.pgy
    tests/cases/backend_compare/helper_local_while_slot/main.pgy
)

build() {
    local program="$1" leg="$2" out_rel="$3"
    local flags=(--backend=llvm)
    [[ "$leg" == native ]] && flags=(--native-pipeline --backend=llvm)
    (cd "$ROOT_DIR" && PGY_SELF_DRIVER_BIN="$DRIVER" "$PGY" "$program" "${flags[@]}" -o "$out_rel") \
        >"$ROOT_DIR/$out_rel.log" 2>&1
}

for program in "${PROGRAMS[@]}"; do
    name="$(echo "$program" | tr '/.' '__')"
    for leg in native default; do
        out_rel="$WORK_REL/$name.$leg.exe"
        build "$program" "$leg" "$out_rel" ||
            { tail -20 "$ROOT_DIR/$out_rel.log" >&2; fail "$leg LLVM refused $program"; }
        [[ -x "$ROOT_DIR/$out_rel" ]] || fail "$leg LLVM published no binary for $program"
        "$ROOT_DIR/$out_rel" </dev/null | tr -d '\r' >"$WORK_DIR/$name.$leg.out" ||
            fail "$leg LLVM $program exited non-zero"
    done
    [[ -s "$WORK_DIR/$name.native.out" ]] || fail "native LLVM printed nothing for $program"
    cmp -s "$WORK_DIR/$name.native.out" "$WORK_DIR/$name.default.out" || {
        diff "$WORK_DIR/$name.native.out" "$WORK_DIR/$name.default.out" >&2 || true
        fail "default LLVM output of $program differs from native LLVM"; }
done

project() {
    local mir_rel="$1" output_rel="$2" backend="$3"
    (cd "$ROOT_DIR" && "$DRIVER" "--mir-json-backend=$backend" "$mir_rel" -o "$output_rel") \
        >"$ROOT_DIR/$output_rel.log" 2>&1
}

mir_rel="$WORK_REL/program.mir.json"
(cd "$ROOT_DIR" && "$DRIVER" --emit-mir-json-verified "$FIXTURE" -o "$mir_rel") \
    >"$WORK_DIR/mir.log" 2>&1 || { cat "$WORK_DIR/mir.log" >&2; fail "MIR production failed"; }
for backend in c llvm; do
    project "$mir_rel" "$WORK_REL/program.$backend" "$backend" ||
        { tail -20 "$ROOT_DIR/$WORK_REL/program.$backend.log" >&2; fail "$backend refused unmutated slot MIR"; }
    [[ -s "$ROOT_DIR/$WORK_REL/program.$backend" ]] || fail "unmutated slot MIR published no $backend"
done

for mutation in layout-removed layout-id read-row-removed; do
    mutated_rel="$WORK_REL/$mutation.mir.json"
    "$PYTHON_BIN" - "$ROOT_DIR/$mir_rel" "$mutation" "$ROOT_DIR/$mutated_rel" <<'PY'
import json, sys
document = json.load(open(sys.argv[1], encoding="utf-8"))
mutation = sys.argv[2]
main = [r for r in document["routines"] if r["name"] == "Main"]
if len(main) != 1:
    raise SystemExit("fixture has no single Main")
instructions = [i for b in main[0]["blocks"] for i in b["instructions"]]
claims = [i for i in instructions if i.get("kind") == "def" and i.get("abi_type_name") == "Slot<Int>"]
if not claims or claims[0].get("abi_layout") is None:
    raise SystemExit("Main has no Slot<Int> definition with an ABI-layout row")
if mutation == "layout-removed":
    claims[0]["abi_layout"] = None
elif mutation == "layout-id":
    claims[0]["abi_layout_id"] = claims[0]["abi_layout_id"] + 1
else:
    nested = [i for i in instructions if i.get("runtime_call_abi", {}) and
              i["runtime_call_abi"].get("operation") == "Write" and
              [a for a in i.get("runtime_call_abi_aux") or [] if a.get("operation") == "Read"]]
    if not nested:
        raise SystemExit("Main has no Write carrying a Read row")
    nested[0]["runtime_call_abi_aux"] = [a for a in nested[0]["runtime_call_abi_aux"]
                                         if a.get("operation") != "Read"]
    if not nested[0]["runtime_call_abi_aux"]:
        del nested[0]["runtime_call_abi_aux"]
json.dump(document, open(sys.argv[3], "w", encoding="utf-8"), separators=(",", ":"))
PY
    for backend in c llvm; do
        output_rel="$WORK_REL/$mutation.$backend"
        if project "$mutated_rel" "$output_rel" "$backend"; then
            fail "--mir-json-backend=$backend accepted the $mutation mutation"
        fi
        [[ ! -e "$ROOT_DIR/$output_rel" ]] || fail "--mir-json-backend=$backend published $mutation"
    done
done

echo "[$LABEL] PASS: ${#PROGRAMS[@]} slot programs equal to native LLVM on the default LLVM leg; 3 MIR mutations refused on C and LLVM"
