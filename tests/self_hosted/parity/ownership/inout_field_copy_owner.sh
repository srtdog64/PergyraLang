#!/usr/bin/env bash
# An inout field moved into a local and still there when the callee returns
# is the caller's storage (decision 2026-10-23): the installed self-host
# driver takes it with a compiler Clone, so the callee releases its own copy
# and the caller's record keeps its field.
#
# Each fixture in tests/self_hosted/fixtures/inout_field_copy goes source ->
# verified MIR -> C and LLVM (--mir-json-backend) and runs under ASan (LLVM
# at -O0) with the native oracle's output.
# - A taken_* fixture's MIR holds the taken local as a Clone landing (origin
#   "clone", owned elements) and no live member move of its inout formal.
# - The restored_* and local_root_* neighbours keep their member move and
#   land no copy.
# - A *_released fixture also runs LeakSanitizer-clean.
# - Native MIR of taken_once still carries the live member move of the inout
#   field; both general routes refuse it with no artifact instead of
#   releasing the caller's storage.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
source "$ROOT_DIR/tests/self_hosted/parity/linked_runtime_compile_profile_owner.sh"
pgy_selfhost_select_linked_runtime_compile_profile
pgy_prepend_windows_runtime_paths

LABEL="self-host-inout-field-copy"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
CC="${PGY_SELFHOST_CC:-gcc}"
CLANG="${PGY_SELFHOST_CLANG:-clang}"
FIXTURE_REL="tests/self_hosted/fixtures/inout_field_copy"
WORK_REL=".tmp/self_hosted/inout_field_copy"
WORK_DIR="$ROOT_DIR/$WORK_REL"

fail() { echo "[$LABEL] $*" >&2; exit 1; }
pgy_require_runnable_binary_here "$LABEL" "$DRIVER" || exit 1
pgy_require_runnable_binary_here "$LABEL" "$PGY" || exit 1
command -v "$CC" >/dev/null 2>&1 || fail "missing C compiler: $CC"
command -v "$CLANG" >/dev/null 2>&1 || fail "missing LLVM compiler: $CLANG"
command -v python3 >/dev/null 2>&1 || fail "missing python3"

mkdir -p "$WORK_DIR"
rm -rf "${WORK_DIR:?}"/*
runtime_object="$WORK_DIR/pgy-runtime-lib-asan.o"
"$CLANG" "${PGY_SELFHOST_RUNTIME_C_COMPILE_FLAGS[@]}" -g -fsanitize=address \
    -I"$ROOT_DIR/src" -I"$ROOT_DIR/src/runtime" \
    -c "$ROOT_DIR/src/runtime/pgy_runtime_lib.c" -o "$runtime_object" \
    >"$WORK_DIR/runtime.out" 2>"$WORK_DIR/runtime.err" || {
        cat "$WORK_DIR/runtime.err" >&2; fail "ASan runtime object did not compile"; }

# MIR_ROWS FILE MODE: MODE "copy" wants every routine with an inout formal to
# hold its taken local as a Clone landing and no live member move rooted at
# that formal; "move" wants a member move and no Clone landing; "native-live"
# wants the native MIR's live member move rooted at an inout formal.
mir_rows() {
    python3 - "$1" "$2" <<'PY'
import json
import sys

document = json.load(open(sys.argv[1], encoding="utf-8"))
mode = sys.argv[2]
moves = clones = live_inout = sites = 0
for routine in document["routines"]:
    inout = {p["source_syntax_id"] for p in routine.get("params") or [] if p.get("carriage") == "value-result"}
    for row in routine.get("collection_ownership_facts") or []:
        if row["origin"] == "member-move":
            moves += 1
            if row["disposition"] == "live" and row["source_binding_syntax_id"] in inout:
                live_inout += 1
        if row["origin"] == "clone" and row["element_ownership"] == "owned-elements" and inout:
            clones += 1
    for block in routine.get("blocks") or []:
        for instruction in block.get("instructions") or []:
            sites += len(instruction.get("expr0_clone_sites") or []) + len(instruction.get("expr1_clone_sites") or [])
if mode == "copy" and (live_inout or not clones or not sites):
    raise SystemExit(f"no Clone landing for the taken inout field: live={live_inout} clones={clones} sites={sites}")
if mode == "move" and (not moves or clones or sites or live_inout):
    raise SystemExit(f"member move changed: moves={moves} clones={clones} sites={sites} live={live_inout}")
if mode == "native-live" and not live_inout:
    raise SystemExit("native MIR no longer carries the live inout member move")
PY
}

run_backend() {
    local name="$1" backend="$2" mode="$3" artifact="$WORK_REL/$1.$2" bin="$WORK_DIR/$1-$2.exe"
    (cd "$ROOT_DIR" && "$DRIVER" "--mir-json-backend=$backend" "$WORK_REL/$name.mir.json" -o "$artifact") \
        >"$WORK_DIR/$name.$backend.out" 2>&1 ||
        { cat "$WORK_DIR/$name.$backend.out" >&2; fail "$name: $backend emission refused"; }
    if [[ "$backend" == c ]]; then
        "$CC" -x c -std=c11 -g -O0 -fsanitize=address,undefined -fno-omit-frame-pointer \
            -I"$ROOT_DIR/src" -I"$ROOT_DIR/src/runtime" -pthread "$ROOT_DIR/$artifact" -lm \
            -o "$bin" 2>"$WORK_DIR/$name.c.compile.err" ||
            { cat "$WORK_DIR/$name.c.compile.err" >&2; fail "$name: C artifact did not compile"; }
    else
        sed -E 's/^(define [^{]*\))([^{]*)\{[[:space:]]*$/\1\2 sanitize_address {/' \
            "$ROOT_DIR/$artifact" >"$WORK_DIR/$name.asan.ll"
        "$CLANG" -g -O0 -fsanitize=address -x ir "$WORK_DIR/$name.asan.ll" -x none "$runtime_object" \
            -pthread -lm -o "$bin" 2>"$WORK_DIR/$name.llvm.compile.err" ||
            { cat "$WORK_DIR/$name.llvm.compile.err" >&2; fail "$name: LLVM artifact did not compile"; }
    fi
    ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 "$bin" </dev/null 2>"$WORK_DIR/$name.$backend.run.err" |
        tr -d '\r' >"$WORK_DIR/$name.$backend.run" ||
        { cat "$WORK_DIR/$name.$backend.run.err" >&2; fail "$name: $backend run failed under ASan"; }
    cmp -s "$WORK_DIR/$name.expected" "$WORK_DIR/$name.$backend.run" || {
        diff "$WORK_DIR/$name.expected" "$WORK_DIR/$name.$backend.run" >&2 || true
        fail "$name: $backend output differs from native"; }
    if [[ "$mode" == released ]] &&
        ! ASAN_OPTIONS=detect_leaks=1 LSAN_OPTIONS=use_stacks=0:use_registers=0 \
            "$bin" </dev/null >/dev/null 2>"$WORK_DIR/$name.$backend.leaks"; then
        cat "$WORK_DIR/$name.$backend.leaks" >&2
        fail "$name: $backend leaks storage its owner must release"
    fi
}

copied=0
for source in "$ROOT_DIR/$FIXTURE_REL"/*.pgy; do
    name="$(basename "$source" .pgy)"
    rel="$FIXTURE_REL/$name.pgy"
    case "$name" in
        *_released) mode=released ;;
        *_kept) mode=kept ;;
        *) fail "$name: a fixture name ends in _released or _kept" ;;
    esac
    rows=move
    if [[ "$name" == taken_* ]]; then rows=copy; fi
    (cd "$ROOT_DIR" && "$PGY" "$rel" --native-pipeline --backend=c -o "$WORK_REL/$name.native.exe") \
        >"$WORK_DIR/$name.native.out" 2>&1 ||
        { cat "$WORK_DIR/$name.native.out" >&2; fail "$name: native compile failed"; }
    "$WORK_DIR/$name.native.exe" </dev/null | tr -d '\r' >"$WORK_DIR/$name.expected"
    [[ -s "$WORK_DIR/$name.expected" ]] || fail "$name: native printed nothing"
    (cd "$ROOT_DIR" && "$DRIVER" --emit-mir-json-verified "$rel" -o "$WORK_REL/$name.mir.json") \
        >"$WORK_DIR/$name.producer.out" 2>&1 ||
        { cat "$WORK_DIR/$name.producer.out" >&2; fail "$name: MIR production failed"; }
    for backend in c llvm; do run_backend "$name" "$backend" "$mode"; done
    mir_rows "$WORK_DIR/$name.mir.json" "$rows" || fail "$name: MIR ownership rows are not the $rows rows"
    if [[ "$rows" == copy ]]; then copied=$((copied + 1)); fi
done
[[ "$copied" -gt 0 ]] || fail "no taken_* fixture"

# The old read path: native MIR keeps the live member move of the inout field.
(cd "$ROOT_DIR" && "$PGY" --native-pipeline --mir-json "$FIXTURE_REL/taken_once_released.pgy") \
    >"$WORK_DIR/native_taken_once.json" 2>"$WORK_DIR/native_taken_once.err" ||
    fail "native MIR producer rejected taken_once_released: $(tail -3 "$WORK_DIR/native_taken_once.err")"
mir_rows "$WORK_DIR/native_taken_once.json" native-live || fail "native MIR of taken_once_released changed"
for backend in c llvm; do
    set +e
    (cd "$ROOT_DIR" && "$DRIVER" "--mir-json-backend=$backend" "$WORK_REL/native_taken_once.json" \
        -o "$WORK_REL/native_taken_once.$backend") >"$WORK_DIR/native_taken_once.$backend.log" 2>&1
    rc=$?
    set -e
    [[ "$rc" -ne 0 ]] || fail "native MIR releasing the caller's inout field was admitted on $backend"
    [[ ! -e "$WORK_DIR/native_taken_once.$backend" ]] ||
        fail "native MIR releasing the caller's inout field published an artifact on $backend"
    grep -Fq "field moved out of an inout formal is still in its local at the exit" \
        "$WORK_DIR/native_taken_once.$backend.log" ||
        fail "native MIR of taken_once_released was refused for another reason on $backend: $(head -3 "$WORK_DIR/native_taken_once.$backend.log")"
done
echo "[$LABEL] PASS: $copied taken inout fields copied and run equal to native on C and LLVM under ASan (LLVM -O0); neighbours keep their move; native MIR that releases the caller's field is refused on both routes"
