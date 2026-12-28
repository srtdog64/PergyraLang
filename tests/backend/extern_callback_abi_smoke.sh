#!/usr/bin/env bash
# Native C / LLVM external function-pointer ABI. An independent C TU calls
# the source callback with a Long not representable in 32 bits.
set -euo pipefail
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
pgy_prepend_windows_runtime_paths
PGY="$1"
OUT="$2"
CC="${PGY_CC:-gcc}"
fail() { echo "[extern-callback-abi] $*" >&2; exit 1; }
pgy_require_runnable_binary_here "extern-callback-abi" "$PGY" || exit 1
mkdir "$OUT"

# Select the existing LLVM toolchain; missing or failing tool is a failure.
LLC="${PGY_LLC:-}"
if [[ -z "$LLC" ]]; then
    for config in llvm-config llvm-config-20 llvm-config-19 llvm-config-18 llvm-config-17 llvm-config-16 llvm-config-15; do
        if command -v "$config" >/dev/null 2>&1; then
            bindir="$("$config" --bindir)"
            if command -v cygpath >/dev/null 2>&1; then
                bindir="$(cygpath -u "$bindir")"
            fi
            if [[ -x "$bindir/llc" ]]; then LLC="$bindir/llc"
            elif [[ -x "$bindir/llc.exe" ]]; then LLC="$bindir/llc.exe"
            fi
            break
        fi
    done
fi
if [[ -z "$LLC" ]]; then LLC="$(command -v llc || true)"; fi
[[ -n "$LLC" ]] || fail "LLVM llc is required"

cat > "$OUT/width.pgy" <<'PGY'
extern "C" {
    func record_trial(body: func(Long) -> Int) -> Int;
}
func Record(key: Long) -> Int {
    if key == 4294967297L { return 17; }
    return -1;
}
func Main() -> Void { Log(record_trial(Record)); }
PGY
cat > "$OUT/stub.c" <<'C'
#include <stdint.h>

int32_t record_trial(int32_t (*body)(int64_t)) {
    return body(INT64_C(4294967297));
}
C
cat > "$OUT/bad_signature.pgy" <<'PGY'
extern "C" {
    func record_trial(body: func(Long) -> Int) -> Int;
}
func Narrow(key: Int) -> Int { return key; }
func Main() -> Void { Log(record_trial(Narrow)); }
PGY
cat > "$OUT/ref_parameter.pgy" <<'PGY'
extern "C" {
    func record_trial(ref body: func(Long) -> Int) -> Int;
}
func Main() -> Void { Log(1); }
PGY
cat > "$OUT/function_return.pgy" <<'PGY'
extern "C" {
    func make_callback() -> func(Long) -> Int;
}
func Main() -> Void { Log(1); }
PGY

pgy_emit() {
    local source="$1" flag="$2" artifact="$3"
    "$PGY" --native-pipeline "$(pgy_path_for_compiler "$PGY" "$source")" \
        "$flag" -o "$(pgy_path_for_compiler "$PGY" "$artifact")"
}
expect_refusal() {
    local name="$1" flag="$2" suffix="$3" rc
    local artifact="$OUT/$name.$suffix"
    if pgy_emit "$OUT/$name.pgy" "$flag" "$artifact" >"$OUT/$name.$suffix.log" 2>&1; then
        fail "$name ($flag) unexpectedly emitted an artifact"
    else
        rc=$?
    fi
    if [[ "$rc" -ne 1 || -e "$artifact" || ! -s "$OUT/$name.$suffix.log" ]]; then
        cat "$OUT/$name.$suffix.log" >&2
        fail "$name ($flag) did not refuse normally and without output (rc=$rc)"
    fi
}

# Incompatible callback signature must remain a native semantic refusal.
# Nondefault callback and callback-return ABI remain outside this C fix.
expect_refusal bad_signature --emit-c c
expect_refusal bad_signature --emit-llvm ll
expect_refusal ref_parameter --emit-c c
expect_refusal function_return --emit-c c

for kind in c llvm; do
    if [[ "$kind" == c ]]; then suffix=c; else suffix=ll; fi
    pgy_emit "$OUT/width.pgy" "--emit-$kind" "$OUT/width.$suffix" \
        >"$OUT/$kind.emit.log" 2>&1 || {
            cat "$OUT/$kind.emit.log" >&2
            fail "$kind failed width fixture emission"
        }
    [[ -s "$OUT/width.$suffix" ]] || fail "$kind emitted no artifact"
done
grep -Fq 'int32_t record_trial(int32_t (*body)(int64_t));' "$OUT/width.c" ||
    fail "C callback prototype does not preserve the declared Int/Long ABI"
grep -Eq '^declare[[:space:]]+i32[[:space:]]+@record_trial\(ptr([[:space:]][^,)]*)?\)' "$OUT/width.ll" ||
    fail "LLVM callback prototype does not carry the external pointer ABI"

# Compile the stub separately; no generated-source edits or simulated calls.
cflags=(-std=c11 -O0 -fwrapv -fno-strict-aliasing -D_POSIX_C_SOURCE=200809L
        -D_XOPEN_SOURCE=700 -D_DEFAULT_SOURCE -I"$ROOT_DIR/src" -I"$ROOT_DIR/src/runtime")
libs=(-pthread -lm)
case "$(uname -s)" in
    MINGW*|MSYS*|CYGWIN*) libs+=(-lwinpthread -lbcrypt -ladvapi32 -liphlpapi) ;;
esac
"$CC" "${cflags[@]}" -c "$OUT/stub.c" -o "$OUT/stub.o"
"$CC" "${cflags[@]}" -Werror=incompatible-pointer-types \
    "$OUT/width.c" "$OUT/stub.o" "${libs[@]}" -o "$OUT/native-c.exe"
"$LLC" -filetype=obj -relocation-model=pic "$OUT/width.ll" -o "$OUT/width.o"
"$CC" "${cflags[@]}" -pthread -DPGY_LLVM_ENABLED \
    -c "$ROOT_DIR/src/runtime/pgy_runtime_lib.c" -o "$OUT/runtime.o"
"$CC" "$OUT/width.o" "$OUT/runtime.o" "$OUT/stub.o" "${libs[@]}" \
    -o "$OUT/native-llvm.exe"
printf '17\n' >"$OUT/expected"
for kind in c llvm; do
    "$OUT/native-$kind.exe" >"$OUT/$kind.stdout" 2>"$OUT/$kind.stderr" ||
        fail "$kind linked executable failed"
    tr -d '\r' <"$OUT/$kind.stdout" >"$OUT/$kind.normalized"
    if ! cmp -s "$OUT/expected" "$OUT/$kind.normalized" || [[ -s "$OUT/$kind.stderr" ]]; then
        cat "$OUT/$kind.stdout" "$OUT/$kind.stderr" >&2
        fail "$kind callback lost the 64-bit argument or produced unexpected output"
    fi
done
echo "[extern-callback-abi] native C and LLVM linked callback preserve 64-bit argument: PASS"
