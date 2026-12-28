#!/usr/bin/env bash
# Direct tagged-enum payload reads carry their declaration-owned type through
# semantic statement facts into the installed public C emitter.

set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
pgy_prepend_windows_runtime_paths

LABEL="self-host-semantic-tagged-enum-payload-statement-type"
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
SELF_DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
WORK_REL=".tmp/self_hosted/semantic_tagged_enum_payload_statement_type"
WORK_DIR="$ROOT_DIR/$WORK_REL"
POSITIVE_REL="tests/cases/backend_compare/tagged_union/main.pgy"
ADJACENT_REL="src/self_hosted/mir_lower/fixture/enum_multi_payload.pgy"
NEGATIVE_REL="tests/self_hosted/parity/fixture/tagged_enum_payload_ordinal_rejected.pgy"
STATEMENT_OWNER="$ROOT_DIR/src/self_hosted/semantic/ast_statement_type_fact_owner.pgy"

fail() { echo "[$LABEL] $*" >&2; exit 1; }
pgy_require_runnable_binary_here "$LABEL" "$PGY" || exit 1
pgy_require_runnable_binary_here "$LABEL" "$SELF_DRIVER" || exit 1

PGY="$(cd "$(dirname "$PGY")" && pwd -P)/$(basename "$PGY")"
SELF_DRIVER="$(cd "$(dirname "$SELF_DRIVER")" && pwd -P)/$(basename "$SELF_DRIVER")"
installed_name="pgy-self-driver"
suffix=""
if [[ "$PGY" == *.exe ]]; then
    installed_name="pgy-self-driver.exe"
    suffix=".exe"
fi
[[ "$SELF_DRIVER" == "$(dirname "$PGY")/$installed_name" ]] ||
    fail "self-host driver is not installed beside the public launcher"

source_size_lines="$(python3 "$ROOT_DIR/scripts/source_size_count.py" "$STATEMENT_OWNER" | tr -d ' ')" || fail "source-size measurement failed"
[[ "$source_size_lines" -le 540 ]] ||
    fail "statement fact owner exceeds its component limit"

mkdir -p "$WORK_DIR"
rm -f "$WORK_DIR"/*
printf '10\n4\n5\n7\n' >"$WORK_DIR/expected.run"
printf '0\n75\n28\n120\n81\n' >"$WORK_DIR/adjacent.expected.run"

compile_run() {
    local mode="$1" source="$2" stem="$3" expected="$4"
    local output_rel="$WORK_REL/$stem$suffix"
    local args=("$source" --backend=c -o "$output_rel")
    [[ "$mode" == native ]] && args+=(--native-pipeline)
    if [[ "$mode" == public ]]; then
        (cd "$ROOT_DIR" && unset PGY_NATIVE_PIPELINE PGY_SELF_DRIVER_BIN &&
            PGY_DEBUG_PIPELINE_TIMING=1 "$PGY" "${args[@]}") \
            >"$WORK_DIR/$stem.compile.out" 2>"$WORK_DIR/$stem.compile.err" ||
            fail "$stem public C compilation failed"
        ! grep -Fq '[pipeline timing]' "$WORK_DIR/$stem.compile.out" \
            "$WORK_DIR/$stem.compile.err" || fail "$stem retried native"
    else
        (cd "$ROOT_DIR" && "$PGY" "${args[@]}") \
            >"$WORK_DIR/$stem.compile.out" 2>"$WORK_DIR/$stem.compile.err" ||
            fail "$stem native C oracle failed"
    fi
    "$WORK_DIR/$stem$suffix" | tr -d '\r' >"$WORK_DIR/$stem.run"
    cmp -s "$expected" "$WORK_DIR/$stem.run" ||
        fail "$stem runtime output drifted"
}

compile_run public "$POSITIVE_REL" tagged-public "$WORK_DIR/expected.run"
compile_run native "$POSITIVE_REL" tagged-native "$WORK_DIR/expected.run"
cmp -s "$WORK_DIR/tagged-public.run" "$WORK_DIR/tagged-native.run" ||
    fail "installed payload reads diverged from the native oracle"
compile_run public "$ADJACENT_REL" adjacent-public \
    "$WORK_DIR/adjacent.expected.run"

set +e
(cd "$ROOT_DIR" && unset PGY_NATIVE_PIPELINE PGY_SELF_DRIVER_BIN &&
    PGY_DEBUG_PIPELINE_TIMING=1 "$PGY" "$NEGATIVE_REL" --backend=c \
    -o "$WORK_REL/rejected-public$suffix") \
    >"$WORK_DIR/rejected-public.out" 2>"$WORK_DIR/rejected-public.err"
public_rc=$?
(cd "$ROOT_DIR" && "$PGY" "$NEGATIVE_REL" --backend=c --native-pipeline \
    -o "$WORK_REL/rejected-native$suffix") \
    >"$WORK_DIR/rejected-native.out" 2>"$WORK_DIR/rejected-native.err"
native_rc=$?
set -e

[[ "$public_rc" -ne 0 && "$native_rc" -ne 0 ]] ||
    fail "invalid payload ordinal was accepted"
[[ ! -e "$WORK_DIR/rejected-public$suffix" &&
    ! -e "$WORK_DIR/rejected-native$suffix" ]] ||
    fail "invalid payload ordinal published an artifact"
if ! grep -Fq 'enum_payload_field_invalid' "$WORK_DIR/rejected-public.out" "$WORK_DIR/rejected-public.err" ||
    ! grep -Fq 'Shape$Circle._1' "$WORK_DIR/rejected-public.out" "$WORK_DIR/rejected-public.err" ||
    ! grep -Fq 'ordinal_out_of_range' "$WORK_DIR/rejected-public.out" "$WORK_DIR/rejected-public.err"; then
    printf '[%s] rejection diagnostic mismatch: public_rc=%s native_rc=%s\n' \
        "$LABEL" "$public_rc" "$native_rc" >&2
    for stream in rejected-public.out rejected-public.err \
        rejected-native.out rejected-native.err; do
        printf '[%s] %s: %s bytes (first 16384 follow)\n' \
            "$LABEL" "$stream" \
            "$(wc -c <"$WORK_DIR/$stream")" >&2
        head -c 16384 "$WORK_DIR/$stream" >&2
        printf '\n[%s] end %s\n' "$LABEL" "$stream" >&2
    done
    fail "installed rejection escaped the checked enum payload field owner"
fi
grep -Fq "Unknown enum payload field 'Shape\$Circle._1'" \
    "$WORK_DIR/rejected-native.out" "$WORK_DIR/rejected-native.err" ||
    fail "native oracle no longer rejects the invalid ordinal"
! grep -Fq '[pipeline timing]' "$WORK_DIR/rejected-public.out" \
    "$WORK_DIR/rejected-public.err" || fail "public rejection retried native"

# Require the same owned semantic receipt on direct and public MIR/C/LLVM;
# a later backend refusal or native fallback is not an equivalent result.
set +e
(cd "$ROOT_DIR" && "$SELF_DRIVER" --emit-mir-json-diagnostic-verified "$NEGATIVE_REL") \
    >"$WORK_DIR/rejected-direct.out" 2>"$WORK_DIR/rejected-direct.err"
direct_rc=$?
set -e
[[ "$direct_rc" -ne 0 && ! -s "$WORK_DIR/rejected-direct.err" ]] ||
    fail "invalid ordinal did not produce an owned direct diagnostic"
grep -Fxq 'pgy.selfhost.public-diagnostic.v1' "$WORK_DIR/rejected-direct.out" ||
    fail "invalid ordinal lost the public diagnostic marker"
tail -n +2 "$WORK_DIR/rejected-direct.out" >"$WORK_DIR/rejected.expected.json"
for fact in '"stage":"semantic"' '"layer":"type"' '"code":"PGY_SEM_UNDEFINED_SYMBOL"' \
    '"cause_ir":"semantic:symbol:undefined"' '"fix_source":"select-declared-enum-payload-field"' \
    'Shape$Circle._1' 'ordinal_out_of_range'; do
    grep -Fq "$fact" "$WORK_DIR/rejected.expected.json" || fail "missing checked ordinal receipt: $fact"
done
for mode in mir c llvm; do
    artifact=""
    args=("$NEGATIVE_REL" --error-format=json)
    if [[ "$mode" == mir ]]; then
        args+=(--mir)
    else
        artifact="$WORK_REL/rejected-$mode.json.bin"
        args+=("--backend=$mode" -o "$artifact")
    fi
    set +e
    (cd "$ROOT_DIR" && unset PGY_NATIVE_PIPELINE PGY_SELF_DRIVER_BIN &&
        PGY_DEBUG_PIPELINE_TIMING=1 "$PGY" "${args[@]}") \
        >"$WORK_DIR/rejected-$mode.json.out" 2>"$WORK_DIR/rejected-$mode.json.err"
    rc=$?
    set -e
    [[ "$rc" -ne 0 && ! -s "$WORK_DIR/rejected-$mode.json.out" ]] ||
        fail "invalid ordinal $mode published output"
    cmp -s "$WORK_DIR/rejected.expected.json" "$WORK_DIR/rejected-$mode.json.err" ||
        fail "invalid ordinal $mode did not relay exact owned receipt"
    [[ -z "$artifact" || ! -e "$ROOT_DIR/$artifact" ]] || fail "invalid ordinal $mode published artifact"
    ! grep -Fq '[pipeline timing]' "$WORK_DIR/rejected-$mode.json.err" ||
        fail "invalid ordinal $mode retried native"
done

echo "[$LABEL] installed/native C 10+4+5+7, adjacent enum, and exact ordinal rejection: PASS"
