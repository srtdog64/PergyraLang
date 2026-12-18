#!/usr/bin/env bash
# ArraySort of Array<String> sorts in strcmp (unsigned byte) order without
# depending on the C library's qsort algorithm. The runtime sort is a 3-way
# radix quicksort with common-prefix skipping; the slow-sort adversarial
# shapes (long common prefixes, two identical long strings beside a bulk of
# one-byte strings) must finish in the CPU budget and stay ordered.
set -euo pipefail
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$ROOT_DIR"
CC_BIN="${CC:-gcc}"
WORK="$(mktemp -d .tmp/string-sort-runtime.XXXXXX)"
trap 'rm -rf "$WORK"' EXIT
"$CC_BIN" -std=c11 -O2 -Wall -Wextra -Werror=implicit-function-declaration \
    -Isrc tests/runtime/string_sort_runtime.c -o "$WORK/string_sort_runtime.exe" \
    -pthread -lm >"$WORK/build.log" 2>&1 || { cat "$WORK/build.log" >&2; exit 1; }
"$WORK/string_sort_runtime.exe" >"$WORK/run.out" 2>"$WORK/run.err" || {
    cat "$WORK/run.err" >&2
    exit 1
}
grep -Fxq 'string sort runtime: ok' "$WORK/run.out" ||
    { cat "$WORK/run.out" "$WORK/run.err" >&2; exit 1; }
[[ ! -s "$WORK/run.err" ]] || { cat "$WORK/run.err" >&2; exit 1; }
echo '[string-sort-runtime] strcmp-order equivalence and adversarial shapes: PASS'
