#!/usr/bin/env bash
# Two wrong outputs of the default C route (MIR lowered back to source text
# and compiled by the AST C emitter), closed against native C.
#
# Float text: native stores Float as C float and prints Float and Double
# with "%g". The AST route declared Float as double and printed it through
# the Int formatter, so -3.5 printed as -3 and 1.1 + 2.2 kept double
# precision. The Float row of the ABI layout table now says float, and
# ToString of a Float or Double calls the floating text runtime.
#
# Nested defer: the exact scalar source scope now reaches the same direct
# GraphPlan refusal as raw MIR, not the old AST C nested-block diagnostic.
# A registration must dominate each exit it reaches and cannot recur on a
# loop. A runtime branch without registration on every path to its exit
# and a recurring loop registration are still refused without artifacts.
# Literal-false folding and top-level defer behavior remain native-equal.
set -euo pipefail

unset PGY_NATIVE_PIPELINE

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
pgy_prepend_windows_runtime_paths

LABEL="default-c-float-text-and-nested-defer"
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
WORK_REL=".tmp/self_hosted/default_c_float_text_and_nested_defer"
WORK_DIR="$ROOT_DIR/$WORK_REL"
CASES="tests/cases/backend_compare"

fail() { echo "[$LABEL] $*" >&2; exit 1; }
pgy_require_runnable_binary_here "$LABEL" "$PGY" || exit 1
pgy_require_runnable_binary_here "$LABEL" "$DRIVER" || exit 1
rm -rf "$WORK_DIR"
mkdir -p "$WORK_DIR"

run_pair() {
    local name="$1" source="$2" native default
    (cd "$ROOT_DIR" && "$PGY" "$source" --native-pipeline --backend=c -o "$WORK_REL/$name-native.exe") \
        >"$WORK_DIR/$name-native.log" 2>&1 || { tail -20 "$WORK_DIR/$name-native.log" >&2; fail "native C refused $name"; }
    (cd "$ROOT_DIR" && PGY_SELF_DRIVER_BIN="$DRIVER" "$PGY" "$source" --backend=c -o "$WORK_REL/$name-default.exe") \
        >"$WORK_DIR/$name-default.log" 2>&1 || { tail -20 "$WORK_DIR/$name-default.log" >&2; fail "default C refused $name"; }
    [[ -x "$WORK_DIR/$name-default.exe" ]] || fail "default C left no binary for $name"
    native="$("$WORK_DIR/$name-native.exe" < /dev/null | tr -d '\r')"
    default="$("$WORK_DIR/$name-default.exe" < /dev/null | tr -d '\r')"
    [[ "$default" == "$native" ]] || fail "$name: default C printed '$default', native C '$native'"
    printf '%s' "$native"
}

refused_nested_defer() {
    local name="$1" source="$2" block="$3" row="$4" native_expected="$5"
    local status backend ext leaf output mir
    local diagnostic="CODEGEN ERROR: direct MIR scalar CFG program routine admission stage is invalid: stage=defer_exit ordinal=0 block=$block row=$row source=AST_DEFER_STMT"

    # Native admission is observed, never execute these negatives. Runtime
    # branch defer is native-refused; the loop is native-admitted only.
    for backend in c llvm; do
        ext=c
        [[ "$backend" != llvm ]] || ext=ll
        output="$WORK_REL/$name-native.$ext"
        status=0
        (cd "$ROOT_DIR" && "$PGY" --native-pipeline "$source" "--emit-$backend" -o "$output") \
            >"$WORK_DIR/$name-native-$backend.log" 2>&1 || status=$?
        if [[ "$native_expected" == refused ]]; then
            [[ "$status" == 1 && ! -e "$ROOT_DIR/$output" ]] ||
                fail "native $backend $name no longer refuses without an artifact"
            grep -Fq 'defer inside dynamic if control is not beta-stable' "$WORK_DIR/$name-native-$backend.log" ||
                fail "native $backend $name refused for another reason"
        else
            [[ "$status" == 0 && -s "$ROOT_DIR/$output" ]] ||
                fail "native $backend $name no longer admits the exact loop"
        fi
    done

    # Keep the original public default-C request, now require the exact
    # direct refusal class rather than permitting any arbitrary failure.
    status=0
    (cd "$ROOT_DIR" && PGY_SELF_DRIVER_BIN="$DRIVER" "$PGY" "$source" --backend=c \
        -o "$WORK_REL/$name-default.exe") >"$WORK_DIR/$name-default.log" 2>&1 || status=$?
    [[ "$status" == 1 && ! -e "$WORK_DIR/$name-default.exe" ]] ||
        fail "default C $name admitted, crashed or published an artifact"
    grep -Fq "$diagnostic" "$WORK_DIR/$name-default.log" ||
        { tail -20 "$WORK_DIR/$name-default.log" >&2; fail "$name was refused for another reason"; }

    mir="$WORK_REL/$name.mir.json"
    (cd "$ROOT_DIR" && "$DRIVER" --emit-mir-json-verified "$source" -o "$mir") \
        >"$WORK_DIR/$name-mir.log" 2>&1 || fail "$name has no verified canonical MIR"
    python3 - "$ROOT_DIR/$mir" "$block" "$row" "$name" <<'PYDEFER'
import json
import sys

doc = json.load(open(sys.argv[1], encoding="utf-8"))
registration, absolute_row = map(int, sys.argv[2:4])
routines = doc["routines"]
assert len(routines) == 1 and routines[0]["name"] == "Main"
blocks = routines[0]["blocks"]
by_id = {b["id"]: b for b in blocks}
assert len(by_id) == len(blocks)
rows = [(b["id"], i) for b in blocks for i in b["instructions"]]
matches = [(at, bid, i) for at, (bid, i) in enumerate(rows)
           if i.get("source_type") == "AST_DEFER_STMT"]
assert len(matches) == 1
at, bid, inst = matches[0]
assert at == absolute_row and bid == registration
assert inst["kind"] == "stmt" and inst["arg0"] == "Log"
assert by_id[registration]["reachable"]
def edges(bid):
    return [by_id[bid][k] for k in ("succ_true", "succ_false") if k in by_id[bid]]
def reached(starts, excluded=None):
    todo, seen = list(starts), set()
    while todo:
        at = todo.pop()
        if at == excluded or at in seen:
            continue
        assert at in by_id
        seen.add(at)
        todo.extend(edges(at))
    return seen
if sys.argv[4] == "runtime_branch_defer":
    # The registration reaches a terminal also reachable without it.
    bypass = reached([0], registration)
    through = reached([registration])
    assert any(not edges(b) for b in bypass & through)
else:
    assert sys.argv[4] == "loop_defer_continue_current"
    assert registration in reached(edges(registration))
PYDEFER

    # Both current-source and raw backends must give the exact same refusal
    # and publish nothing. No refused target (including native) is run.
    for leaf in source-c default-c source-llvm raw-c raw-llvm; do
        local -a args
        output=""
        case "$leaf" in
            source-c) output="$WORK_REL/$name-source.c"; args=(--emit-c-artifact-verified "$source" "$output");;
            default-c) args=("$source");;
            source-llvm) output="$WORK_REL/$name-source.ll"; args=(--emit-source-llvm-ir-verified "$source" -o "$output");;
            raw-c) output="$WORK_REL/$name-raw.c"; args=(--mir-json-backend=c "$mir" -o "$output");;
            raw-llvm) output="$WORK_REL/$name-raw.ll"; args=(--mir-json-backend=llvm "$mir" -o "$output");;
        esac
        status=0
        (cd "$ROOT_DIR" && "$DRIVER" "${args[@]}") >"$WORK_DIR/$name-$leaf.out" \
            2>"$WORK_DIR/$name-$leaf.err" || status=$?
        [[ "$status" == 1 ]] || fail "$leaf $name accepted or crashed"
        printf '%s\n' "$diagnostic" | cmp -s - "$WORK_DIR/$name-$leaf.out" ||
            fail "$leaf $name did not issue the exact defer_exit refusal"
        [[ ! -s "$WORK_DIR/$name-$leaf.err" ]] || fail "$leaf $name wrote unexpected stderr"
        [[ -z "$output" || ! -e "$ROOT_DIR/$output" ]] || fail "$leaf $name published an artifact"
    done
}

for name in float_arith_chain float_to_string_precision long_unary_minus mixed_param_types; do
    run_pair "$name" "$CASES/$name/main.pgy" > /dev/null
done
out="$(run_pair float_unary_minus "$CASES/float_unary_minus/main.pgy" | tr '\n' ' ')"
[[ "$out" == "-3.5 -3 -4.5" ]] || fail "float_unary_minus printed '$out'"

mkdir -p "$WORK_DIR/runtime_branch_defer"
cat > "$WORK_DIR/runtime_branch_defer/main.pgy" <<'EOF'
func Main() -> Void {
    let skip: Bool = false;
    if skip {
        defer {
            Log(1);
        };
    }
    Log(2);
}
EOF
refused_nested_defer runtime_branch_defer "$WORK_REL/runtime_branch_defer/main.pgy" 1 2 refused
refused_nested_defer loop_defer_continue_current "$CASES/loop_defer_continue_current/main.pgy" 2 3 admitted
[[ "$(run_pair branch_defer_skipped "$CASES/branch_defer_skipped/main.pgy")" == "2" ]] ||
    fail "branch_defer_skipped ran the defer under if false"

[[ "$(run_pair defer_scope_exit "$CASES/defer_scope_exit/main.pgy" | tr '\n' ' ')" == "2 1" ]] ||
    fail "defer_scope_exit did not run its defer at routine exit"
run_pair multi_defer_param_write "$CASES/multi_defer_param_write/main.pgy" > /dev/null

echo "[$LABEL] PASS: five Float/Double programs print as native C, nested defers are refused, a defer under if false is dropped as on native, top-level defers run at exit"
