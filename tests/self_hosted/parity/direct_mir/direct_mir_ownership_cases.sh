#!/usr/bin/env bash
# direct_mir_ownership_cases.sh LABEL DIRECTORY
# Runs every program of DIRECTORY on the general C and LLVM routes.
# Each fixture says what it does in its first lines:
#   // prints A|B       its stdout, one line per part, as native prints it
#   // reads A|B        its stdin, one line per part (empty if absent)
#   // stops TEXT       after printing, it aborts with TEXT on stderr
#   // leaves N/M       bytes and allocations it does not free (none if absent)
#   // refused TEXT     both routes refuse it with TEXT and write no artifact
#   // unproduced TEXT  the source checks refuse it with TEXT and write no MIR
# Admitted programs run under ASan and LSan on both routes, and --verify-reuse,
# which replays the plan verification the compile reuses, writes the same
# artifact.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
pgy_prepend_windows_runtime_paths

LABEL="${1:?label}"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
CASES_REL="${2:?case directory}"
WORK_REL=".tmp/self_hosted/${LABEL//-/_}"
WORK_DIR="$ROOT_DIR/$WORK_REL"
CC="${PGY_SELFHOST_CC:-gcc}"; CLANG="${PGY_SELFHOST_CLANG:-clang}"

fail() { echo "[$LABEL] $*" >&2; exit 1; }
pgy_require_runnable_binary_here "$LABEL" "$DRIVER" || exit 1
mkdir -p "$WORK_DIR"
rm -rf "${WORK_DIR:?}"/*

# This gate allows known leak totals, so LSan intentionally exits zero.
# Prove the detector is live in each actual compiler runtime instead of
# interpreting an absent summary as zero when the detector failed.
sanitizer_runtime_failure() {
    grep -Eq 'ERROR: AddressSanitizer|runtime error:|AddressSanitizer:DEADLYSIGNAL|LeakSanitizer has encountered a fatal error|LeakSanitizer does not work under ptrace|Sanitizer.*CHECK failed' "$1"
}

cat >"$WORK_DIR/lsan-calibration.c" <<'C'
#include <stdlib.h>
int main(int argc, char **argv) {
    (void)argv;
    unsigned char *p = malloc(17);
    if (p == NULL) return 2;
    ((volatile unsigned char *)p)[0] = 1;
    if (argc == 1) free(p);
    return 0;
}
C

calibrate_sanitizer() {
    local label="$1" compiler="$2" status left kind
    shift 2
    "$compiler" -std=c11 -O0 -g -fno-omit-frame-pointer "$@" \
        "$WORK_DIR/lsan-calibration.c" -o "$WORK_DIR/lsan-calibration-$label.exe" \
        >"$WORK_DIR/lsan-calibration-$label.build" 2>&1 ||
        { cat "$WORK_DIR/lsan-calibration-$label.build" >&2; fail "$label LSan calibration did not compile"; }
    for kind in clean leak; do
        local args=()
        [[ "$kind" != leak ]] || args=(leak)
        status=0
        ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 LSAN_OPTIONS=use_stacks=0:use_registers=0:exitcode=0 \
            "$WORK_DIR/lsan-calibration-$label.exe" "${args[@]}" \
            >"$WORK_DIR/lsan-calibration-$label-$kind.out" 2>"$WORK_DIR/lsan-calibration-$label-$kind.err" || status=$?
        local err="$WORK_DIR/lsan-calibration-$label-$kind.err"
        if [[ "$status" != 0 || -s "$WORK_DIR/lsan-calibration-$label-$kind.out" ]] || sanitizer_runtime_failure "$err"; then
            cat "$err" >&2; fail "$label LSan $kind calibration failed"
        fi
        left="$(sed -n -E 's,^SUMMARY: AddressSanitizer: ([0-9]+) byte\(s\) leaked in ([0-9]+) allocation\(s\)\.$,\1/\2,p' "$err")"
        if [[ "$kind" == clean ]]; then
            [[ ! -s "$err" && -z "$left" ]] || { cat "$err" >&2; fail "$label LSan clean calibration was not clean"; }
        else
            [[ "$left" == 17/1 ]] && grep -Fq 'LeakSanitizer: detected memory leaks' "$err" ||
                { cat "$err" >&2; fail "$label LSan calibration did not report the known 17-byte leak"; }
        fi
    done
}
calibrate_sanitizer c "$CC" -fsanitize=address,undefined
calibrate_sanitizer llvm "$CLANG" -fsanitize=address

"$CLANG" -g -O0 -fsanitize=address -DPGY_LLVM_ENABLED -D_POSIX_C_SOURCE=200809L -D_XOPEN_SOURCE=700 -D_DEFAULT_SOURCE \
    -std=c11 -pthread -I"$ROOT_DIR/src" -I"$ROOT_DIR/src/runtime" \
    -c "$ROOT_DIR/src/runtime/pgy_runtime_lib.c" -o "$WORK_DIR/runtime.o" 2>"$WORK_DIR/runtime.log" ||
    { cat "$WORK_DIR/runtime.log" >&2; fail "runtime object did not compile"; }

says() { sed -n "s,^// $2 ,,p" "$ROOT_DIR/$CASES_REL/$1.pgy" | tr -d '\r'; }

# project NAME BACKEND OUTPUT [flag]
project() {
    (cd "$ROOT_DIR" && "$DRIVER" "--mir-json-backend=$2" "$WORK_REL/$1.mir.json" ${4:+"$4"} -o "$WORK_REL/$3") \
        >"$WORK_DIR/$3.log" 2>&1
}

refused() { # refused NAME TEXT
    local backend
    for backend in c llvm; do
        if project "$1" "$backend" "$1.$backend"; then fail "$backend admitted $1"; fi
        [[ ! -e "$WORK_DIR/$1.$backend" ]] || fail "$backend refused $1 but wrote an artifact"
        grep -Fq "$2" "$WORK_DIR/$1.$backend.log" ||
            { tail -3 "$WORK_DIR/$1.$backend.log" >&2; fail "$backend refused $1 for another reason"; }
        if [[ "$LABEL" == direct-mir-stale-storage-access &&
              ( "$1" == store_then_push || "$1" == store_then_grow ) ]]; then
            printf '[%s] case=%s backend=%s refused=1 no_artifact=1 expected_diagnostic=1\n' "$LABEL" "$1" "$backend"
        fi
    done
}

runs() { # runs NAME PRINTS LEAVES
    local name="$1" backend status left want="$3" stops ends=0
    stops="$(says "$name" stops)"; [[ -z "$stops" ]] || ends=134
    printf '%s\n' "$2" | tr '|' '\n' >"$WORK_DIR/$name.expected"
    says "$name" reads | tr '|' '\n' >"$WORK_DIR/$name.stdin"
    for backend in c llvm; do
        project "$name" "$backend" "$name.$backend" ||
            { tail -3 "$WORK_DIR/$name.$backend.log" >&2; fail "$backend refused $name"; }
        project "$name" "$backend" "$name.replayed.$backend" --verify-reuse ||
            { tail -3 "$WORK_DIR/$name.replayed.$backend.log" >&2; fail "$backend refused $name under --verify-reuse"; }
        cmp -s "$WORK_DIR/$name.$backend" "$WORK_DIR/$name.replayed.$backend" ||
            fail "$backend wrote another artifact for $name under --verify-reuse"
        if [[ "$backend" == c ]]; then
            "$CC" -x c -std=c11 -O0 -g -fsanitize=address,undefined -fno-omit-frame-pointer -D_POSIX_C_SOURCE=200809L \
                -I"$ROOT_DIR/src" -I"$ROOT_DIR/src/runtime" -pthread "$WORK_DIR/$name.c" -o "$WORK_DIR/$name-c.exe" -lm \
                >"$WORK_DIR/$name.c.build" 2>&1 || { cat "$WORK_DIR/$name.c.build" >&2; fail "C of $name did not compile"; }
        else
            sed -E 's/^(define [^{]*\))([^{]*)\{[[:space:]]*$/\1\2 sanitize_address {/' "$WORK_DIR/$name.llvm" >"$WORK_DIR/$name.ll"
            "$CLANG" -g -O0 -fsanitize=address -x ir "$WORK_DIR/$name.ll" -x none "$WORK_DIR/runtime.o" -pthread -lm \
                -o "$WORK_DIR/$name-llvm.exe" >"$WORK_DIR/$name.llvm.build" 2>&1 ||
                { cat "$WORK_DIR/$name.llvm.build" >&2; fail "LLVM of $name did not compile"; }
        fi
        status=0
        ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 LSAN_OPTIONS=use_stacks=0:use_registers=0:exitcode=0 \
            "$WORK_DIR/$name-$backend.exe" <"$WORK_DIR/$name.stdin" >"$WORK_DIR/$name.$backend.raw" 2>"$WORK_DIR/$name.$backend.err" || status=$?
        [[ "$status" == "$ends" ]] && ! sanitizer_runtime_failure "$WORK_DIR/$name.$backend.err" ||
            { cat "$WORK_DIR/$name.$backend.err" >&2; fail "$name: $backend run ended with status $status, not $ends"; }
        [[ -z "$stops" ]] || grep -Fq "$stops" "$WORK_DIR/$name.$backend.err" ||
            { cat "$WORK_DIR/$name.$backend.err" >&2; fail "$name: $backend stopped for another reason"; }
        tr -d '\r' <"$WORK_DIR/$name.$backend.raw" | cmp -s "$WORK_DIR/$name.expected" - ||
            { cat "$WORK_DIR/$name.$backend.raw" >&2; fail "$name: $backend printed other output"; }
        left="$(sed -n -E 's,^SUMMARY: AddressSanitizer: ([0-9]+) byte\(s\) leaked in ([0-9]+) allocation\(s\)\.$,\1/\2,p' \
            "$WORK_DIR/$name.$backend.err")"
        [[ "$left" == "$want" ]] || fail "$name: $backend leaves '${left:-nothing}', expected '${want:-nothing}'"
        if [[ "$LABEL" == direct-mir-stale-storage-access &&
              ( "$name" == compound_plain_array_storage_birth ||
                "$name" == record_in_loop_of_outer_rows || "$name" == record_in_loop_then_push ) ]]; then
            local stderr_empty=0
            [[ -s "$WORK_DIR/$name.$backend.err" ]] || stderr_empty=1
            printf '[%s] case=%s backend=%s status=%s stdout_equal=1 verify_reuse_equal=1 sanitizer_failure=0 leak_summary=%s expected_leak=%s stderr_empty=%s\n' \
                "$LABEL" "$name" "$backend" "$status" "${left:-none}" "${want:-none}" "$stderr_empty"
        fi
    done
}

one() {
    local name="$1" text prints stop
    text="$(says "$name" refused)"; prints="$(says "$name" prints)"; stop="$(says "$name" unproduced)"
    [[ -n "$text$prints$stop" ]] || fail "$name says neither what it prints nor why it is refused"
    if (cd "$ROOT_DIR" && "$DRIVER" --emit-mir-json-verified "$CASES_REL/$name.pgy" -o "$WORK_REL/$name.mir.json") \
        >"$WORK_DIR/$name.producer.log" 2>&1; then
        [[ -z "$stop" ]] || fail "$name: the source checks admitted it"
    elif [[ -z "$stop" ]]; then
        tail -3 "$WORK_DIR/$name.producer.log" >&2; fail "$name: MIR production failed"
    else
        [[ ! -e "$WORK_DIR/$name.mir.json" ]] || fail "$name was refused but its MIR was written"
        grep -Fq "$stop" "$WORK_DIR/$name.producer.log" ||
            { tail -3 "$WORK_DIR/$name.producer.log" >&2; fail "$name was refused for another reason"; }
        if [[ "$LABEL" == direct-mir-stale-storage-access && "$name" == record_then_push_then_read ]]; then
            printf '[%s] case=%s producer_refused=1 no_mir=1 expected_diagnostic=1\n' "$LABEL" "$name"
        fi
        return 0
    fi
    if [[ -n "$text" ]]; then refused "$name" "$text"; else runs "$name" "$prints" "$(says "$name" leaves)"; fi
}

names=()
for path in "$ROOT_DIR/$CASES_REL"/*.pgy; do name="${path##*/}"; names+=("${name%.pgy}"); done
# Four lanes; a lane stops at its first failure.
lanes=()
for lane in 0 1 2 3; do
    ( row="$lane"; while (( row < ${#names[@]} )); do one "${names[row]}"; row=$((row + 4)); done ) &
    lanes+=("$!")
done
bad=0
for lane in "${lanes[@]}"; do wait "$lane" || bad=1; done
[[ "$bad" == 0 ]] || fail "a case failed"

admitted="$(grep -l '^// prints ' "$ROOT_DIR/$CASES_REL"/*.pgy | wc -l | tr -d ' ')"
clean="$(grep -L -E '^// (leaves|refused|unproduced) ' "$ROOT_DIR/$CASES_REL"/*.pgy | wc -l | tr -d ' ')"
echo "[$LABEL] $admitted programs run under ASan on C and LLVM, $clean of them without a leak; $((${#names[@]} - admitted)) refused: PASS"
