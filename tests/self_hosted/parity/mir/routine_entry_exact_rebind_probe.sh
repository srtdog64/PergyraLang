#!/usr/bin/env bash
# `build = F(build)` moves the routine build: the native compiler must not copy
# its Arrays in the routine entry, the tracked statement or the for lowering.
set -euo pipefail
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
pgy_prepend_windows_runtime_paths
LABEL="routine-entry-exact-rebind-probe"
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
ENTRY_FIXTURE="tests/self_hosted/fixtures/routine_entry_exact_rebind_probe.pgy"
BUILD_TIMEOUT="${PGY_SELFHOST_PROBE_BUILD_TIMEOUT:-300}s"
fail() { echo "[$LABEL] $*; evidence: ${WORK_DIR:-not-created}" >&2; exit 1; }
pgy_require_runnable_binary_here "$LABEL" "$PGY" || exit 1
for tool in timeout mktemp python; do
    command -v "$tool" >/dev/null 2>&1 || fail "missing tool: $tool"
done
mkdir -p "$ROOT_DIR/.tmp/self_hosted"
WORK_DIR="$(mktemp -d "$ROOT_DIR/.tmp/self_hosted/routine_entry_rebind.XXXXXX")"
WORK_REL="${WORK_DIR#"$ROOT_DIR"/}"
echo "[$LABEL] evidence: $WORK_DIR"
cd "$ROOT_DIR"
if ! timeout "$BUILD_TIMEOUT" "$PGY" "$ENTRY_FIXTURE" --native-pipeline \
    --emit-c -o "$WORK_REL/routine-entry.c" \
    > "$WORK_DIR/routine-entry.emit.out" \
    2> "$WORK_DIR/routine-entry.emit.err"; then
    cat "$WORK_DIR/routine-entry.emit.out" \
        "$WORK_DIR/routine-entry.emit.err" >&2
    fail "routine-entry exact-rebind emission failed"
fi
python - "$WORK_DIR/routine-entry.c" <<'PY'
import pathlib
import re
import sys

source = pathlib.Path(sys.argv[1]).read_text(encoding="utf-8")

def body_of(name: str) -> str:
    pattern = re.compile(
        rf"\n[^\n;]*\bpgy_u_{re.escape(name)}\([^;]*?\)\n\{{",
        re.DOTALL,
    )
    matches = list(pattern.finditer(source))
    if len(matches) != 1:
        raise SystemExit(
            f"expected one emitted definition for {name}, found {len(matches)}"
        )
    start = matches[0].end() - 1
    depth = 0
    quote = None
    escaped = False
    line_comment = False
    block_comment = False
    i = start
    while i < len(source):
        char = source[i]
        next_char = source[i + 1] if i + 1 < len(source) else ""
        if line_comment:
            if char == "\n":
                line_comment = False
        elif block_comment:
            if char == "*" and next_char == "/":
                block_comment = False
                i += 1
        elif quote is not None:
            if escaped:
                escaped = False
            elif char == "\\":
                escaped = True
            elif char == quote:
                quote = None
        elif char == "/" and next_char == "/":
            line_comment = True
            i += 1
        elif char == "/" and next_char == "*":
            block_comment = True
            i += 1
        elif char in ('"', "'"):
            quote = char
        elif char == "{":
            depth += 1
        elif char == "}":
            depth -= 1
            if depth == 0:
                return source[start : i + 1]
        i += 1
    raise SystemExit(f"unterminated emitted definition for {name}")

for routine in (
    "SelfMirRoutineFromInput",
    "SelfMirLowerTrackedStatementFromArtifact",
    "SelfMirLowerForFromArtifact",
):
    clones = len(re.findall(r"\bpgy_array_clone_[A-Za-z0-9_]+\s*\(",
                            body_of(routine)))
    if clones != 0:
        raise SystemExit(
            f"{routine} emitted {clones} whole-build array Clone calls"
        )
print("routine-entry exact-rebind clone projection: PASS")
PY
