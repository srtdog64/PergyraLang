#!/usr/bin/env bash
# Exercise the real parser build cache with a deterministic stand-in. No compiler
# or cached executable runs. This checks reuse decisions, not AST parity.
set -euo pipefail

source "$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)/parser_tool_build_leg.sh"
command -v sha256sum >/dev/null || exit 1

work="$(mktemp -d "${TMPDIR:-/tmp}/parser-cache.XXXXXXXX")"
work="$(cd "$work" && pwd)"
trap 'rm -rf -- "$work"' EXIT
ROOT_DIR="$work/project with spaces"
sources="$ROOT_DIR/src/self_hosted"
cache="$ROOT_DIR/.tmp/self_hosted/parser"
PGY="$work/compiler-version"
entry="$sources/main.pgy"
mkdir -p "$sources"
printf 'compiler-v1\n' >"$PGY"
printf 'import "dep.pgy";\n' >"$entry"
printf 'func Dep() -> Int { return 1; }\n' >"$sources/dep.pgy"

pgy_path_for_bash_tool() { printf '%s\n' fixture_compile; }
pgy_path_for_compiler() { printf '%s\n' "$2"; }

fixture_compile() {
    [[ $# == 5 && $2 == --native-pipeline && $3 == --backend=c && $4 == -o ]] || return 2
    printf 'built\n' >>"$work/calls"
    {
        printf '%s\n' "$1" "$3"
        cat "$PGY" "$1" src/self_hosted/dep.pgy
    } >"$5"
}

check_case() {
    local label="$1" expected="$2" actual=hit
    (cd "$ROOT_DIR" && fixture_compile "${entry#"$ROOT_DIR"/}" --native-pipeline \
        --backend=c -o "$work/clean")
    : >"$work/calls"
    pgy_selfhost_compile_parser_tool "$label" "$entry" c "$work/$label.out" "$work/$label.log"
    if [[ -s "$work/calls" ]]; then actual=miss; fi
    if ! cmp -s "$work/clean" "$work/$label.out" || [[ "$actual" != "$expected" ]]; then
        echo "FAIL $label expected=$expected actual=$actual" >&2
        exit 1
    fi
    echo "PASS $label $actual"
}

check_case cold miss
check_case warm hit
printf '// edit\n' >>"$entry"
check_case content miss
printf 'func Dep() -> Int { return 2; }\n' >"$sources/dep.pgy"
check_case dependency miss
# Keep both names in the source set for both calls. Only the selected path changes.
cp "$entry" "$sources/other.pgy"
check_case expanded_set miss
entry="$sources/other.pgy"
check_case path miss
printf 'compiler-v2\n' >"$PGY"
check_case compiler miss
PARSER_TOOL_CACHE_SCHEMA="${PARSER_TOOL_CACHE_SCHEMA}-probe"
check_case schema miss
rm -- "$cache/main_c.build.key"
check_case missing_stamp miss
printf 'stale\n' >"$cache/main_c.build.key"
check_case stale_stamp miss
rm -- "$cache/main_c.exe"
check_case missing_output miss
check_case restored hit
# A valid input stamp alone cannot establish that its output is still intact.
printf 'stale\n' >"$cache/main_c.exe"
check_case stale_output miss
# Alter one byte without changing length, then verify the rebuilt result is reusable.
printf X | dd of="$cache/main_c.exe" bs=1 count=1 conv=notrunc 2>/dev/null
check_case same_size_damage miss
check_case repaired hit
stamp="$cache/main_c.build.key"
record="$(cat "$stamp")"
[[ "$record" == *'|output-sha256='* ]]
printf '%s\n' "${record%|output-sha256=*}" >"$stamp"
check_case legacy_stamp miss
printf 'extra\n' >>"$stamp"
check_case malformed_stamp miss
check_case final hit

# Calls in an if condition suppress Bash errexit inside the function.
# Check the explicit status and whether a new cache record was published.
failures=0
check_error() {
    local label="$1" expected="$2" rc=0 stamped=no built=no
    : >"$work/calls"
    if pgy_selfhost_compile_parser_tool "$label" "$entry" c "$work/$label.out" "$work/$label.log"; then
        rc=0
    else
        rc=$?
    fi
    if [[ -f "$stamp" ]]; then stamped=yes; fi
    if [[ -s "$work/calls" ]]; then built=yes; fi
    if [[ "$rc:$stamped:$built" != "$expected" ]]; then
        echo "FAIL $label status:stamp:built=$rc:$stamped:$built expected=$expected" >&2
        failures=$((failures + 1))
    else
        echo "PASS $label status:stamp:built=$rc:$stamped:$built"
    fi
}

cp() { return 73; }
check_error hit_copy 73:yes:no
rm -- "$stamp"
check_error fresh_copy 73:no:yes
unset -f cp
rm -f -- "$stamp"
mkdir "$stamp"
check_error stamp_open 1:no:yes
rmdir "$stamp"

# Simulate a write that reports failure even though bytes reached the file.
printf() {
    builtin printf "$@" || return 1
    if [[ "$1" == *'|output-sha256='* ]]; then return 74; fi
    return 0
}
check_error stamp_write 74:no:yes
unset -f printf
rm -f -- "$stamp"
check_case recovery miss
printf '// force a fresh compile\n' >>"$entry"
fixture_compile() {
    printf 'built\n' >>"$work/calls"
    printf 'partial\n' >"$5"
    return 75
}
check_error compile 1:no:yes
[[ "$failures" == 0 ]]
