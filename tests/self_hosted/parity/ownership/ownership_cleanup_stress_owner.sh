#!/usr/bin/env bash
# Ownership cleanup stress judge.
#
# Each program in tests/cases/ownership_cleanup_stress/programs loops hundreds
# of times through layered records, aliases and Clones, String elements,
# collections, inout recursion, Option/Result, defer exits and handoffs, so a
# wrong release reads freed memory and a missing release adds up. Native C is
# the oracle for stdout and exit status. Each program then runs on four routes
# of the installed driver under ASan, UBSan and LSan: general C and LLVM
# (verified MIR) and default C and LLVM.
# Each program in must_refuse reads a String element after the Array freed it;
# native refuses every one. A route that admits one runs under ASan.
#
# SAFETY fails on a wrong stdout or exit status, a memory error, a crash, a
# timeout or an artifact that does not build on any admitted route, and on a
# memory error in an admitted must-refuse program.
# CLEANUP is compared with baseline.tsv per program and route: a route that
# refuses a program it admitted, or leaks more than its row, fails. A route
# that improves passes and prints the row to update. To rewrite the baseline
# from a run that passes SAFETY, set PGY_OWNERSHIP_STRESS_WRITE_BASELINE=1.
set -uo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
pgy_prepend_windows_runtime_paths

LABEL="ownership-cleanup-stress"
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
CLANG="${PGY_SELFHOST_CLANG:-clang}"
PYTHON_BIN="${PYTHON_BIN:-$(command -v python3 || command -v python || true)}"
CASES_REL="tests/cases/ownership_cleanup_stress"
WORK_REL=".tmp/self_hosted/ownership_cleanup_stress"
WORK_DIR="$ROOT_DIR/$WORK_REL"
ROUTES=(general-c general-llvm default-c default-llvm)

fail() { echo "[$LABEL] $*" >&2; exit 1; }
pgy_require_runnable_binary_here "$LABEL" "$PGY" || exit 1
pgy_require_runnable_binary_here "$LABEL" "$DRIVER" || exit 1
command -v "$CLANG" >/dev/null 2>&1 || fail "missing LLVM compiler: $CLANG"
[[ -n "$PYTHON_BIN" ]] || fail "python is required"

rm -rf "$WORK_DIR"
mkdir -p "$WORK_DIR"
cd "$ROOT_DIR" || fail "cannot enter $ROOT_DIR"
flags=(-O0 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fwrapv -fno-strict-aliasing
       -Isrc -Isrc/runtime -pthread)
"$CLANG" "${flags[@]}" -std=c11 -DPGY_LLVM_ENABLED -c src/runtime/pgy_runtime_lib.c \
    -o "$WORK_REL/runtime.o" >"$WORK_DIR/runtime.log" 2>&1 ||
    { cat "$WORK_DIR/runtime.log" >&2; fail "runtime object did not compile"; }

# sanitize_build BACKEND ARTIFACT EXE
sanitize_build() {
    if [[ "$1" == c ]]; then
        "$CLANG" "${flags[@]}" -x c -std=c11 "$2" -lm -o "$3" >"$3.build.log" 2>&1
        return
    fi
    sed -E 's/^(define [^{]*\))([^{]*)\{[[:space:]]*$/\1\2 sanitize_address {/' "$2" >"$2.asan.ll"
    "$CLANG" "${flags[@]}" -x ir "$2.asan.ll" -x none "$WORK_REL/runtime.o" -lm -o "$3" >"$3.build.log" 2>&1
}

# judge_run DIR ROUTE EXE: one row; DIR holds expected and native.rc.
judge_run() {
    local dir="$1" route="$2" exe="$3" rc leak bytes allocs status
    UBSAN_OPTIONS=halt_on_error=1 ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 \
        timeout 120 "$exe" >"$dir/$route.out" 2>"$dir/$route.err"
    rc=$?
    # LSan drops buffered stdout when it changes the exit status, so leaks are
    # counted in a second run with exitcode=0 and stdout from the first.
    UBSAN_OPTIONS=halt_on_error=1 ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
        LSAN_OPTIONS=use_stacks=0:use_registers=0:exitcode=0 \
        timeout 120 "$exe" >/dev/null 2>"$dir/$route.san"
    leak="$(grep -a -m1 '^SUMMARY: AddressSanitizer: [0-9]* byte' "$dir/$route.san" || true)"
    bytes="$(sed -nE 's/.*: ([0-9]+) byte.* in ([0-9]+) alloc.*/\1/p' <<<"$leak")"
    allocs="$(sed -nE 's/.* in ([0-9]+) alloc.*/\1/p' <<<"$leak")"
    if grep -aq 'ERROR: AddressSanitizer\|runtime error:' "$dir/$route.err" "$dir/$route.san"; then
        status=MEMERR
    elif [[ $rc -eq 124 ]]; then
        status=TIMEOUT
    elif [[ $rc -ne "$(cat "$dir/native.rc")" ]]; then
        status=CRASH
    elif ! cmp -s "$dir/expected" "$dir/$route.out"; then
        status=WRONG
    elif [[ -n "$bytes" ]]; then
        status=LEAK
    else
        status=CLEAN
    fi
    printf '%s\t%s\t%s\t%s\t%s\n' "$(basename "$dir")" "$route" "$status" "${bytes:-0}" "${allocs:-0}"
}

# run_routes SOURCE DIR KIND: KIND is program or refuse.
run_routes() {
    local source="$1" dir="$2" kind="$3" name mir_ok route backend ext artifact row
    name="$(basename "$dir")"
    mir_ok=1
    "$DRIVER" --emit-mir-json-verified "$source" -o "$dir/p.mir.json" >"$dir/mir.log" 2>&1 || mir_ok=0
    for route in "${ROUTES[@]}"; do
        backend="${route#*-}"
        ext=c; [[ "$backend" == llvm ]] && ext=ll
        artifact="$dir/$route.$ext"
        if [[ "${route%%-*}" == general ]]; then
            [[ $mir_ok == 1 ]] &&
                "$DRIVER" "--mir-json-backend=$backend" "$dir/p.mir.json" -o "$artifact" >"$dir/$route.log" 2>&1
        else
            env -u PGY_NATIVE_PIPELINE PGY_SELF_DRIVER_BIN="$DRIVER" "$PGY" "$source" \
                "--backend=$backend" "--emit-$backend" -o "$artifact" >"$dir/$route.log" 2>&1
        fi
        if [[ ! -s "$artifact" ]]; then
            [[ "$kind" == refuse ]] && row=REFUSED_OK || row=REFUSED
            printf '%s\t%s\t%s\t0\t0\n' "$name" "$route" "$row"
            continue
        fi
        if ! sanitize_build "$backend" "$artifact" "$dir/$route.exe"; then
            printf '%s\t%s\tBUILD_FAIL\t0\t0\n' "$name" "$route"
            continue
        fi
        row="$(judge_run "$dir" "$route" "$dir/$route.exe")"
        if [[ "$kind" == refuse && "$row" != *$'\t'MEMERR$'\t'* ]]; then
            printf '%s\t%s\tADMITTED_CLEAN\t0\t0\n' "$name" "$route"
            continue
        fi
        printf '%s\n' "$row"
    done
}

: >"$WORK_DIR/verdict.tsv"
for source in "$CASES_REL"/programs/*.pgy; do
    name="$(basename "$source" .pgy)"
    dir="$WORK_REL/$name"
    mkdir -p "$dir"
    if ! env -u PGY_NATIVE_PIPELINE "$PGY" --native-pipeline "$source" --backend=c -o "$dir/native.exe" \
            >"$dir/native.log" 2>&1; then
        printf '%s\tnative\tORACLE_REFUSED\t0\t0\n' "$name" >>"$WORK_DIR/verdict.tsv"
        continue
    fi
    "$dir/native.exe" >"$dir/expected" 2>/dev/null
    echo $? >"$dir/native.rc"
    run_routes "$source" "$dir" program >>"$WORK_DIR/verdict.tsv"
done
for source in "$CASES_REL"/must_refuse/*.pgy; do
    name="$(basename "$source" .pgy)"
    dir="$WORK_REL/$name"
    mkdir -p "$dir"
    if env -u PGY_NATIVE_PIPELINE "$PGY" --native-pipeline "$source" --backend=c -o "$dir/native.exe" \
            >"$dir/native.log" 2>&1; then
        printf '%s\tnative\tNATIVE_ADMITS\t0\t0\n' "$name" >>"$WORK_DIR/verdict.tsv"
        continue
    fi
    echo 0 >"$dir/native.rc"
    : >"$dir/expected"
    run_routes "$source" "$dir" refuse >>"$WORK_DIR/verdict.tsv"
done

write=()
[[ "${PGY_OWNERSHIP_STRESS_WRITE_BASELINE:-0}" == 1 ]] && write=(--write-baseline)
"$PYTHON_BIN" "$ROOT_DIR/tests/self_hosted/parity/ownership/ownership_cleanup_stress_verdict.py" \
    "$WORK_DIR/verdict.tsv" "$CASES_REL/baseline.tsv" "${write[@]}" ||
    fail "FAIL; per-route logs are in $WORK_REL"
echo "[$LABEL] PASS"
