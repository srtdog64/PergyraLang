# shared fail-closed LeakSanitizer report and calibration.
# The caller supplies its existing options and actual compiler/runtime flags.
# A nonempty expected leak remains a measured debt, not a clean result.
pgy_sanitizer_runtime_failure() {
    grep -Eiq 'ERROR: AddressSanitizer|ERROR: UndefinedBehaviorSanitizer|runtime error:|AddressSanitizer:DEADLYSIGNAL|UndefinedBehaviorSanitizer:DEADLYSIGNAL|LeakSanitizer.*(fatal error|does not work under ptrace)|Sanitizer.*CHECK failed' "$1"
}

# Return the exact original full summary, or empty string for a normal clean
# report, only after the caller has checked execution status and live controls.
# Any malformed/incomplete or duplicated diagnostic is refused.
pgy_lsan_exact_summary() {
    local log="$1" status headers summaries result
    [[ -f "$log" && -r "$log" ]] || return 1
    status=0
    pgy_sanitizer_runtime_failure "$log" || status=$?
    [[ "$status" == 1 ]] || return 1
    status=0
    headers="$(grep -Ec '^==[0-9]+==ERROR: LeakSanitizer: detected memory leaks$' "$log")" || status=$?
    [[ "$status" == 0 || "$status" == 1 ]] || return 1
    status=0
    summaries="$(grep -c '^SUMMARY: AddressSanitizer:' "$log")" || status=$?
    [[ "$status" == 0 || "$status" == 1 ]] || return 1
    if [[ "$headers" == 0 && "$summaries" == 0 ]]; then
        # Never classify an incomplete/unknown sanitizer diagnostic as clean.
        status=0
        grep -Eiq 'AddressSanitizer|LeakSanitizer|UndefinedBehaviorSanitizer' "$log" || status=$?
        [[ "$status" == 1 ]] || return 1
        return 0
    fi
    [[ "$headers" == 1 && "$summaries" == 1 ]] || return 1
    result="$(sed -n -E 's/^SUMMARY: AddressSanitizer: ([1-9][0-9]* byte\(s\) leaked in [1-9][0-9]* allocation\(s\)\.)$/\1/p' "$log")" || return 1
    [[ -n "$result" ]] || return 1
    printf '%s\n' "$result"
}

# Both actual toolchains must expose leak interception in the environment of
# the fixture. Expected leak exit may be 0 (listed debt) or strict nonzero.
# The clean control always exits zero and prints nothing.
pgy_lsan_calibrate() {
    local work="$1" label="$2" compiler="$3" asan_options="$4" lsan_options="$5" leak_exit="$6"
    shift 6
    local source="$work/lsan-$label.c" exe="$work/lsan-$label.exe" kind status summary report
    mkdir -p "$work" || return 1
    [[ ! -e "$source" && ! -e "$exe" ]] || return 1
    cat >"$source" <<'C' || return 1
#include <stdlib.h>
int main(int argc, char **argv) {
    (void)argv;
    unsigned char *volatile p = malloc(17);
    if (p == NULL) return 99;
    ((volatile unsigned char *)p)[0] = 1;
    if (argc == 1) free(p);
    p = NULL;
    return 0;
}
C
    "$compiler" -std=c11 -O0 -g -fno-omit-frame-pointer "$@" "$source" -o "$exe" \
        >"$work/lsan-$label.build" 2>&1 || return 1
    for kind in clean leak; do
        local args=()
        [[ "$kind" != leak ]] || args=(leak)
        status=0; report="$work/lsan-$label-$kind.err"
        ASAN_OPTIONS="$asan_options" LSAN_OPTIONS="$lsan_options" \
            "$exe" "${args[@]}" >"$work/lsan-$label-$kind.out" 2>"$report" || status=$?
        [[ ! -s "$work/lsan-$label-$kind.out" ]] || return 1
        summary="$(pgy_lsan_exact_summary "$report")" || return 1
        if [[ "$kind" == clean ]]; then
            [[ "$status" == 0 && ! -s "$report" && -z "$summary" ]] || return 1
        else
            [[ "$summary" == '17 byte(s) leaked in 1 allocation(s).' ]] || return 1
            if [[ "$leak_exit" == reported ]]; then
                # Preserve the caller's default/inherited exit policy, but
                # never accept a signal or timeout as detector calibration.
                [[ "$status" -lt 124 ]] || return 1
            else
                [[ "$status" == "$leak_exit" ]] || return 1
            fi
        fi
    done
}
