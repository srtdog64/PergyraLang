#!/usr/bin/env bash
# Only the general MIR driver from the seed fixed point reaches installation.
# The native launcher owns the machine manifest and harness infrastructure.

set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
source "$ROOT_DIR/tests/self_hosted/parity/emitted_c_runtime_header_owner.sh"
source "$ROOT_DIR/tests/self_hosted/parity/driver/self_host_driver_fixed_point_receipt_owner.sh"
source "$ROOT_DIR/tests/self_hosted/parity/driver/self_host_driver_source_artifact_receipt_owner.sh"
pgy_prepend_windows_runtime_paths
export PATH

case "$(uname -s 2>/dev/null || echo unknown)" in
    MINGW*|MSYS*|CYGWIN*)
        # Preserve repo-relative Pergyra paths for SelfHostPath. MSYS argv
        # conversion would rewrite them before the program resolves imports.
        PGY_ARG_CONV_EXCL="*"
        ;;
    *) PGY_ARG_CONV_EXCL="" ;;
esac

CC="${PGY_SELFHOST_CC:-gcc}"
NATIVE_PGY="${PGY_BIN:-$ROOT_DIR/bin/pgy}"
CODEGEN_BUILD="${PGY_SELFHOST_CODEGEN_BUILD_DIR:-$ROOT_DIR/.tmp/self_hosted/codegen/bootstrap}"
BUILD_DIR="${PGY_SELFHOST_COMPILER_BUILD_DIR:-$ROOT_DIR/.tmp/self_hosted/compiler/bootstrap}"
CODEGEN_BIN="${PGY_SELFHOST_CODEGEN_SEED:-$CODEGEN_BUILD/gen2.exe}"
DRIVER_SOURCE="src/self_hosted/compiler/driver/driver_bootstrap_main.pgy"
OUTPUT="${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}"
C_FILE="$BUILD_DIR/driver.c"
C_NEXT="$BUILD_DIR/driver.c.next"
PREBUILD_STAMP="$BUILD_DIR/driver.source-graph.build.key"
PREBUILD_KEY_INPUT="$BUILD_DIR/driver.source-graph.build.key.input"
SOURCE_GRAPH_KEY_INPUT="$BUILD_DIR/driver.source-graph.input"
OUTPUT_RECEIPT="$BUILD_DIR/driver.output.receipt"
CC_FINGERPRINT_KEY_INPUT="$BUILD_DIR/driver.cc-fingerprint.input"
RUNTIME_HEADER_KEY_INPUT="$BUILD_DIR/driver.runtime-headers.build.key.input"
SMOKE_OUT="$BUILD_DIR/driver.smoke.c"
MANIFEST_SOURCE="$BUILD_DIR/machine-layer-manifest.json"
MANIFEST_SMOKE="$BUILD_DIR/machine-layer-manifest.smoke.json"
SOURCE_ARTIFACT_RECEIPT_OUT="$BUILD_DIR/driver.source-artifact.receipt"

# Cross-host adoption compiles the same general C. Re-emission checks its
# bytes on the second host without replacing that host's installed driver.
SOURCE_ARTIFACT_MODE="${PGY_SELFHOST_DRIVER_SOURCE_ARTIFACT_MODE:-}"
SOURCE_ARTIFACT_C="${PGY_SELFHOST_DRIVER_SOURCE_ARTIFACT_C:-}"
SOURCE_ARTIFACT_RECEIPT="${PGY_SELFHOST_DRIVER_SOURCE_ARTIFACT_RECEIPT:-}"

# The stamp owns one installed driver artifact, not just its input graph. A
# cache directory may be reused with a different output path during isolated
# bootstrap checks, so bind the output identity before accepting a prior stamp.
OUTPUT_KEY="$OUTPUT"
case "$OUTPUT_KEY" in
    "$ROOT_DIR"/*) OUTPUT_KEY="${OUTPUT_KEY#"$ROOT_DIR"/}" ;;
esac

NATIVE_PGY="$(pgy_select_optional_exe_binary "$NATIVE_PGY")"
# An adopted artifact has no codegen seed on this host; the native launcher
# then tells whether this host takes Windows executable names.
OUTPUT_PLATFORM_WITNESS="$CODEGEN_BIN"
[[ "$SOURCE_ARTIFACT_MODE" != adopt ]] || OUTPUT_PLATFORM_WITNESS="$NATIVE_PGY"
case "$OUTPUT" in
    *.exe) ;;
    *)
        if pgy_binary_expects_windows_paths "$OUTPUT_PLATFORM_WITNESS"; then
            OUTPUT="${OUTPUT}.exe"
        fi
        ;;
esac
case "$OUTPUT" in
    *.exe) MANIFEST_OUTPUT="${OUTPUT%.exe}.machine-layer-manifest.json" ;;
    *) MANIFEST_OUTPUT="${OUTPUT}.machine-layer-manifest.json" ;;
esac

fail() {
    echo "[self-host-compiler-build] $*" >&2
    exit 1
}

hash_file() { pgy_selfhost_driver_receipt_hash_file "$1"; }

mkdir -p "$BUILD_DIR" "$(dirname "$OUTPUT")"
[[ -f "$ROOT_DIR/$DRIVER_SOURCE" ]] || fail "missing driver source"
pgy_selfhost_driver_source_artifact_admit "$ROOT_DIR" "$DRIVER_SOURCE" "$SOURCE_ARTIFACT_MODE" \
    "$SOURCE_ARTIFACT_C" "$SOURCE_ARTIFACT_RECEIPT" || fail "the DRV-2 source artifact was not admitted"
if [[ "$SOURCE_ARTIFACT_MODE" != adopt ]]; then
    [[ -f "$CODEGEN_BIN" ]] || fail "missing Pergyra codegen seed: $CODEGEN_BIN"
    pgy_require_runnable_binary_here "self-host-compiler-build" "$CODEGEN_BIN" || exit 1
fi
[[ -f "$NATIVE_PGY" ]] || fail "missing native machine manifest owner: $NATIVE_PGY"
pgy_require_runnable_binary_here "self-host-compiler-build" "$NATIVE_PGY" || exit 1
command -v "$CC" >/dev/null 2>&1 || fail "missing C compiler: $CC"
pgy_selfhost_select_emitted_c_compile_profile ||
    fail self-host-emitted-c-profile-invalid

# The native serializer remains the sole physical-declaration producer. The
# installed Pergyra driver only validates and replays this immutable companion.
rm -f "$MANIFEST_SOURCE"
if ! (cd "$ROOT_DIR" && "$NATIVE_PGY" --native-pipeline \
    --machine-manifest-json >"$MANIFEST_SOURCE"); then
    fail "native machine manifest owner failed"
fi
grep -Fq '"schema":"pgy.machine-layer.declaration.v1"' "$MANIFEST_SOURCE" ||
    fail "native machine manifest owner emitted an invalid artifact"

runtime_header_fingerprint="$(pgy_selfhost_driver_runtime_header_fingerprint "$ROOT_DIR" "$RUNTIME_HEADER_KEY_INPUT")" || fail "runtime-header fingerprint failed"
cc_fingerprint="$(pgy_selfhost_driver_c_compiler_fingerprint "$CC" "$CC_FINGERPRINT_KEY_INPUT")" || fail "C compiler fingerprint failed"
# The prebuild key names the codegen seed, so only an ordinary build keys or
# reuses a prior installed driver with it.
prebuild_key=""
if [[ -z "$SOURCE_ARTIFACT_MODE" ]]; then
    prebuild_key="$(pgy_selfhost_driver_installer_prebuild_key "$ROOT_DIR" "$CODEGEN_BIN" "$MANIFEST_SOURCE" "$runtime_header_fingerprint" "$OUTPUT_KEY" "${PGY_SELFHOST_CC_PROFILE:-release}" "${PGY_SELFHOST_EMITTED_C_COMPILE_FLAGS[*]}" "$cc_fingerprint" "${BASH_SOURCE[0]}" "$PREBUILD_KEY_INPUT" "$SOURCE_GRAPH_KEY_INPUT")" || fail "source-graph build key failed"
fi

FIXED_POINT_C="${PGY_SELFHOST_FIXED_POINT_DRIVER_C:-}"
FIXED_POINT_GEN3_C="${PGY_SELFHOST_FIXED_POINT_DRIVER_GEN3_C:-}"
FIXED_POINT_BIN="${PGY_SELFHOST_FIXED_POINT_DRIVER_BIN:-}"
FIXED_POINT_RECEIPT="${PGY_SELFHOST_FIXED_POINT_DRIVER_RECEIPT:-}"
candidate_output=""
external="${FIXED_POINT_C}${FIXED_POINT_GEN3_C}${FIXED_POINT_BIN}${FIXED_POINT_RECEIPT}"
if [[ "$SOURCE_ARTIFACT_MODE" == adopt ]]; then
    cp "$SOURCE_ARTIFACT_C" "$C_NEXT" || fail "could not stage the DRV-2 source artifact"
elif [[ -z "$external$SOURCE_ARTIFACT_MODE" && -x "$OUTPUT" && -f "$PREBUILD_STAMP" ]] \
    && grep -Fxq "$prebuild_key" "$PREBUILD_STAMP" \
    && pgy_selfhost_driver_validate_installed_artifact_receipt "$OUTPUT" "$OUTPUT_RECEIPT" \
    && pgy_binary_is_runnable_here "$OUTPUT"; then
    cp "$MANIFEST_SOURCE" "${MANIFEST_OUTPUT}.tmp"
    mv -f "${MANIFEST_OUTPUT}.tmp" "$MANIFEST_OUTPUT"
    echo "[self-host-compiler-build] reusing source-graph fingerprinted driver before emission"
    exit 0
else
    if [[ -z "$external" ]]; then
        fixed_dir="${PGY_SELFHOST_DRIVER_BUILD_DIR:-$BUILD_DIR/fixed-point}"
        if [[ -z "${PGY_SELFHOST_FIXED_POINT_PROFILE_RECEIPT:-}" && -z "${PGY_SELFHOST_DRIVER_BUILD_DIR:-}" ]]; then
            profile_dir="$(mktemp -d "$BUILD_DIR/profile.XXXXXXXX")"
            export PGY_SELFHOST_FIXED_POINT_PROFILE_RECEIPT="$profile_dir/driver.receipt"
        fi
        PGY_BIN="$NATIVE_PGY" PGY_SELFHOST_CODEGEN_SEED="$CODEGEN_BIN" \
            PGY_SELFHOST_DRIVER_BUILD_DIR="$fixed_dir" PGY_SELFHOST_DRIVER_BOOTSTRAP_PART=seed \
            PGY_SELFHOST_DRIVER_FULL_FIXPOINT=1 \
            bash "$ROOT_DIR/tests/self_hosted/parity/driver/driver_bootstrap.sh" ||
            fail "driver seed fixed point failed"
        FIXED_POINT_C="$fixed_dir/driver_gen2.c"
        FIXED_POINT_GEN3_C="$fixed_dir/driver_gen3.c"
        FIXED_POINT_BIN="$fixed_dir/driver_gen2.exe"
        FIXED_POINT_RECEIPT="$fixed_dir/driver_gen2.fixed-point.receipt"
    fi
    pgy_selfhost_driver_validate_fixed_point_receipt "$ROOT_DIR" "$CODEGEN_BIN" "$FIXED_POINT_C" "$FIXED_POINT_GEN3_C" "$FIXED_POINT_BIN" "$FIXED_POINT_RECEIPT" || fail "fixed-point driver receipt rejected"
    pgy_require_runnable_binary_here "self-host-compiler-build" "$FIXED_POINT_BIN" || fail "fixed-point driver is not runnable here"
    cp "$FIXED_POINT_C" "$C_NEXT"
    candidate_output="$FIXED_POINT_BIN"
    echo "[self-host-compiler-build] adopting receipt-bound fixed-point driver"
fi

if [[ "$SOURCE_ARTIFACT_MODE" == reemit ]]; then
    pgy_selfhost_driver_source_artifact_require_reemission "$C_NEXT" "$SOURCE_ARTIFACT_C" \
        "$BUILD_DIR/driver.reemit.c" || fail "the DRV-2 source artifact is not this host's emission"
    rm -f "$C_NEXT"
    exit 0
fi

mv -f "$C_NEXT" "$C_FILE"

tmp_output="${OUTPUT}.tmp"
rm -f "$tmp_output"
if [[ -n "$candidate_output" ]]; then
    cp "$candidate_output" "$tmp_output"
else
    compile_command=("$CC" -x c -std=c11)
    compile_command+=(${PGY_SELFHOST_EMITTED_C_COMPILE_FLAGS[@]})
    pgy_selfhost_emitted_c_uses_runtime_headers "$C_FILE" && compile_command+=("-I$ROOT_DIR/src" "-I$ROOT_DIR/src/runtime" -pthread)
    compile_command+=("$C_FILE" -o "$tmp_output")
    if ! "${compile_command[@]}" >"$BUILD_DIR/driver.compile.log" 2>&1; then
        tail -n 40 "$BUILD_DIR/driver.compile.log" >&2 || true
        fail "emitted DRV-2 C failed to compile"
    fi
fi

smoke_rel="${SMOKE_OUT#"$ROOT_DIR"/}"
rm -f "$SMOKE_OUT"
if ! (cd "$ROOT_DIR" && MSYS2_ARG_CONV_EXCL="$PGY_ARG_CONV_EXCL" "$tmp_output" \
    --emit-c-artifact-verified \
    src/self_hosted/semantic/fixture/valid_call_int.pgy "$smoke_rel"); then
    rm -f "$tmp_output"
    fail "Pergyra-built DRV-2 failed its bounded source smoke"
fi
if [[ ! -s "$SMOKE_OUT" ]]; then
    rm -f "$tmp_output"
    fail "Pergyra-built DRV-2 emitted no smoke artifact"
fi
rm -f "$MANIFEST_SMOKE"
manifest_rel="${MANIFEST_SOURCE#"$ROOT_DIR"/}"
if ! (cd "$ROOT_DIR" && MSYS2_ARG_CONV_EXCL="$PGY_ARG_CONV_EXCL" \
    "$tmp_output" --emit-machine-manifest-verified "$manifest_rel" \
    >"$MANIFEST_SMOKE"); then
    rm -f "$tmp_output"
    fail "Pergyra-built DRV-2 rejected the installed machine manifest"
fi
# Hash equality instead of cmp: the CI-provisioned MSYS2 ships without
# diffutils, and a `cmp: command not found` (exit 127) read as "artifact
# changed" — a missing tool must not impersonate a manifest verdict.
if [[ "$(hash_file "$MANIFEST_SOURCE")" != "$(hash_file "$MANIFEST_SMOKE")" ]]; then
    rm -f "$tmp_output"
    fail "Pergyra-built DRV-2 changed the native machine manifest artifact"
fi
cp "$MANIFEST_SOURCE" "${MANIFEST_OUTPUT}.tmp"
mv -f "${MANIFEST_OUTPUT}.tmp" "$MANIFEST_OUTPUT"
mv -f "$tmp_output" "$OUTPUT"
if [[ -n "$external$SOURCE_ARTIFACT_MODE" ]]; then
    rm -f "$PREBUILD_STAMP" "$OUTPUT_RECEIPT"
else
    printf '%s\n' "$prebuild_key" >"$PREBUILD_STAMP"
    pgy_selfhost_driver_write_installed_artifact_receipt "$OUTPUT" "$OUTPUT_RECEIPT"
fi
# The installed driver's C and its receipt can cross to another platform's job.
pgy_selfhost_driver_write_source_artifact_receipt "$ROOT_DIR" "$DRIVER_SOURCE" \
    "$C_FILE" "$SOURCE_ARTIFACT_RECEIPT_OUT" ||
    fail "DRV-2 source artifact receipt failed"
echo "[self-host-compiler-build] Pergyra-built DRV-2 installed: $OUTPUT"
