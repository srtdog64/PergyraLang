#!/usr/bin/env bash
# Opaque Zone handles (object slots only, no identity cell) on the general
# direct-MIR route. An Intent forwards its participant to a child Intent,
# the child lends it read-only to an action, and the action forwards the
# read-only ref to a function. Direct C (ASan, qualifier errors on) and
# LLVM print native's output. Native refuses a read-only ref passed as an
# Intent participant; both backends refuse the MIR the self-host producer
# emits for it. Forged MIR that swaps the argument for another Zone, or
# gives the action a participant or mutable carriage, is refused as well.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
source "$ROOT_DIR/tests/self_hosted/parity/emitted_c_runtime_header_owner.sh"
source "$ROOT_DIR/tests/self_hosted/parity/linked_runtime_compile_profile_owner.sh"
pgy_selfhost_select_linked_runtime_compile_profile
pgy_prepend_windows_runtime_paths

LABEL="self-host-direct-mir-opaque-zone-call-carriage"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
CC="${PGY_SELFHOST_CC:-gcc}"
CLANG="${PGY_SELFHOST_CLANG:-clang}"
PYTHON_BIN="${PYTHON_BIN:-$(command -v python3 || command -v python || true)}"
WORK_REL=".tmp/self_hosted/direct_mir_opaque_zone_call_carriage"
WORK_DIR="$ROOT_DIR/$WORK_REL"
SOURCE=tests/self_hosted/fixtures/direct_mir_opaque_zone_intent_carriage.pgy

fail() { echo "[$LABEL] $*" >&2; exit 1; }
pgy_require_runnable_binary_here "$LABEL" "$DRIVER" || exit 1
pgy_require_runnable_binary_here "$LABEL" "$PGY" || exit 1
command -v "$CC" >/dev/null 2>&1 || fail "missing C compiler: $CC"
command -v "$CLANG" >/dev/null 2>&1 || fail "missing LLVM compiler: $CLANG"
[[ -n "$PYTHON_BIN" ]] || fail "python is required"

mkdir -p "$WORK_DIR"
rm -rf "${WORK_DIR:?}"/*
runtime_object="$WORK_DIR/pgy-runtime-lib.o"
"$CLANG" "${PGY_SELFHOST_RUNTIME_C_COMPILE_FLAGS[@]}" \
    -I"$ROOT_DIR/src" -I"$ROOT_DIR/src/runtime" \
    -c "$ROOT_DIR/src/runtime/pgy_runtime_lib.c" -o "$runtime_object" \
    >"$WORK_DIR/runtime.out" 2>"$WORK_DIR/runtime.err" || {
        cat "$WORK_DIR/runtime.err" >&2; fail "LLVM runtime object did not compile"; }

project() {
    local name="$1" backend="$2" mir_rel="$3" output_rel="$4"
    (cd "$ROOT_DIR" && "$DRIVER" "--mir-json-backend=$backend" "$mir_rel" -o "$output_rel") \
        >"$WORK_DIR/$name.$backend.out" 2>"$WORK_DIR/$name.$backend.err"
}

(cd "$ROOT_DIR" && "$DRIVER" --emit-mir-json-verified "$SOURCE" -o "$WORK_REL/carriage.mir.json") \
    >"$WORK_DIR/carriage.producer.out" 2>"$WORK_DIR/carriage.producer.err" || {
        cat "$WORK_DIR/carriage.producer.err" >&2; fail "MIR production failed"; }
(cd "$ROOT_DIR" && "$PGY" "$SOURCE" --native-pipeline --backend=c -o "$WORK_REL/native.exe") \
    >"$WORK_DIR/native.out" 2>&1 || { cat "$WORK_DIR/native.out" >&2; fail "native compile failed"; }
"$WORK_DIR/native.exe" | tr -d '\r' >"$WORK_DIR/expected"
[[ -s "$WORK_DIR/expected" ]] || fail "native printed nothing"

for backend in c llvm; do
    project carriage "$backend" "$WORK_REL/carriage.mir.json" "$WORK_REL/carriage.$backend" || {
        cat "$WORK_DIR/carriage.$backend.out" "$WORK_DIR/carriage.$backend.err" >&2
        fail "$backend projection refused the opaque Zone calls"; }
    bin="$WORK_DIR/carriage-$backend.exe"
    if [[ "$backend" == c ]]; then
        # A participant handle passed to a read-only parameter gains `const`;
        # dropping a qualifier or mixing handle types would be a C error here.
        command=("$CC" -x c -std=c11 -Werror=discarded-qualifiers
            -Werror=incompatible-pointer-types -fsanitize=address,undefined
            -fno-omit-frame-pointer "$ROOT_DIR/$WORK_REL/carriage.c")
        if pgy_selfhost_emitted_c_uses_runtime_headers "$ROOT_DIR/$WORK_REL/carriage.c"; then
            command+=("-I$ROOT_DIR/src" "-I$ROOT_DIR/src/runtime" -pthread)
        fi
        "${command[@]}" -lm -o "$bin" 2>"$WORK_DIR/carriage.c.compile.err" ||
            { cat "$WORK_DIR/carriage.c.compile.err" >&2; fail "C artifact did not compile"; }
    else
        "$CLANG" -x ir "$ROOT_DIR/$WORK_REL/carriage.llvm" -x none "$runtime_object" -pthread -lm \
            -o "$bin" 2>"$WORK_DIR/carriage.llvm.compile.err" ||
            { cat "$WORK_DIR/carriage.llvm.compile.err" >&2; fail "LLVM artifact did not compile"; }
    fi
    ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 "$bin" 2>"$WORK_DIR/carriage.$backend.run.err" |
        tr -d '\r' >"$WORK_DIR/carriage.$backend.run" ||
        { cat "$WORK_DIR/carriage.$backend.run.err" >&2; fail "$backend run failed"; }
    cmp -s "$WORK_DIR/expected" "$WORK_DIR/carriage.$backend.run" || {
        diff "$WORK_DIR/expected" "$WORK_DIR/carriage.$backend.run" >&2 || true
        fail "$backend output differs from native"; }
done

# A read-only ref passed as an Intent participant would let the Intent use
# it as writable. Native refuses the program. The self-host producer still
# emits its MIR; neither general backend may publish an artifact for it.
readonly_source="$WORK_REL/readonly-into-participant.pgy"
sed 's/^func Main() -> Void {/func RunPipeline(ref bindings: BindingZone, ref layouts: LayoutZone, emit_zone: EmitZone, emitter: Emitter) -> Bool {\n    return Pipeline(bindings, layouts, emit_zone, emitter);\n}\n\nfunc Main() -> Void {/' \
    "$ROOT_DIR/$SOURCE" >"$ROOT_DIR/$readonly_source"
grep -q '^func RunPipeline' "$ROOT_DIR/$readonly_source" || fail "read-only variant was not formed"
if (cd "$ROOT_DIR" && "$PGY" "$readonly_source" --native-pipeline --backend=c -o "$WORK_REL/readonly.exe") \
    >"$WORK_DIR/readonly.native.out" 2>&1; then
    fail "native admitted a read-only Zone ref as an Intent participant"
fi
(cd "$ROOT_DIR" && "$DRIVER" --emit-mir-json-verified "$readonly_source" -o "$WORK_REL/readonly-into-participant.mir.json") \
    >"$WORK_DIR/readonly.producer.out" 2>"$WORK_DIR/readonly.producer.err" || {
        cat "$WORK_DIR/readonly.producer.err" >&2; fail "read-only variant MIR production changed"; }

"$PYTHON_BIN" "$ROOT_DIR/tests/self_hosted/parity/direct_mir/direct_mir_opaque_zone_call_carriage_mutations.py" \
    "$WORK_DIR/carriage.mir.json" "$WORK_DIR" || fail "MIR mutations could not be formed"
for mutation in readonly-into-participant unrelated-zone participant-action mutable-action; do
    for backend in c llvm; do
        if project "$mutation" "$backend" "$WORK_REL/$mutation.mir.json" "$WORK_REL/$mutation.$backend"; then
            fail "$backend admitted the $mutation mutation"
        fi
        [[ ! -e "$ROOT_DIR/$WORK_REL/$mutation.$backend" ]] || fail "$backend published the $mutation mutation"
        grep -aq 'CODEGEN ERROR' "$WORK_DIR/$mutation.$backend.out" "$WORK_DIR/$mutation.$backend.err" || {
            cat "$WORK_DIR/$mutation.$backend.out" "$WORK_DIR/$mutation.$backend.err" >&2
            fail "$backend did not report the $mutation refusal"; }
    done
done

echo "[$LABEL] PASS: participant forwarding, read-only lending and read-only forwarding equal native on C (ASan) and LLVM; read-only into participant and three forged carriages refused on both"
