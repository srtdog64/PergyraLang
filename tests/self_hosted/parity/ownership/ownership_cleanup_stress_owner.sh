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
# Only a borrow diagnostic earns REFUSED_OK. Track a code generation block
# separately. An admitted negative has no native stdout oracle, but both runs
# must finish, and leak accounting still applies. Admission fails the
# comparison if the baseline required a semantic refusal.
# PGY_OWNERSHIP_STRESS_WRITE_BASELINE=1 records a complete, safe run.
set -euo pipefail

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
JUDGE_DIR="$ROOT_DIR/tests/self_hosted/parity/ownership"
OBSERVE="$JUDGE_DIR/ownership_cleanup_stress_observe.py"

fail() { echo "[$LABEL] $*" >&2; exit 1; }
pgy_require_runnable_binary_here "$LABEL" "$PGY" || exit 1
pgy_require_runnable_binary_here "$LABEL" "$DRIVER" || exit 1
command -v "$CLANG" >/dev/null 2>&1 || fail "missing LLVM compiler: $CLANG"
[[ -n "$PYTHON_BIN" ]] || fail "python is required"

"$PYTHON_BIN" -B "$JUDGE_DIR/ownership_cleanup_stress_controls.py" || fail "judge controls failed"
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
    sed -E 's/^(define [^{]*\))([^{]*)\{[[:space:]]*$/\1\2 sanitize_address {/' "$2" >"$2.asan.ll" || return 1
    "$CLANG" "${flags[@]}" -x ir "$2.asan.ll" -x none "$WORK_REL/runtime.o" -lm -o "$3" >"$3.build.log" 2>&1
}

# A normal compiler refusal has exit status 1, a diagnostic and no artifact.
# A failed verified-MIR export supplies the refusal for both general routes.
run_routes() {
    local source="$1" dir="$2" kind="$3" name mir_rc=0 route backend ext artifact rc log
    name="$(basename "$dir")"
    "$DRIVER" --emit-mir-json-verified "$source" -o "$dir/p.mir.json" >"$dir/mir.log" 2>&1 || mir_rc=$?
    for route in "${ROUTES[@]}"; do
        backend="${route#*-}"
        ext=c; [[ "$backend" == llvm ]] && ext=ll
        artifact="$dir/$route.$ext"
        log="$dir/$route.log"
        rc=0
        if [[ "$route" == default-* ]]; then
            env -u PGY_NATIVE_PIPELINE PGY_SELF_DRIVER_BIN="$DRIVER" "$PGY" "$source" \
                "--backend=$backend" "--emit-$backend" -o "$artifact" >"$log" 2>&1 || rc=$?
        elif [[ $mir_rc -ne 0 || ! -s "$dir/p.mir.json" ]]; then
            rc=$mir_rc
            log="$dir/mir.log"
            artifact="$dir/p.mir.json"
        else
            "$DRIVER" "--mir-json-backend=$backend" "$dir/p.mir.json" -o "$artifact" >"$log" 2>&1 || rc=$?
        fi
        if [[ $rc -eq 1 && ! -e "$artifact" ]]; then
            "$PYTHON_BIN" "$OBSERVE" "$kind" "$dir" "$route" "$log"
        elif [[ $rc -ne 0 || ! -s "$artifact" ]]; then
            printf '%s\t%s\tEMIT_FAIL\t0\t0\n' "$name" "$route"
        elif ! sanitize_build "$backend" "$artifact" "$dir/$route.exe"; then
            printf '%s\t%s\tBUILD_FAIL\t0\t0\n' "$name" "$route"
        else
            "$PYTHON_BIN" "$OBSERVE" "$kind" "$dir" "$route"
        fi
    done
}

# Reuse Stage 1's written Clone as a control for the inferred copy.
explicit=tests/self_hosted/parity/fixture/formal_element_copy_stage1/explicit.pgy
: >"$WORK_DIR/verdict.tsv"
for source in "$CASES_REL"/programs/*.pgy "$explicit"; do
    name="$(basename "$source" .pgy)"
    dir="$WORK_REL/$name"
    mkdir -p "$dir"
    if ! env -u PGY_NATIVE_PIPELINE "$PGY" --native-pipeline "$source" --backend=c -o "$dir/native.exe" \
            >"$dir/native.log" 2>&1; then
        printf '%s\tnative\tORACLE_REFUSED\t0\t0\n' "$name" >>"$WORK_DIR/verdict.tsv"
        continue
    fi
    rc=0
    timeout 120 "$dir/native.exe" >"$dir/expected" 2>"$dir/native.err" || rc=$?
    if [[ $rc -ge 124 ]]; then
        printf '%s\tnative\tORACLE_INVALID\t0\t0\n' "$name" >>"$WORK_DIR/verdict.tsv"
        continue
    fi
    echo "$rc" >"$dir/native.rc"
    run_routes "$source" "$dir" program >>"$WORK_DIR/verdict.tsv"
    # These programs carry the same verified ownership facts on both
    # routes. Matching stdout and aggregate leak bounds can hide a lost
    # retirement in one projection. Compare the unsanitized artifacts.
    for pair in c.c llvm.ll; do
        if [[ -s "$dir/general-$pair" && -s "$dir/default-$pair" ]]; then
            cmp -s "$dir/general-$pair" "$dir/default-$pair" ||
                fail "$name: default and verified MIR ${pair%.*} artifacts differ"
        fi
    done
done
for source in "$CASES_REL"/must_refuse/*.pgy; do
    name="$(basename "$source" .pgy)"
    dir="$WORK_REL/$name"
    mkdir -p "$dir"
    rc=0
    env -u PGY_NATIVE_PIPELINE "$PGY" --native-pipeline --error-format=json "$source" --backend=c \
        -o "$dir/native.exe" >"$dir/native.log" 2>&1 || rc=$?
    if [[ $rc -eq 0 ]]; then
        printf '%s\tnative\tNATIVE_ADMITS\t0\t0\n' "$name" >>"$WORK_DIR/verdict.tsv"
        continue
    elif [[ $rc -ne 1 || -e "$dir/native.exe" ]]; then
        printf '%s\tnative\tORACLE_INVALID\t0\t0\n' "$name" >>"$WORK_DIR/verdict.tsv"
        continue
    fi
    "$PYTHON_BIN" "$OBSERVE" native "$dir" native "$dir/native.log" >>"$WORK_DIR/verdict.tsv"
    run_routes "$source" "$dir" refuse >>"$WORK_DIR/verdict.tsv"
done

write=()
[[ "${PGY_OWNERSHIP_STRESS_WRITE_BASELINE:-0}" == 1 ]] && write=(--write-baseline)
"$PYTHON_BIN" "$JUDGE_DIR/ownership_cleanup_stress_verdict.py" \
    "$WORK_DIR/verdict.tsv" "$CASES_REL/baseline.tsv" "${write[@]}" ||
    fail "FAIL; per-route logs are in $WORK_REL"
echo "[$LABEL] PASS"
