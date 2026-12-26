#!/usr/bin/env bash
# Linux actual rooted/unrooted contract; Windows equivalents must run separately.
set -euo pipefail
[[ "$(uname -s)" == Linux ]] || { echo "rooted-write contract needs the Linux security fixture" >&2; exit 1; }
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
source "$ROOT/tests/pgy_binary_path_helpers.sh"
pgy_prepend_windows_runtime_paths
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT/bin/pgy}")"
pgy_require_runnable_binary_here rooted-write "$PGY"
CC="${CC:-gcc}"
cd "$ROOT"
unset PGY_NATIVE_PIPELINE PGY_IO_ROOT PGY_IO_ALLOW_ABSOLUTE
for k in PGY_PREBUILT_RUNTIME_OBJ PGY_PREBUILT_RUNTIME_OBJ_DEV_OBS0 PGY_PREBUILT_RUNTIME_OBJ_DEV_OBS1 PGY_PREBUILT_RUNTIME_OBJ_RELEASE_OBS0 PGY_PREBUILT_RUNTIME_OBJ_RELEASE_OBS1; do unset "$k"; done
mkdir -p .tmp
WORK="$(mktemp -d .tmp/rooted-write-contract.XXXXXX)"
WORK_ABS="$ROOT/$WORK"
mkdir "$WORK_ABS/tmp"
export TMPDIR="$WORK_ABS/tmp"
echo "[rooted-write] evidence=$WORK"
FLAGS=(-std=c11 -O0 -g -fwrapv -fno-strict-aliasing -D_POSIX_C_SOURCE=200809L
       -D_XOPEN_SOURCE=700 -D_DEFAULT_SOURCE -Isrc -Isrc/runtime -pthread)
ABI_PROBE=tests/runtime/typed_write_root_resolution_contract_probe.c
"$CC" "${FLAGS[@]}" -ffunction-sections -fdata-sections "$ABI_PROBE" -Wl,--gc-sections -lm \
    -o "$WORK/inline.exe"
"$CC" "${FLAGS[@]}" -DPGY_LLVM_ENABLED -c src/runtime/pgy_runtime_lib.c -o "$WORK/runtime.o"
"$CC" "${FLAGS[@]}" -DPGY_RUNTIME_DECLS_ONLY -ffunction-sections -fdata-sections "$ABI_PROBE" \
    "$WORK/runtime.o" -Wl,--gc-sections -lm -o "$WORK/export.exe"

# Compile both backends for both source witnesses before any target runs.
for program in root_contract rooted_outside_link; do
    for backend in c llvm; do
        "$PGY" --native-pipeline --backend="$backend" \
            "tests/self_hosted/parity/fixture/typed_io_write_$program.pgy" \
            -o "$WORK/$program.$backend.exe" >"$WORK/$program.$backend.compile" 2>&1
        test -s "$WORK/$program.$backend.exe"
    done
done
printf 'err OpenFailed\nerr OpenFailed\nerr ResolveFailed\nok true\n' >"$WORK/normal.expected"
printf 'err ResolveFailed\nerr ResolveFailed\nerr ResolveFailed\nerr ResolveFailed\n' >"$WORK/absent.expected"
printf 'err ResolveFailed\n' >"$WORK/outside.expected"

seed() {
    local base="$1"
    mkdir -p "$base/root/open-failure-dir" "$base/outside"
    ln -s "$base/outside" "$base/root/outside-link"
}

# Verify inventory including every directory and the exact safe outside link;
# no rejected case can create a file, and only the valid source leg writes alpha.
effects() {
    python3 - "$1" "$2" <<'PY'
from pathlib import Path
import sys, stat
base=Path(sys.argv[1]); success=sys.argv[2]=="yes"
wanted={"root","root/open-failure-dir","root/outside-link","outside"}
if success:wanted.add("root/created.txt")
actual={p.relative_to(base).as_posix():p for p in base.rglob("*")}
assert set(actual)==wanted,(set(actual),wanted)
for path in ("root","root/open-failure-dir","outside"):
    assert stat.S_ISDIR(actual[path].lstat().st_mode)
assert actual["root/outside-link"].is_symlink()
assert actual["root/outside-link"].resolve()==actual["outside"].resolve()
if success:
    p=actual["root/created.txt"]
    assert stat.S_ISREG(p.lstat().st_mode) and p.read_bytes()==b"alpha"
PY
}

run_abi() {
    local link="$1" mode="$2" file="$3" ordinal="$4"
    local base="$WORK_ABS/$link.$mode"
    seed "$base"
    local -a env_args=(-u PGY_IO_ROOT -u PGY_IO_ALLOW_ABSOLUTE)
    if [[ "$mode" == absent ]]; then env_args+=("PGY_IO_ROOT=$base/absent");
    elif [[ "$mode" != unrooted-* ]]; then env_args+=("PGY_IO_ROOT=$base/root"); fi
    (cd "$base/root" && env "${env_args[@]}" "$WORK_ABS/$link.exe" "$file" "$ordinal") \
        >"$WORK/$link.$mode.stdout" 2>"$WORK/$link.$mode.stderr"
    test ! -s "$WORK/$link.$mode.stdout" && test ! -s "$WORK/$link.$mode.stderr"
    effects "$base" no
}
for link in inline export; do
    run_abi "$link" rooted-directory open-failure-dir 1
    run_abi "$link" rooted-missing missing-dir/never.txt 1
    run_abi "$link" unrooted-directory open-failure-dir 1
    run_abi "$link" unrooted-missing missing-dir/never.txt 1
    run_abi "$link" absent never.txt 0
    run_abi "$link" traversal ../escape.txt 0
    # A nonexistent descendant of an existing link to our own sibling can
    # never be created by fopen, even if a faulty classifier were to let it through.
    run_abi "$link" outside outside-link/missing-parent/never.txt 0
done

for backend in c llvm; do
    for mode in rooted unrooted absent outside; do
        base="$WORK_ABS/native.$backend.$mode"
        seed "$base"
        program=root_contract
        expected=normal
        success=yes
        env_args=(-u PGY_IO_ROOT -u PGY_IO_ALLOW_ABSOLUTE)
        case "$mode" in
            rooted) env_args+=("PGY_IO_ROOT=$base/root");;
            absent) env_args+=("PGY_IO_ROOT=$base/absent"); expected=absent; success=no;;
            outside) env_args+=("PGY_IO_ROOT=$base/root"); program=rooted_outside_link; expected=outside; success=no;;
        esac
        (cd "$base/root" && env "${env_args[@]}" "$WORK_ABS/$program.$backend.exe") \
            >"$WORK/native.$backend.$mode.stdout" 2>"$WORK/native.$backend.$mode.stderr"
        cmp "$WORK/$expected.expected" "$WORK/native.$backend.$mode.stdout"
        test ! -s "$WORK/native.$backend.$mode.stderr"
        effects "$base" "$success"
    done
done
echo "[rooted-write] inline/export and native C/LLVM exact rooted write policy: PASS"
