#!/usr/bin/env bash
# Every code the self-host semantic registry names answers --error-format=json
# with a well-formed public receipt on both default routes. Twenty-one
# registered codes had no receipt identity, so the semantic receipt owner
# printed an empty payload and the launcher reported "self-host JSON
# diagnostic receipt is malformed" instead of the refusal; a lambda body that
# failed to parse was refused through the text projection with no position.
# This gate compiles one corpus program per repaired path on default C and
# default LLVM and checks the receipt's code and cause. Where native refuses
# the program by the same rule, native C must report the same first code.
set -euo pipefail

unset PGY_NATIVE_PIPELINE

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
pgy_prepend_windows_runtime_paths

LABEL="public-semantic-json-receipt-registry"
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
WORK_REL=".tmp/self_hosted/public_semantic_json_receipt_registry"
WORK_DIR="$ROOT_DIR/$WORK_REL"

fail() { echo "[$LABEL] $*" >&2; exit 1; }
pgy_require_runnable_binary_here "$LABEL" "$PGY" || exit 1
pgy_require_runnable_binary_here "$LABEL" "$DRIVER" || exit 1
command -v python3 >/dev/null 2>&1 || fail "python3 is required to read the JSON receipts"

rm -rf "$WORK_DIR"
mkdir -p "$WORK_DIR"

# receipt_fields LOG: "code cause located" of the one receipt array in LOG,
# where located is 1 when the receipt names a source position; empty when
# LOG holds no well-formed receipt.
receipt_fields() {
    python3 - "$1" <<'PY'
import json, sys
for line in open(sys.argv[1], encoding="utf-8", errors="replace"):
    line = line.strip()
    if line.startswith("[{"):
        try:
            rows = json.loads(line)
        except ValueError:
            break
        row = rows[0] if rows and isinstance(rows[0], dict) else {}
        if row.get("code") and row.get("cause_ir") and row.get("message"):
            print(row["code"], row["cause_ir"], 1 if row.get("location") else 0)
        break
PY
}

compile_json() {
    local fixture="$1" out_rel="$2"
    shift 2
    if (cd "$ROOT_DIR" && PGY_SELF_DRIVER_BIN="$DRIVER" \
        "$PGY" "$fixture" "$@" --error-format=json -o "$out_rel") \
        >"$ROOT_DIR/$out_rel.log" 2>&1; then
        fail "accepted $fixture ($*)"
    fi
    [[ ! -e "$ROOT_DIR/$out_rel" ]] || fail "left a binary for $fixture ($*)"
}

CHECKED=0
# expect_receipt FIXTURE CODE CAUSE LOCATED NATIVE: both default routes
# refuse FIXTURE with one well-formed receipt carrying CODE and CAUSE (and a
# position when LOCATED is 1); with NATIVE=same, native C's first code is CODE.
expect_receipt() {
    local fixture="$1" code="$2" cause="$3" located="$4" native="$5" name leg out_rel fields
    name="$(basename "$(dirname "$fixture")")-$(basename "$fixture" .pgy)"
    for leg in c llvm; do
        out_rel="$WORK_REL/$name-$leg.exe"
        compile_json "$fixture" "$out_rel" --backend="$leg"
        ! grep -Fq 'receipt is malformed' "$ROOT_DIR/$out_rel.log" ||
            fail "default $leg printed a malformed receipt for $fixture"
        fields="$(receipt_fields "$ROOT_DIR/$out_rel.log")"
        [[ "$fields" == "$code $cause $located" ]] ||
            { tail -5 "$ROOT_DIR/$out_rel.log" >&2
              fail "default $leg receipt for $fixture is '${fields:-none}', expected '$code $cause $located'"; }
    done
    if [[ "$native" == same ]]; then
        out_rel="$WORK_REL/$name-native.exe"
        compile_json "$fixture" "$out_rel" --native-pipeline --backend=c
        fields="$(receipt_fields "$ROOT_DIR/$out_rel.log")"
        [[ "${fields%% *}" == "$code" ]] ||
            fail "native C refused $fixture with '${fields:-none}', expected first code $code"
    fi
    CHECKED=$((CHECKED + 1))
}

W=tests/cases/function_param_flow_summary
# Native's first code for these two is PGY_SEM_BORROW_ESCAPE; the self-host
# checker stops earlier, at the tuple value the default route does not run.
expect_receipt "$W/slot_wrapper_destructure_own_invalid.pgy" \
    PGY_MIR_SIGNATURE_UNSUPPORTED semantic:route:native_pipeline_only 1 differs
expect_receipt "$W/slot_wrapper_tuple_own_invalid.pgy" \
    PGY_MIR_SIGNATURE_UNSUPPORTED semantic:route:native_pipeline_only 1 differs
# Native warns about the same line and refuses the names it never bound.
expect_receipt tests/self_hosted/fixtures/json_receipt_destructure_scalar_invalid.pgy \
    PGY_SEM_TYPE_MISMATCH semantic:destructuring:arity_mismatch 1 differs
expect_receipt "$W/array_result_borrowed_direct_own_deepdrop_invalid.pgy" \
    PGY_SEM_TYPE_MISMATCH semantic:move:source_not_named 1 same
# A lambda body that does not parse is refused with its position.
expect_receipt tests/self_hosted/fixtures/json_receipt_lambda_body_parse_invalid.pgy \
    PGY_PARSE_SYNTAX parse:unexpected_token 1 same
expect_receipt examples/adapter_policy_stack/common.pgy \
    PGY_SEM_UNDEFINED_SYMBOL semantic:entrypoint:cardinality 0 differs
expect_receipt examples/adapter_policy_stack/main.pgy \
    PGY_SEM_INFER_REQUIRED semantic:infer:no_source 1 differs
expect_receipt tests/cases/generic_falsification/f_default.pgy \
    PGY_SEM_INFER_GENERIC semantic:generic:args_invalid 1 differs
expect_receipt examples/calendar/main.pgy \
    PGY_SEM_TYPE_MISMATCH semantic:ast:admission 1 differs

echo "[$LABEL] PASS: $CHECKED programs give one well-formed receipt with the owned public code on default C and LLVM"
