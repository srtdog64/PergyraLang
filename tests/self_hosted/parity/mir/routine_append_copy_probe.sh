#!/usr/bin/env bash
# Appending a routine copies its rows: the target's Arrays and Strings are
# not the source's.
set -euo pipefail
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
source "$ROOT_DIR/tests/self_hosted/parity/emitted_c_runtime_header_owner.sh"
pgy_prepend_windows_runtime_paths
LABEL="routine-append-copy-probe"
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
CC="${PGY_SELFHOST_CC:-gcc}"
FIXTURE="tests/self_hosted/fixtures/routine_append_copy_probe.pgy"
COPY_OWNER="src/self_hosted/mir/routine_cfg_append_owner.pgy"
BUILD_TIMEOUT="${PGY_SELFHOST_PROBE_BUILD_TIMEOUT:-300}s"
STEP_TIMEOUT="${PGY_SELFHOST_PROBE_TIMEOUT:-45}s"
fail() { echo "[$LABEL] $*; evidence: ${WORK_DIR:-not-created}" >&2; exit 1; }
pgy_require_runnable_binary_here "$LABEL" "$PGY" || exit 1
for tool in "$CC" timeout mktemp sha256sum python; do
    command -v "$tool" >/dev/null 2>&1 || fail "missing tool: $tool"
done
mkdir -p "$ROOT_DIR/.tmp/self_hosted"
WORK_DIR="$(mktemp -d "$ROOT_DIR/.tmp/self_hosted/routine_append_copy.XXXXXX")"
WORK_REL="${WORK_DIR#"$ROOT_DIR"/}"
echo "[$LABEL] evidence: $WORK_DIR"
cd "$ROOT_DIR"
sha256sum "$FIXTURE" "$COPY_OWNER" "$PGY" > "$WORK_DIR/source-before.sha256"
if ! timeout "$BUILD_TIMEOUT" "$PGY" "$FIXTURE" --native-pipeline --emit-c \
    -o "$WORK_REL/probe.c" > "$WORK_DIR/emit.out" 2> "$WORK_DIR/emit.err"; then
    cat "$WORK_DIR/emit.out" "$WORK_DIR/emit.err" >&2
    fail "native bootstrap probe emission failed"
fi
sha256sum "$FIXTURE" "$COPY_OWNER" "$PGY" > "$WORK_DIR/source-after.sha256"
cmp -s "$WORK_DIR/source-before.sha256" "$WORK_DIR/source-after.sha256" ||
    fail "probe/owners/launcher changed during emission"
export PGY_SELFHOST_CC_PROFILE=test
pgy_selfhost_select_emitted_c_compile_profile

# The program checks the copied values; a second main in the same translation
# unit checks that the storage is separate.
python - "$WORK_DIR/probe.c" "$WORK_DIR/identity.c" <<'PY'
import pathlib
import sys
source = pathlib.Path(sys.argv[1]).read_text(encoding="utf-8")
suffix = r"""
#undef main
int main(void) {
    SelfMirRoutineBuild source = pgy_u_RoutineAppendCopyProbeSource();
    SelfMirCfgRows target = pgy_u_SelfMirAppendCfg(
        pgy_u_SelfMirCfgRowsEmpty(), source.cfg);
    void *from[4] = { source.cfg.blocks.intent_roles.data,
        source.cfg.instructions.binding_source_syntax_ids.data,
        source.cfg.local_refs.source_statement_syntax_ids.data,
        (void *)source.cfg.blocks.intent_roles.data[0] };
    void *into[4] = { target.blocks.intent_roles.data,
        target.instructions.binding_source_syntax_ids.data,
        target.local_refs.source_statement_syntax_ids.data,
        (void *)target.blocks.intent_roles.data[0] };
    for (int i = 0; i < 4; ++i) {
        if (from[i] == NULL || into[i] == NULL || from[i] == into[i]) {
            fprintf(stderr, "appended row shares storage with its source: %d\n", i);
            return 1;
        }
    }
    puts("routine-append-copy-ready");
    return 0;
}
"""
pathlib.Path(sys.argv[2]).write_text("#define main pgy_probe_original_main\n" + source + suffix, encoding="utf-8")
PY

for mode in probe identity; do
    if ! timeout "$BUILD_TIMEOUT" "$CC" -x c -std=gnu11 \
        "${PGY_SELFHOST_EMITTED_C_COMPILE_FLAGS[@]}" -Isrc -Isrc/runtime -pthread \
        "$WORK_DIR/$mode.c" -lm -o "$WORK_DIR/$mode.exe" \
        > "$WORK_DIR/$mode.compile.out" 2> "$WORK_DIR/$mode.compile.err"; then
        cat "$WORK_DIR/$mode.compile.err" >&2
        fail "$mode compilation failed"
    fi
    if ! timeout "$STEP_TIMEOUT" "$WORK_DIR/$mode.exe" \
        > "$WORK_DIR/$mode.run.out" 2> "$WORK_DIR/$mode.run.err"; then
        cat "$WORK_DIR/$mode.run.out" "$WORK_DIR/$mode.run.err" >&2
        fail "$mode execution failed"
    fi
    [[ "$(tr -d '\r\n' < "$WORK_DIR/$mode.run.out")" == routine-append-copy-ready ]] ||
        fail "$mode did not confirm the copy"
done
sha256sum "$WORK_DIR/probe.c" "$WORK_DIR/probe.exe" "$WORK_DIR/identity.c" \
    "$WORK_DIR/identity.exe" > "$WORK_DIR/artifacts.sha256"
echo "[$LABEL] appended rows have their own storage: PASS"
