#!/usr/bin/env bash
# A callee that stores a borrowed String into storage an inout formal hands it
# (a member path of the formal, or a local that takes it) stores an
# independent copy (decision 2026-11-29, stores into handed storage are
# copied; slice 1 of decision 2026-11-30). The caller releases that storage
# with its elements, so a borrowed literal left there was freed.
#
# Each fixture in tests/self_hosted/fixtures/handed_storage_store goes source ->
# verified MIR -> C and LLVM (--mir-json-backend) and runs under ASan (LLVM
# at -O0) with the native oracle's output; a *_released fixture also runs
# LeakSanitizer-clean.
# - The MIR carries a Clone site in the routine that stores the String.
# - The literal_*_kept fixtures record the two leaks the copy leaves: a copy
#   pushed into a caller field built from a literal whose elements the caller
#   does not own, and an element a set or indexed store replaces through a
#   member path.
# - grown_and_rebuilt_kept is the compiler's take-grow-write-back shape
#   (SemanticAstIterationSyntheticGraphRootsAttach) with its `""` pushes. Its
#   record is not released while S2 stays reverted, so it leaks.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
source "$ROOT_DIR/tests/self_hosted/parity/linked_runtime_compile_profile_owner.sh"
pgy_selfhost_select_linked_runtime_compile_profile
pgy_prepend_windows_runtime_paths

LABEL="self-host-handed-storage-store"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
CC="${PGY_SELFHOST_CC:-gcc}"
CLANG="${PGY_SELFHOST_CLANG:-clang}"
FIXTURE_REL="tests/self_hosted/fixtures/handed_storage_store"
WORK_REL=".tmp/self_hosted/handed_storage_store"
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

# CLONE_SITES FILE: the MIR carries a Clone site in a routine with an inout
# formal (the callee that stores into the storage it was handed).
clone_sites() {
    python3 - "$1" <<'PY'
import json
import sys

document = json.load(open(sys.argv[1], encoding="utf-8"))
sites = 0
for routine in document["routines"]:
    if not any(p.get("carriage") == "value-result" for p in routine.get("params") or []):
        continue
    sites += len((routine.get("call_handoff") or {}).get("clones") or [])
if not sites:
    raise SystemExit("no Clone site in a routine with an inout formal")
PY
}

# RUN_BACKEND NAME MIR_REL BACKEND MODE: emit, compile under ASan, run, compare.
run_backend() {
    local name="$1" mir="$2" backend="$3" mode="$4" artifact="$WORK_REL/$1.$3" bin="$WORK_DIR/$1-$3.exe"
    (cd "$ROOT_DIR" && "$DRIVER" "--mir-json-backend=$backend" "$mir" -o "$artifact") \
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

native_expected() {
    local name="$1" rel="$2"
    (cd "$ROOT_DIR" && "$PGY" "$rel" --native-pipeline --backend=c -o "$WORK_REL/$name.native.exe") \
        >"$WORK_DIR/$name.native.out" 2>&1 ||
        { cat "$WORK_DIR/$name.native.out" >&2; fail "$name: native compile failed"; }
    "$WORK_DIR/$name.native.exe" </dev/null | tr -d '\r' >"$WORK_DIR/$name.expected"
    [[ -s "$WORK_DIR/$name.expected" ]] || fail "$name: native printed nothing"
}

count=0
for source in "$ROOT_DIR/$FIXTURE_REL"/*.pgy; do
    name="$(basename "$source" .pgy)"
    rel="$FIXTURE_REL/$name.pgy"
    case "$name" in
        *_released) mode=released ;;
        *_kept) mode=kept ;;
        *) fail "$name: a fixture name ends in _released or _kept" ;;
    esac
    native_expected "$name" "$rel"
    (cd "$ROOT_DIR" && "$DRIVER" --emit-mir-json-verified "$rel" -o "$WORK_REL/$name.mir.json") \
        >"$WORK_DIR/$name.producer.out" 2>&1 ||
        { cat "$WORK_DIR/$name.producer.out" >&2; fail "$name: MIR production failed"; }
    clone_sites "$WORK_DIR/$name.mir.json" || fail "$name: the stored String has no Clone site"
    for backend in c llvm; do run_backend "$name" "$WORK_REL/$name.mir.json" "$backend" "$mode"; done
    count=$((count + 1))
done
[[ "$count" -gt 0 ]] || fail "no fixture"
echo "[$LABEL] PASS: $count programs store a copy into storage an inout formal hands the callee and run equal to native on C and LLVM under ASan (LLVM -O0), the released ones LeakSanitizer-clean"
