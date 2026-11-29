#!/usr/bin/env bash
# Transaction blocks and their `compensate` handlers on the default routes.
# The self-host parser used to drop every handler, so no self-host owner
# checked it, and each transaction then stopped at the MIR producer with an
# unnamed "AST node is outside bounded MIR producer" line. The handler now
# reaches the AST as a `Compensation:` node after the body Block; the
# semantic owners check it in the scope enclosing the transaction, and the
# flow calculus counts it as executed when a `fail` can run. The MIR producer
# still lowers no transaction, so the lowering request refuses one by name
# (transaction_lowering_unavailable) after every semantic check, and none
# runs without its handlers. This gate checks, for each program, that native
# C and both default routes refuse it with the same first public code in a
# well-formed --error-format=json receipt and leave no binary, and that the
# default routes name the owned self-host code.
set -euo pipefail

unset PGY_NATIVE_PIPELINE

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
pgy_prepend_windows_runtime_paths

LABEL="transaction-compensation"
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
WORK_REL=".tmp/self_hosted/transaction_compensation"
WORK_DIR="$ROOT_DIR/$WORK_REL"

fail() { echo "[$LABEL] $*" >&2; exit 1; }
pgy_require_runnable_binary_here "$LABEL" "$PGY" || exit 1
pgy_require_runnable_binary_here "$LABEL" "$DRIVER" || exit 1
command -v python3 >/dev/null 2>&1 || fail "python3 is required to read the JSON receipts"

rm -rf "$WORK_DIR"
mkdir -p "$WORK_DIR"

# receipt_code LOG: the first public code of the one well-formed receipt
# array in LOG; empty when LOG holds no such receipt.
receipt_code() {
    python3 - "$1" <<'PY'
import json, sys
for line in open(sys.argv[1], encoding="utf-8", errors="replace"):
    line = line.strip()
    if line.startswith("[{"):
        try:
            rows = json.loads(line)
        except ValueError:
            break
        if rows and isinstance(rows[0], dict):
            print(rows[0].get("code", ""))
        break
PY
}

REFUSED=0
# expect_refused FIXTURE CODE OWNED: native C and both default routes refuse
# FIXTURE with first public code CODE; the default routes name OWNED.
expect_refused() {
    local fixture="$1" code="$2" owned="$3" name leg out_rel actual flags
    name="$(basename "$fixture" .pgy)"
    for leg in native-c default-c default-llvm; do
        case "$leg" in
            native-c) flags=(--native-pipeline --backend=c) ;;
            default-c) flags=(--backend=c) ;;
            default-llvm) flags=(--backend=llvm) ;;
        esac
        out_rel="$WORK_REL/$name-$leg.exe"
        if (cd "$ROOT_DIR" && PGY_SELF_DRIVER_BIN="$DRIVER" \
            "$PGY" "$fixture" "${flags[@]}" --error-format=json -o "$out_rel") \
            >"$ROOT_DIR/$out_rel.log" 2>&1; then
            fail "$leg accepted $fixture"
        fi
        [[ ! -e "$ROOT_DIR/$out_rel" ]] || fail "$leg left a binary for $fixture"
        actual="$(receipt_code "$ROOT_DIR/$out_rel.log")"
        [[ "$actual" == "$code" ]] ||
            { tail -20 "$ROOT_DIR/$out_rel.log" >&2
              fail "$leg refused $fixture with '${actual:-no well-formed receipt}', expected $code"; }
        case "$leg" in
            default-*)
                grep -Fq "Code: $owned" "$ROOT_DIR/$out_rel.log" ||
                    { tail -20 "$ROOT_DIR/$out_rel.log" >&2
                      fail "$leg refused $fixture without the owned code $owned"; } ;;
        esac
    done
    REFUSED=$((REFUSED + 1))
}

F=tests/self_hosted/fixtures
W=tests/cases/function_param_flow_summary
# No route lowers a transaction whose `fail` can run.
expect_refused "$F/transaction_compensation_refused.pgy" PGY_MIR_TOPOLOGY_INVALID transaction_lowering_unavailable
expect_refused "$W/slot_wrapper_transaction_compensation_ref_valid.pgy" PGY_MIR_TOPOLOGY_INVALID transaction_lowering_unavailable
# The handler is checked: its call, its callee, its scope and its escape.
expect_refused "$F/transaction_compensation_handler_type_error.pgy" PGY_SEM_TYPE_MISMATCH call_arg_type_mismatch
expect_refused "$F/transaction_compensation_handler_undefined.pgy" PGY_SEM_UNDEFINED_SYMBOL undefined_function
expect_refused "$F/transaction_compensation_handler_body_local.pgy" PGY_SEM_UNDEFINED_SYMBOL undefined_symbol
expect_refused "$W/slot_wrapper_transaction_compensation_own_invalid.pgy" PGY_SEM_BORROW_ESCAPE slot_borrow_escape
# `fail` outside every transaction.
expect_refused "$F/transaction_fail_outside.pgy" PGY_SEM_TRANSACTION_CONTROL_INVALID transaction_control_invalid

echo "[$LABEL] PASS: $REFUSED transaction programs refused on native C and both default routes with the same first public code in a well-formed JSON receipt"
