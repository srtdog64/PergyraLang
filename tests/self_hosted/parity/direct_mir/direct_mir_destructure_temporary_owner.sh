#!/usr/bin/env bash
# Raw MIR destructure rows on the general direct-MIR route. A row that reads
# a fresh Split result through a temporary (once in straight-line code, once
# on every loop pass) and a row that reads a local in place run on direct C
# and LLVM, and on default C, which substitutes the general route for them,
# as native does, with leak detection on and no leak. The row carries its
# temporary's Array<String> ABI; without it the route refuses the row, and a
# binding read placed before its row is refused.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
source "$ROOT_DIR/tests/self_hosted/parity/emitted_c_runtime_header_owner.sh"
source "$ROOT_DIR/tests/self_hosted/parity/linked_runtime_compile_profile_owner.sh"
pgy_selfhost_select_linked_runtime_compile_profile
pgy_prepend_windows_runtime_paths

LABEL="self-host-direct-mir-destructure-temporary"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
CC="${PGY_SELFHOST_CC:-gcc}"
CLANG="${PGY_SELFHOST_CLANG:-clang}"
PYTHON_BIN="${PYTHON_BIN:-$(command -v python3 || command -v python || true)}"
WORK_REL=".tmp/self_hosted/direct_mir_destructure_temporary"
WORK_DIR="$ROOT_DIR/$WORK_REL"
NAME="direct_mir_destructure_split_temporary"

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

(cd "$ROOT_DIR" && "$DRIVER" --emit-mir-json-verified \
    "tests/self_hosted/fixtures/$NAME.pgy" -o "$WORK_REL/$NAME.mir.json") \
    >"$WORK_DIR/producer.out" 2>"$WORK_DIR/producer.err" || {
        cat "$WORK_DIR/producer.out" "$WORK_DIR/producer.err" >&2; fail "MIR production failed"; }
(cd "$ROOT_DIR" && "$PGY" "tests/self_hosted/fixtures/$NAME.pgy" --native-pipeline \
    --backend=c -o "$WORK_REL/$NAME.native.exe") >"$WORK_DIR/native.out" 2>&1 ||
    { cat "$WORK_DIR/native.out" >&2; fail "native compile failed"; }
"$WORK_DIR/$NAME.native.exe" | tr -d '\r' >"$WORK_DIR/expected"
[[ -s "$WORK_DIR/expected" ]] || fail "native printed nothing"

# Runs one emitted program under ASan with leak detection and requires the
# native output, a zero status and no leak.
run_clean() {
    local label="$1" bin="$2"
    local status=0
    ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 LSAN_OPTIONS=use_stacks=0:use_registers=0 \
        "$bin" >"$WORK_DIR/$label.run.raw" 2>"$WORK_DIR/$label.run.err" || status=$?
    tr -d '\r' <"$WORK_DIR/$label.run.raw" >"$WORK_DIR/$label.run"
    [[ "$status" == 0 ]] || { cat "$WORK_DIR/$label.run.err" >&2; fail "$label: status $status (a leak or memory error)"; }
    ! grep -Eq 'ERROR: (Address|Leak)Sanitizer|runtime error:' "$WORK_DIR/$label.run.err" ||
        { cat "$WORK_DIR/$label.run.err" >&2; fail "$label: sanitizer report"; }
    cmp -s "$WORK_DIR/expected" "$WORK_DIR/$label.run" ||
        { diff "$WORK_DIR/expected" "$WORK_DIR/$label.run" >&2 || true; fail "$label: output differs from native"; }
}

compile_c() {
    local label="$1" source="$2"
    local -a command=("$CC" -x c -std=c11 -fsanitize=address,undefined -fno-omit-frame-pointer "$source")
    if pgy_selfhost_emitted_c_uses_runtime_headers "$source"; then
        command+=("-I$ROOT_DIR/src" "-I$ROOT_DIR/src/runtime" -pthread)
    fi
    "${command[@]}" -lm -o "$WORK_DIR/$label.exe" 2>"$WORK_DIR/$label.compile.err" ||
        { cat "$WORK_DIR/$label.compile.err" >&2; fail "$label: C artifact did not compile"; }
}

for backend in c llvm; do
    (cd "$ROOT_DIR" && "$DRIVER" "--mir-json-backend=$backend" "$WORK_REL/$NAME.mir.json" \
        -o "$WORK_REL/$NAME.$backend") >"$WORK_DIR/$backend.out" 2>"$WORK_DIR/$backend.err" ||
        { cat "$WORK_DIR/$backend.out" "$WORK_DIR/$backend.err" >&2; fail "$backend projection refused"; }
    if [[ "$backend" == c ]]; then
        compile_c direct-c "$WORK_DIR/$NAME.c"
        run_clean direct-c "$WORK_DIR/direct-c.exe"
    else
        sed -E 's/^(define [^{]*\))([^{]*)\{[[:space:]]*$/\1\2 sanitize_address {/' \
            "$WORK_DIR/$NAME.llvm" >"$WORK_DIR/$NAME.asan.ll"
        "$CLANG" -g -O0 -fsanitize=address -x ir "$WORK_DIR/$NAME.asan.ll" -x none "$runtime_object" \
            -pthread -lm -o "$WORK_DIR/llvm.exe" 2>"$WORK_DIR/llvm.compile.err" ||
            { cat "$WORK_DIR/llvm.compile.err" >&2; fail "LLVM artifact did not compile"; }
        run_clean llvm "$WORK_DIR/llvm.exe"
    fi
done

# Default C reads the same raw MIR; the round trip leaked the temporaries.
(cd "$ROOT_DIR" && "$DRIVER" --mir-json "$WORK_REL/$NAME.mir.json") \
    >"$WORK_DIR/default.c" 2>"$WORK_DIR/default.err" ||
    { cat "$WORK_DIR/default.c" "$WORK_DIR/default.err" >&2; fail "default C refused"; }
! grep -q 'CODEGEN ERROR' "$WORK_DIR/default.c" || { cat "$WORK_DIR/default.c" >&2; fail "default C refused"; }
cmp -s "$WORK_DIR/default.c" "$WORK_DIR/$NAME.c" ||
    fail "default C did not substitute the general route for the destructure temporaries"
compile_c default-c "$WORK_DIR/default.c"
run_clean default-c "$WORK_DIR/default-c.exe"

# Forged MIR. A temporary row without its ABI is refused; so is a binding
# read moved ahead of its row in the same block.
"$PYTHON_BIN" - "$WORK_DIR/$NAME.mir.json" "$WORK_DIR" <<'PY'
import json, sys
source, work = sys.argv[1], sys.argv[2]
document = json.load(open(source, encoding="utf-8"))
main = [r for r in document["routines"] if r.get("name") == "Main"]
assert len(main) == 1, "one Main routine"
block = main[0]["blocks"][0]["instructions"]
rows = [i for i, row in enumerate(block) if row["kind"] == "destructure"]
assert rows, "a destructure row in Main's first block"
first = rows[0]
assert block[first]["abi_type_name"] == "Array<String>", "the temporary's ABI"

missing = json.loads(json.dumps(document))
row = [r for r in missing["routines"] if r.get("name") == "Main"][0]["blocks"][0]["instructions"][first]
row["abi_type_name"] = None
row["abi_layout_id"] = 0
row["abi_layout_required"] = False
row["abi_layout"] = None
json.dump(missing, open(work + "/missing_abi.mir.json", "w", encoding="utf-8"), separators=(",", ":"))

early = json.loads(json.dumps(document))
rows_early = [r for r in early["routines"] if r.get("name") == "Main"][0]["blocks"][0]["instructions"]
read = rows_early[first + 1]
assert read["kind"] == "stmt" and read["uses"] == [], "a use-less binding read follows the row"
# Swap every field but the row id, so only the order changes.
moved = {k: v for k, v in read.items() if k != "id"}
kept = {k: v for k, v in rows_early[first].items() if k != "id"}
rows_early[first] = dict(moved, id=rows_early[first]["id"])
rows_early[first + 1] = dict(kept, id=read["id"])
json.dump(early, open(work + "/read_before_row.mir.json", "w", encoding="utf-8"), separators=(",", ":"))
PY

refused() {
    local label="$1" stage="$2"
    shift 2
    if (cd "$ROOT_DIR" && "$@") >"$WORK_DIR/$label.out" 2>"$WORK_DIR/$label.err" &&
        ! grep -q 'CODEGEN ERROR' "$WORK_DIR/$label.out"; then
        fail "$label was accepted"
    fi
    grep -Fq "stage=$stage" "$WORK_DIR/$label.out" "$WORK_DIR/$label.err" ||
        { cat "$WORK_DIR/$label.out" "$WORK_DIR/$label.err" >&2; fail "$label: expected stage=$stage"; }
}
refused missing-abi destructure_row \
    "$DRIVER" --mir-json-backend=c "$WORK_REL/missing_abi.mir.json" -o "$WORK_REL/missing_abi"
for backend in c llvm; do
    refused "read-before-row-$backend" destructure_read_before_row \
        "$DRIVER" "--mir-json-backend=$backend" "$WORK_REL/read_before_row.mir.json" -o "$WORK_REL/read_before_row"
done
refused read-before-row-default destructure_read_before_row \
    "$DRIVER" --mir-json "$WORK_REL/read_before_row.mir.json"

echo "[$LABEL] PASS: destructure temporaries and in-place reads equal to native on direct C, LLVM and default C under ASan and LeakSanitizer with no leak; a row without its temporary ABI and a read before its row are refused"
