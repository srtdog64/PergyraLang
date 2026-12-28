#!/usr/bin/env bash
# Each read of a value is an independent value
# (docs/semantics/27_ownership_clean.md section 2.1). The self-host routes
# admitted programs with one storage behind two holders:
#
#     var b: Bag = Made(xs);   // Made stores xs into its result
#     b.xs[0] = 9;
#     Log(xs[0]);              // native: 1; default C and LLVM: 9
#
# The Clone selection followed the copies a later statement of the routine
# reads. It had no row for a value moved into one place and copied into
# another, for a member store that reaches the result, for a map or a Result
# beside a local, or for an argument that a later argument of the call
# changes. ast_collection_exclusive_one_holder_owner.pgy,
# ast_collection_exclusive_given_value_copy_owner.pgy and
# ast_collection_exclusive_argument_copy_owner.pgy select those Clones from
# the rows of ast_collection_exclusive_holding_fact_owner.pgy.
#
# The programs and their output are those of the native gate
# (tests/ownership/container_shared_storage_smoke.sh). Every program runs on
# the default backends its row names, and the C one also under
# AddressSanitizer: a freed storage may still hold the expected number.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
pgy_prepend_windows_runtime_paths

LABEL="one-storage-one-holder"
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
CC="${PGY_SELFHOST_CC:-gcc}"
JOBS="${PGY_GATE_JOBS:-4}"
CASES_REL="tests/cases/container_shared_storage"

fail() { echo "[$LABEL] $*" >&2; exit 1; }
pgy_require_runnable_binary_here "$LABEL" "$PGY" || exit 1
pgy_require_runnable_binary_here "$LABEL" "$DRIVER" || exit 1
command -v "$CC" >/dev/null 2>&1 || fail "missing C compiler: $CC"

cd "$ROOT_DIR"
mkdir -p .tmp/self_hosted
WORK_REL="$(mktemp -d .tmp/self_hosted/one-storage-one-holder.XXXXXX)"

# leg NAME LEG EXPECTED: one program on one leg; the reason of a failure goes
# to NAME.LEG.fail, which the caller prints.
leg() {
    local name="$1" leg="$2" expected="$3" base="$WORK_REL/$1.$2" actual flags
    trap 'touch "$base.done"' RETURN
    case "$leg" in
        c) flags=(--backend=c -o "$base.exe") ;;
        llvm) flags=(--backend=llvm -o "$base.exe") ;;
        c-asan) flags=(--backend=c --emit-c -o "$base.c") ;;
        *) echo "unknown leg $leg" >"$base.fail"; return 0 ;;
    esac
    env -u PGY_NATIVE_PIPELINE PGY_SELF_DRIVER_BIN="$DRIVER" "$PGY" "$CASES_REL/$name.pgy" "${flags[@]}" \
        >"$base.log" 2>&1 || { { echo "$name ($leg) was refused"; cat "$base.log"; } >"$base.fail"; return 0; }
    if [[ "$leg" == c-asan ]]; then
        "$CC" -std=c11 -g -O0 -fsanitize=address,undefined -fno-omit-frame-pointer \
            -Isrc -Isrc/runtime -pthread "$base.c" -lm -o "$base.exe" 2>"$base.log" ||
            { { echo "emitted C for $name did not compile"; cat "$base.log"; } >"$base.fail"; return 0; }
    fi
    # Handed-off storage is kept, not released (decision 2026-11-15), so
    # leaks are not checked; an invalid access or double free fails.
    ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 "./$base.exe" </dev/null >"$base.out" 2>"$base.log" ||
        { { echo "$name ($leg) exited non-zero"; cat "$base.log"; } >"$base.fail"; return 0; }
    actual="$(tr -d '\r' <"$base.out" | tr '\n' ' ' | sed 's/ *$//')"
    [[ "$actual" == "$expected" ]] ||
        echo "$name ($leg) printed '$actual', expected '$expected'" >"$base.fail"
}
export -f leg
export WORK_REL PGY DRIVER CC CASES_REL

programs=0
: >"$WORK_REL/legs"
while IFS=$'\t' read -r name expected native default; do
    [[ -n "$name" && "$name" != \#* ]] || continue
    [[ -f "$CASES_REL/$name.pgy" && -n "$expected" && -n "$default" ]] || fail "malformed row for $name"
    [[ "$default" != - ]] || continue
    programs=$((programs + 1))
    for one in $default; do printf '%s\0%s\0%s\0' "$name" "$one" "$expected"; done >>"$WORK_REL/legs"
    [[ " $default " != *" c "* ]] || printf '%s\0%s\0%s\0' "$name" c-asan "$expected" >>"$WORK_REL/legs"
done < <(tr -d '\r' <"$CASES_REL/programs.tsv")
[[ "$programs" -gt 0 ]] || fail "no program names a default backend"
xargs -0 -P "$JOBS" -n 3 bash -c 'set -o pipefail; leg "$@"' _ <"$WORK_REL/legs"

failures=0
total=0
while IFS= read -r -d '' name && IFS= read -r -d '' one && IFS= read -r -d '' _; do
    total=$((total + 1))
    if [[ -e "$WORK_REL/$name.$one.fail" ]]; then
        cat "$WORK_REL/$name.$one.fail" >&2
        failures=$((failures + 1))
    elif [[ ! -e "$WORK_REL/$name.$one.done" ]]; then
        echo "$name ($one) did not finish" >&2
        failures=$((failures + 1))
    fi
done <"$WORK_REL/legs"
[[ "$failures" -eq 0 ]] || fail "$failures of $total legs failed; evidence=$WORK_REL"
echo "[$LABEL] $programs programs keep every value independent on default C and LLVM, C clean under ASan ($total legs): PASS"
