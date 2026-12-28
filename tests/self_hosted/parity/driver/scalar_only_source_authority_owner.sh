#!/usr/bin/env bash
# Mandatory source-only scalar authority regression. This diagnostic executes
# compiler inspection, not the target fixtures.
set -euo pipefail
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd -P)"
cd "$ROOT_DIR"
source tests/pgy_binary_path_helpers.sh
pgy_prepend_windows_runtime_paths
SEED="$(pgy_select_optional_exe_binary "${PGY_CODEGEN_BIN:-$ROOT_DIR/.tmp/self_hosted/codegen/bootstrap/gen2.exe}")"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
NATIVE="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
MANIFEST="${DRIVER%.*}.machine-layer-manifest.json"
if [[ "$DRIVER" != *.exe ]]; then MANIFEST="$DRIVER.machine-layer-manifest.json"; fi
CC="${PGY_SELFHOST_CC:-gcc}"
mkdir -p .tmp/self_hosted
WORK="$(mktemp -d .tmp/self_hosted/scalar-source-authority.XXXXXX)"
PROBE=tests/self_hosted/fixtures/scalar_only_source_authority_private_probe.pgy
fail() { echo "[scalar-source-authority] $*; evidence=$WORK" >&2; exit 1; }
[[ -x "$SEED" && -x "$DRIVER" && -x "$NATIVE" && -s "$MANIFEST" ]] || fail "missing exact compiler pair or manifest"
case "$MANIFEST" in
    "$ROOT_DIR"/*) MANIFEST_REL="${MANIFEST#"$ROOT_DIR"/}" ;;
    /*) fail "machine manifest must be within the source tree" ;;
    *) MANIFEST_REL="$MANIFEST" ;;
esac
sha256sum "$PROBE" tests/self_hosted/fixtures/o4_current_source_comparison_test_owner.pgy "$SEED" "$DRIVER" "$NATIVE" "$MANIFEST" > "$WORK/inputs.sha256"
"$SEED" --source "$PROBE" >"$WORK/probe.raw.c" 2>"$WORK/probe.emit.stderr" || fail "seed probe emission failed"
tr -d '\r' <"$WORK/probe.raw.c" >"$WORK/probe.c"
[[ -s "$WORK/probe.c" ]] || fail "empty probe C"
! grep -q '^CODEGEN ERROR' "$WORK/probe.c" || fail "seed refused probe"
"$CC" -std=c11 -O0 -fwrapv -fno-strict-aliasing -D_POSIX_C_SOURCE=200809L -D_XOPEN_SOURCE=700 -D_DEFAULT_SOURCE -DPGY_RUNTIME_MAX_FILE_BYTES=2147483647u -Isrc -Isrc/runtime -pthread -no-pie "$WORK/probe.c" -lm -o "$WORK/probe.exe" >"$WORK/probe.build.stdout" 2>"$WORK/probe.build.stderr" || fail "probe build failed"
sha256sum "$WORK/probe.c" "$WORK/probe.exe" >> "$WORK/inputs.sha256"
# The probe calls genuine source verification; its raw input is only admitted JSON.
# The probe checks the exact fresh MIR bytes, rejects raw/foreign/copied mutated
# authority, and does not execute the fixture.
CIRCUIT=tests/cases/backend_compare/algo_circuit_breaker_retry/main.pgy
TOKEN=tests/cases/backend_compare/algo_token_bucket_limiter/main.pgy
run_case() {
    local label="$1" source="$2" other="$3" claim="$4" count="$5"
    local mir="$WORK/$label.mir.json"
    "$DRIVER" --emit-mir-json-verified "$source" -o "$mir" >"$WORK/$label.emit.stdout" 2>"$WORK/$label.emit.stderr" || fail "$label source MIR refused"
    [[ -s "$mir" && ! -s "$WORK/$label.emit.stderr" ]] || fail "$label source MIR missing or diagnostics"
    printf '%s\n' "$source" "$other" "$MANIFEST_REL" "$mir" "$claim" "$count" >"$WORK/$label.args"
    sha256sum "$source" "$other" "$mir" >>"$WORK/inputs.sha256"
    "$WORK/probe.exe" "$source" "$other" "$MANIFEST_REL" "$mir" "$claim" "$count" >"$WORK/$label.stdout" 2>"$WORK/$label.stderr" || fail "$label authority diagnostic refused"
    local expected=false
    if [[ "$claim" == 1 ]]; then expected=true; fi
    printf 'SCALAR_SOURCE_RAW_PAIR_OK\n%s\n%s\n' "$expected" "$count" >"$WORK/$label.expected"
    if [[ "$count" -gt 0 ]]; then printf 'O4_CURRENT_PRODUCTION_GLOBAL_ORIGINS_OK\n' >>"$WORK/$label.expected"; fi
    [[ ! -s "$WORK/$label.stderr" ]] && cmp -s "$WORK/$label.expected" "$WORK/$label.stdout" || fail "$label authority witness mismatch"
    printf '%s PASS claim=%s o4=%s\n' "$label" "$claim" "$count" >>"$WORK/receipt.txt"
}
F=tests/self_hosted/parity/fixture/scalar_only_source_authority
O4=tests/self_hosted/parity/fixture/o4_returned_formal_origin
run_case circuit "$CIRCUIT" "$TOKEN" 1 0
run_case token "$TOKEN" "$CIRCUIT" 1 0
run_case float "$F/float_log_only.pgy" "$CIRCUIT" 0 0
run_case array "$F/array_param_no_birth.pgy" "$CIRCUIT" 0 0
run_case string "$F/string_param_no_birth.pgy" "$CIRCUIT" 0 0
run_case generic tests/cases/backend_compare/generic_call/main.pgy "$CIRCUIT" 0 0
run_case nominal tests/cases/backend_compare/struct_field_access/main.pgy "$CIRCUIT" 0 0
run_case o4-direct "$O4/direct_default_and_own.pgy" "$CIRCUIT" 0 2
run_case o4-outside "$O4/outside_scope_copy_and_two_formals.pgy" "$CIRCUIT" 0 0
[[ "$(wc -l <"$WORK/receipt.txt")" == 9 ]] || fail "incomplete receipt"
echo "[scalar-source-authority] 9/9 exact; evidence=$WORK"
