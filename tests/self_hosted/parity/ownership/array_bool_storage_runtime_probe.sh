#!/usr/bin/env bash
# The Array<Bool> runtime text the self-host codegen emits, and its rewrite of
# a drop: each backing is freed once and the Array is left empty.
set -euo pipefail
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
source "$ROOT_DIR/tests/self_hosted/parity/emitted_c_runtime_header_owner.sh"
pgy_prepend_windows_runtime_paths
LABEL="array-bool-storage-runtime-probe"
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
CC="${PGY_SELFHOST_CC:-gcc}"
RUNTIME_FIXTURE="tests/self_hosted/fixtures/array_bool_storage_runtime_probe.pgy"
RUNTIME_OWNER="src/self_hosted/codegen/runtime_abi/collection_runtime_owner.pgy"
REWRITE_OWNER="src/self_hosted/codegen/emission/expr_semantic_call_emit_owner.pgy"
RELEASE_REWRITE_OWNER="src/self_hosted/codegen/emission/expr_array_storage_release_emit_owner.pgy"
BUILD_TIMEOUT="${PGY_SELFHOST_PROBE_BUILD_TIMEOUT:-300}s"
STEP_TIMEOUT="${PGY_SELFHOST_PROBE_TIMEOUT:-45}s"
fail() { echo "[$LABEL] $*; evidence: ${WORK_DIR:-not-created}" >&2; exit 1; }
pgy_require_runnable_binary_here "$LABEL" "$PGY" || exit 1
for tool in "$CC" timeout mktemp sha256sum python; do
    command -v "$tool" >/dev/null 2>&1 || fail "missing tool: $tool"
done
mkdir -p "$ROOT_DIR/.tmp/self_hosted"
WORK_DIR="$(mktemp -d "$ROOT_DIR/.tmp/self_hosted/array_bool_storage_runtime.XXXXXX")"
WORK_REL="${WORK_DIR#"$ROOT_DIR"/}"
echo "[$LABEL] evidence: $WORK_DIR"
cd "$ROOT_DIR"
sha256sum "$RUNTIME_FIXTURE" "$RUNTIME_OWNER" \
    "$REWRITE_OWNER" "$RELEASE_REWRITE_OWNER" "$PGY" > "$WORK_DIR/source-before.sha256"
export PGY_SELFHOST_CC_PROFILE=test
pgy_selfhost_select_emitted_c_compile_profile

compile_c() {
    local name="$1" source="$2"
    if ! timeout "$BUILD_TIMEOUT" "$CC" -x c -std=gnu11 \
        "${PGY_SELFHOST_EMITTED_C_COMPILE_FLAGS[@]}" -Isrc -Isrc/runtime -pthread \
        "$source" -lm -o "$WORK_DIR/$name.exe" \
        > "$WORK_DIR/$name.compile.out" 2> "$WORK_DIR/$name.compile.err"; then
        cat "$WORK_DIR/$name.compile.err" >&2
        fail "$name compilation failed"
    fi
}
run_checked() {
    local name="$1"
    if ! timeout "$STEP_TIMEOUT" "$WORK_DIR/$name.exe" \
        > "$WORK_DIR/$name.run.out" 2> "$WORK_DIR/$name.run.err"; then
        cat "$WORK_DIR/$name.run.out" "$WORK_DIR/$name.run.err" >&2
        fail "$name execution failed"
    fi
}

if ! timeout "$BUILD_TIMEOUT" "$PGY" "$RUNTIME_FIXTURE" --native-pipeline --emit-c \
    -o "$WORK_REL/runtime.c" > "$WORK_DIR/runtime.emit.out" 2> "$WORK_DIR/runtime.emit.err"; then
    cat "$WORK_DIR/runtime.emit.out" "$WORK_DIR/runtime.emit.err" >&2
    fail "native emission failed"
fi
compile_c runtime "$WORK_DIR/runtime.c"
run_checked runtime

# Compile the exact runtime text emitted by the real Pergyra owner. Metadata
# also carries the actual semantic builtin rewrite, used for populated drops.
python - "$WORK_DIR/runtime.run.out" "$WORK_DIR/bool-runtime-watched.c" <<'PY'
import pathlib
import re
import sys
text = pathlib.Path(sys.argv[1]).read_text(encoding="utf-8")
def symbol(key):
    match = re.search(r"/\* bool-" + key + r"=([A-Za-z_][A-Za-z0-9_]*) \*/", text)
    if not match:
        raise SystemExit("missing emitted Bool runtime symbol: " + key)
    return match[1]
array_type, new, push, drop = (symbol(key) for key in ("type", "new", "push", "drop"))
rewrite = re.search(r"/\* bool-rewrite=(.*?) \*/", text)
if not rewrite or re.fullmatch(re.escape(drop) + r"\(&flags\)", rewrite[1]) is None:
    raise SystemExit("semantic retirement rewrite does not use concrete Bool storage")
prefix = r'''
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#define PGY_RUNTIME_PANIC_CLASS_OOM 1
#define PGY_RUNTIME_PANIC_REASON_ALLOCATION_FAILED 1
#define PGY_RUNTIME_PANIC_CLASS_OUT_OF_BOUNDS 2
#define PGY_RUNTIME_PANIC_REASON_ARRAY_INDEX_OUT_OF_BOUNDS 2
#define PGY_RUNTIME_PANIC(kind, reason) abort()
static void *probe_bool_backing;
static int probe_bool_frees, probe_nonnull_frees;
static void BoolProbeObserveFree(void *pointer);
#define free BoolProbeObserveFree
'''
suffix = r'''
#undef free
static void BoolProbeObserveFree(void *pointer) {
    if (pointer != NULL) {
        ++probe_nonnull_frees;
        if (pointer == probe_bool_backing) ++probe_bool_frees;
    }
    free(pointer);
}
'''
suffix += "\n_Static_assert(__builtin_types_compatible_p(__typeof__(((%s *)0)->data), bool *), \"emitted Bool layout must not become Int\");\n" % array_type
suffix += r'''
int main(void) {
    ARRAY flags = NEW();
    PUSH(&flags, true);
    PUSH(&flags, false);
    if (flags.len != 2 || !flags.data[0] || flags.data[1]) return 1;
    probe_bool_backing = flags.data;
    REWRITE;
    if (probe_bool_frees != 1 || flags.data != NULL || flags.len != 0 || flags.cap != 0) return 1;
    REWRITE;
    if (probe_bool_frees != 1) return 1;
    ARRAY empty = NEW();
    DROP(&empty);
    DROP(NULL);
    if (empty.data != NULL || empty.len != 0 || empty.cap != 0 || probe_nonnull_frees != 1) return 1;
    flags.data = malloc(4 * sizeof(bool)); flags.len = 0; flags.cap = 4;
    if (flags.data == NULL) return 1;
    probe_bool_backing = flags.data; probe_bool_frees = 0;
    REWRITE;
    if (probe_bool_frees != 1 || probe_nonnull_frees != 2 || flags.data != NULL || flags.len != 0 || flags.cap != 0) return 1;
    DROP(&flags);
    if (probe_bool_frees != 1 || probe_nonnull_frees != 2) return 1;
    fprintf(stderr, "bool-drop populated=once empty=no-free null=safe allocated-empty=once reset=complete rewrite=actual\n");
    puts("array-bool-storage-runtime-ready");
    return 0;
}
'''
for token, value in (("ARRAY", array_type), ("NEW", new), ("PUSH", push), ("DROP", drop), ("REWRITE", rewrite[1])):
    suffix = re.sub(r"\b" + token + r"\b", lambda match, replacement=value: replacement, suffix)
pathlib.Path(sys.argv[2]).write_text(prefix + text + suffix, encoding="utf-8")
PY
compile_c bool-runtime-watched "$WORK_DIR/bool-runtime-watched.c"
run_checked bool-runtime-watched
grep -Fq 'bool-drop populated=once empty=no-free null=safe allocated-empty=once reset=complete rewrite=actual' \
    "$WORK_DIR/bool-runtime-watched.run.err" || fail "emitted Bool drop observation was missing"
sha256sum "$RUNTIME_FIXTURE" "$RUNTIME_OWNER" \
    "$REWRITE_OWNER" "$RELEASE_REWRITE_OWNER" "$PGY" > "$WORK_DIR/source-after.sha256"
cmp -s "$WORK_DIR/source-before.sha256" "$WORK_DIR/source-after.sha256" ||
    fail "probe/owners/launcher changed during the gate"
sha256sum "$WORK_DIR/runtime.c" "$WORK_DIR/runtime.exe" \
    "$WORK_DIR/bool-runtime-watched.c" "$WORK_DIR/bool-runtime-watched.exe" \
    > "$WORK_DIR/artifacts.sha256"
echo "[$LABEL] emitted Bool runtime/rewrite: PASS"
