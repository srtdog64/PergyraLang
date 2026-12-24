#!/usr/bin/env bash
# A timed channel operation sees what the other side did while its lock was
# open: a message or a close that comes before the wait starts, and a message
# or a free place that comes as the deadline passes.
set -euo pipefail
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$ROOT_DIR"
CC_BIN="${CC:-gcc}"
mkdir -p .tmp
WORK="$(mktemp -d .tmp/channel-timeout-wakeup.XXXXXX)"
trap 'rm -rf "$WORK"' EXIT
LIBRARIES=(-pthread -lm)
case "$(uname -s)" in MINGW*|MSYS*|CYGWIN*) LIBRARIES+=(-lws2_32) ;; esac
"$CC_BIN" -std=gnu11 -O2 -Isrc tests/runtime/channel_timeout_wakeup_runtime.c \
    -o "$WORK/channel_timeout_wakeup.exe" "${LIBRARIES[@]}" \
    >"$WORK/build.log" 2>&1 || { cat "$WORK/build.log" >&2; exit 1; }
"$WORK/channel_timeout_wakeup.exe" >"$WORK/run.out" 2>"$WORK/run.err" ||
    { cat "$WORK/run.err" >&2; exit 1; }
tr -d '\r' <"$WORK/run.out" | grep -Fxq 'channel timeout wakeup: ok' ||
    { cat "$WORK/run.out" "$WORK/run.err" >&2; exit 1; }
echo '[channel-timeout-wakeup] message, close and free place seen by timed operations: PASS'
