#!/usr/bin/env bash
# Loops that never fall through on the general MIR-consuming route. A
# `while true` or `loop` left only by return and a literal range whose body
# always returns carry loop flags 8 (RETURN without FALLTHROUGH) in self-host
# MIR, with the block of their header. The route folds such a header into a
# jump to the body, so the routine needs no return after the loop. The
# fixture (both shapes, in if arms, in methods, with continue and inner
# loops, in Void routines with a break or continue the flow calculus finds
# unreachable) prints native's output on the default LLVM route and on
# --mir-json-backend=c (ASan) and llvm.
#
# Forged self-host MIR is refused, each by its own check: a falling-through
# loop marked as never falling through where native never gives those flags
# (a non-literal while condition, a non-literal range bound), a
# never-falling-through loop whose header block is absent or names a block
# without its branch, and a never-falling-through loop marked as falling
# through, which leaves a block without a return or a range header without a
# backedge. A loop that can fall through with no return after it stays
# refused on the default LLVM route.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
source "$ROOT_DIR/tests/self_hosted/parity/emitted_c_runtime_header_owner.sh"
source "$ROOT_DIR/tests/self_hosted/parity/linked_runtime_compile_profile_owner.sh"
pgy_selfhost_select_linked_runtime_compile_profile
pgy_prepend_windows_runtime_paths

LABEL="self-host-mir-never-fallthrough-loop"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
CC="${PGY_SELFHOST_CC:-gcc}"
CLANG="${PGY_SELFHOST_CLANG:-clang}"
PYTHON_BIN="${PYTHON_BIN:-$(command -v python3 || command -v python || true)}"
WORK_REL=".tmp/self_hosted/mir_never_fallthrough_loop"
WORK_DIR="$ROOT_DIR/$WORK_REL"
SOURCE=tests/self_hosted/fixtures/mir_never_fallthrough_loops.pgy

fail() { echo "[$LABEL] $*" >&2; exit 1; }
pgy_require_runnable_binary_here "$LABEL" "$DRIVER" || exit 1
pgy_require_runnable_binary_here "$LABEL" "$PGY" || exit 1
command -v "$CC" >/dev/null 2>&1 || fail "missing C compiler: $CC"
command -v "$CLANG" >/dev/null 2>&1 || fail "missing LLVM compiler: $CLANG"
[[ -n "$PYTHON_BIN" ]] || fail "python is required"

mkdir -p "$WORK_DIR"
rm -rf "${WORK_DIR:?}"/*
runtime_object="$WORK_DIR/pgy-runtime-lib.o"
"$CLANG" "${PGY_SELFHOST_RUNTIME_C_COMPILE_FLAGS[@]}" \
    -I"$ROOT_DIR/src" -I"$ROOT_DIR/src/runtime" \
    -c "$ROOT_DIR/src/runtime/pgy_runtime_lib.c" -o "$runtime_object" \
    >"$WORK_DIR/runtime.out" 2>"$WORK_DIR/runtime.err" || {
        cat "$WORK_DIR/runtime.err" >&2; fail "LLVM runtime object did not compile"; }

project() {
    local name="$1" backend="$2"
    (cd "$ROOT_DIR" && "$DRIVER" "--mir-json-backend=$backend" "$WORK_REL/$name.mir.json" \
        -o "$WORK_REL/$name.$backend") >"$WORK_DIR/$name.$backend.out" 2>"$WORK_DIR/$name.$backend.err"
}

run_equal() {
    local leg="$1" bin="$2"
    ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 "$bin" 2>"$WORK_DIR/$leg.run.err" |
        tr -d '\r' >"$WORK_DIR/$leg.run" ||
        { cat "$WORK_DIR/$leg.run.err" >&2; fail "$leg run failed"; }
    cmp -s "$WORK_DIR/expected" "$WORK_DIR/$leg.run" || {
        diff "$WORK_DIR/expected" "$WORK_DIR/$leg.run" >&2 || true
        fail "$leg output differs from native"; }
}

(cd "$ROOT_DIR" && "$PGY" "$SOURCE" --native-pipeline --backend=c -o "$WORK_REL/native.exe") \
    >"$WORK_DIR/native.out" 2>&1 || { cat "$WORK_DIR/native.out" >&2; fail "native compile failed"; }
"$WORK_DIR/native.exe" | tr -d '\r' >"$WORK_DIR/expected"
[[ -s "$WORK_DIR/expected" ]] || fail "native printed nothing"

(cd "$ROOT_DIR" && PGY_SELF_DRIVER_BIN="$DRIVER" "$PGY" "$SOURCE" --backend=llvm \
    -o "$WORK_REL/default-llvm.exe") >"$WORK_DIR/default-llvm.out" 2>&1 || {
        cat "$WORK_DIR/default-llvm.out" >&2; fail "default LLVM route refused the fixture"; }
run_equal default-llvm "$WORK_DIR/default-llvm.exe"

(cd "$ROOT_DIR" && "$DRIVER" --emit-mir-json-verified "$SOURCE" -o "$WORK_REL/self.mir.json") \
    >"$WORK_DIR/producer.out" 2>"$WORK_DIR/producer.err" || {
        cat "$WORK_DIR/producer.err" >&2; fail "self-host MIR production failed"; }
"$PYTHON_BIN" - "$WORK_DIR/self.mir.json" <<'PY'
import json, sys
routines = {r["name"]: r for r in json.load(open(sys.argv[1], encoding="utf-8"))["routines"]}
EXPECTED = {"Countdown": [8], "Climb": [8], "FirstOfThree": [8], "Branchy": [8],
            "Pick": [8, 8], "Skip": [1, 8], "Report": [8], "Guarded": [8], "GuardedRange": [8],
            "Rise": [8], "Shift": [8], "FirstAbove": [9], "BreakOut": [1], "SumFour": [1],
            "SumTo": [1]}
for name, flags in EXPECTED.items():
    if name not in routines:
        sys.exit("missing routine %s" % name)
    rows = routines[name]["loop_flow_summaries"]
    if sorted(row["flags"] for row in rows) != sorted(flags):
        sys.exit("%s loop flags %s, expected %s" % (name, [r["flags"] for r in rows], flags))
    blocks = {block["id"]: block for block in routines[name]["blocks"]}
    for row in rows:
        header = blocks.get(row.get("header_block"))
        if header is None or "succ_false" not in header or \
                header["instructions"][-1]["kind"] != "branch":
            sys.exit("%s loop %d names no header block" % (name, row["loop_syntax_id"]))
PY
for backend in c llvm; do
    project self "$backend" || {
        cat "$WORK_DIR/self.$backend.out" "$WORK_DIR/self.$backend.err" >&2
        fail "--mir-json-backend=$backend refused the fixture"; }
    bin="$WORK_DIR/self-$backend.exe"
    if [[ "$backend" == c ]]; then
        command=("$CC" -x c -std=c11 -fsanitize=address,undefined -fno-omit-frame-pointer "$ROOT_DIR/$WORK_REL/self.c")
        if pgy_selfhost_emitted_c_uses_runtime_headers "$ROOT_DIR/$WORK_REL/self.c"; then
            command+=("-I$ROOT_DIR/src" "-I$ROOT_DIR/src/runtime" -pthread)
        fi
        "${command[@]}" -lm -o "$bin" 2>"$WORK_DIR/self.c.compile.err" ||
            { cat "$WORK_DIR/self.c.compile.err" >&2; fail "C artifact did not compile"; }
    else
        "$CLANG" -x ir "$ROOT_DIR/$WORK_REL/self.llvm" -x none "$runtime_object" -pthread -lm \
            -o "$bin" 2>"$WORK_DIR/self.llvm.compile.err" ||
            { cat "$WORK_DIR/self.llvm.compile.err" >&2; fail "LLVM artifact did not compile"; }
    fi
    run_equal "mir-$backend" "$bin"
done

"$PYTHON_BIN" - "$WORK_DIR/self.mir.json" "$WORK_DIR" <<'PY'
import json, sys
source, out = sys.argv[1], sys.argv[2]

def forge(name, routine_name, change):
    document = json.load(open(source, encoding="utf-8"))
    routine = next(r for r in document["routines"] if r["name"] == routine_name)
    change(routine["loop_flow_summaries"][0])
    json.dump(document, open("%s/%s.mir.json" % (out, name), "w", encoding="utf-8"),
              separators=(",", ":"))

def set_field(key, value):
    def change(row):
        row[key] = value
    return change

forge("rewritten", "Countdown", lambda row: None)
forge("claim-while-condition", "FirstAbove", set_field("flags", 8))
forge("claim-range-bound", "SumTo", set_field("flags", 0))
forge("header-absent", "Countdown", lambda row: row.pop("header_block"))
forge("header-elsewhere", "Countdown", set_field("header_block", 0))
forge("while-may-fall-through", "Countdown", set_field("flags", 9))
forge("range-may-fall-through", "FirstOfThree", set_field("flags", 9))
PY
# Control: re-serialised but unchanged MIR is admitted, so each refusal below
# comes from its forged field.
for backend in c llvm; do
    project rewritten "$backend" || {
        cat "$WORK_DIR/rewritten.$backend.out" "$WORK_DIR/rewritten.$backend.err" >&2
        fail "$backend refused the unchanged MIR"; }
done
FORGED=(
    "claim-while-condition:loop exit claim is not held: loop=[0-9]* check=while_condition"
    "claim-range-bound:range instruction/CFG join is invalid"
    "header-absent:loop exit claim is not held: loop=[0-9]* check=header"
    "header-elsewhere:loop exit claim is not held: loop=[0-9]* check=header"
    "while-may-fall-through:terminal return is invalid"
    "range-may-fall-through:range instruction/CFG join is invalid"
)
for entry in "${FORGED[@]}"; do
    name="${entry%%:*}" expected="${entry#*:}"
    for backend in c llvm; do
        if project "$name" "$backend"; then
            fail "$backend admitted forged MIR: $name"
        fi
        [[ ! -e "$ROOT_DIR/$WORK_REL/$name.$backend" ]] || fail "$backend published forged MIR: $name"
        grep -aq "$expected" "$WORK_DIR/$name.$backend.out" "$WORK_DIR/$name.$backend.err" || {
            cat "$WORK_DIR/$name.$backend.out" "$WORK_DIR/$name.$backend.err" >&2
            fail "$backend refused $name, but not with: $expected"; }
    done
done

for negative in loop_break dynamic_loop empty_range; do
    fixture="tests/self_hosted/fixtures/missing_return_${negative}_negative.pgy"
    if (cd "$ROOT_DIR" && PGY_SELF_DRIVER_BIN="$DRIVER" "$PGY" "$fixture" --backend=llvm \
            -o "$WORK_REL/$negative.exe") >"$WORK_DIR/$negative.out" 2>&1; then
        fail "default LLVM admitted $fixture, whose loop can fall through to the end"
    fi
    [[ ! -e "$WORK_DIR/$negative.exe" ]] || fail "default LLVM left a binary for $fixture"
done

echo "[$LABEL] PASS: never-falling-through loops equal native on default LLVM and --mir-json-backend=c (ASan)/llvm; 6 forged MIR shapes refused on both backends by their own checks; 3 falling-through loops without a return refused on default LLVM"
