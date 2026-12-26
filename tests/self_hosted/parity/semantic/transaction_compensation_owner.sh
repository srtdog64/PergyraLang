#!/usr/bin/env bash
# Native direct scalar transaction CFG: actual reachable fail goes through the
# checked compensation list in reverse, then continues. The self-host
# lowering boundary and resource-bearing/nested failure remain explicit
# compile-only refusals until their own typed resource/CFG owners close.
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
# expect_refused FIXTURE CODE OWNED [default-only]: all selected targets
# refuse with exact first public code; default routes name OWNED. Valid
# native direct-scalar cases still have a separate explicit SH HOLD.
expect_refused() {
    local fixture="$1" code="$2" owned="$3" name leg out_rel actual flags
    local -a legs=(native-c native-llvm default-c default-llvm)
    if [[ "${4:-}" == default-only ]]; then legs=(default-c default-llvm); fi
    if [[ "${4:-}" == native-only ]]; then legs=(native-c native-llvm); fi
    name="$(basename "$fixture" .pgy)"
    for leg in "${legs[@]}"; do
        case "$leg" in
            native-c) flags=(--native-pipeline --backend=c) ;;
            native-llvm) flags=(--native-pipeline --backend=llvm) ;;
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

# Compile BOTH native targets before either generated executable may run.
# A missing artifact or equal refusal of a valid source is a failure.
expect_native_positive() {
    local fixture="$1" name="$2" expected="$3" warning="${4:-}" backend exe run_dir
    for backend in c llvm; do
        exe="$WORK_REL/$name-native-$backend.exe"
        (cd "$ROOT_DIR" && "$PGY" "$fixture" --native-pipeline "--backend=$backend" --error-format=json -o "$exe") \
            >"$ROOT_DIR/$exe.compile.log" 2>&1 ||
            { tail -20 "$ROOT_DIR/$exe.compile.log" >&2; fail "native $backend refused required $fixture"; }
        [[ -s "$ROOT_DIR/$exe" ]] || fail "native $backend emitted no artifact"
        python3 - "$ROOT_DIR/$exe.compile.log" "$warning" <<'PY'
import json, sys
from pathlib import Path
rows = None
for line in Path(sys.argv[1]).read_text(encoding="utf-8", errors="replace").splitlines():
    if line.strip().startswith("["):
        try:
            rows = json.loads(line)
        except ValueError:
            continue
        if isinstance(rows, list):
            break
if rows is None or not isinstance(rows, list):
    raise SystemExit("missing native diagnostic receipt")
if any(row.get("severity") == "error" for row in rows):
    raise SystemExit("successful native compilation reported an error")
if sys.argv[2] and not any(row.get("code") == sys.argv[2] and row.get("severity") == "warning" for row in rows):
    raise SystemExit("required unreachable-code warning not preserved")
PY
    done
    for backend in c llvm; do
        exe="$WORK_REL/$name-native-$backend.exe"
        run_dir="$WORK_DIR/$name-native-$backend.run"
        mkdir -p "$run_dir"
        (cd "$run_dir" && env -u PGY_IO_ALLOW_ABSOLUTE PGY_IO_ROOT="$run_dir" \
            timeout --signal=TERM --kill-after=2s 30 "$ROOT_DIR/$exe") \
            >"$ROOT_DIR/$exe.stdout" 2>"$ROOT_DIR/$exe.stderr"
        test ! -s "$ROOT_DIR/$exe.stderr"
        [[ -z "$(find "$run_dir" -mindepth 1 -print -quit)" ]] || fail "native $backend wrote an unexpected file"
        python3 - "$ROOT_DIR/$exe.stdout" "$expected" <<'PY'
from pathlib import Path
import sys
out = Path(sys.argv[1]).read_bytes()
want = sys.argv[2].encode() + b"\n"
if out not in (want, want.replace(b"\n", b"\r\n")):
    raise SystemExit(f"transaction output differs: {out!r}, expected {want!r}")
PY
    done
    cmp "$ROOT_DIR/$WORK_REL/$name-native-c.exe.stdout" "$ROOT_DIR/$WORK_REL/$name-native-llvm.exe.stdout"
}

F=tests/self_hosted/fixtures
W=tests/cases/function_param_flow_summary
P=tests/self_hosted/parity/fixture
# The historical filename is retained to preserve its source pin. Native
# now has an actual direct scalar CFG; self-host is still a required HOLD.
expect_native_positive "$F/transaction_compensation_refused.pgy" original $'1\n2\n20\n10\n3'
expect_native_positive "$P/transaction_direct_scalar_fail_trace.pgy" trace $'begin\nbefore\nafter\nduplicate\nduplicate\nfirst\ncontinued\nnormal\nnormal-tail\nnormal-continued\nzero\nzero-continued' PGY_SEM_UNREACHABLE_CODE
# Actual isolated native positives and narrow compile-only scope controls.
expect_native_positive "$P/transaction_direct_duplicate_after_fail.pgy" duplicate_after_fail $'begin\nbefore\nafter\nduplicate\nduplicate\nfirst\ncontinued'
expect_native_positive "$P/transaction_direct_unreachable_after_fail.pgy" unreachable_after_fail $'begin\nundo\ncontinued' PGY_SEM_UNREACHABLE_CODE
expect_native_positive "$P/transaction_direct_normal_no_fail.pgy" normal_no_fail $'normal\nnormal-tail\nnormal-continued'
expect_native_positive "$P/transaction_direct_zero_compensation.pgy" zero_compensation $'zero\nzero-continued'
expect_native_positive "$P/transaction_direct_two_reachable_fail.pgy" two_reachable_fail $'begin\nundo\nnext\nsecond-undo\ndone'
expect_native_positive "$P/transaction_direct_duplicate_before_fail.pgy" duplicate_before_fail $'begin\nduplicate\nduplicate\ncontinued'
expect_refused "$P/transaction_direct_second_fail_dead_tail.pgy" PGY_MIR_TOPOLOGY_INVALID transaction_lowering_unavailable native-only
expect_refused "$P/transaction_direct_compound_array_dead_tail.pgy" PGY_MIR_TOPOLOGY_INVALID transaction_lowering_unavailable native-only
expect_refused "$F/transaction_compensation_refused.pgy" PGY_MIR_TOPOLOGY_INVALID transaction_lowering_unavailable default-only
expect_refused "$P/transaction_direct_scalar_fail_trace.pgy" PGY_MIR_TOPOLOGY_INVALID transaction_lowering_unavailable default-only
# Resource-bearing compensation still requires its actual typed CFG owner.
expect_refused "$W/slot_wrapper_transaction_compensation_ref_valid.pgy" PGY_MIR_TOPOLOGY_INVALID transaction_lowering_unavailable
# The handler is checked: its call, its callee, its scope and its escape.
expect_refused "$F/transaction_compensation_handler_type_error.pgy" PGY_SEM_TYPE_MISMATCH call_arg_type_mismatch
expect_refused "$F/transaction_compensation_handler_undefined.pgy" PGY_SEM_UNDEFINED_SYMBOL undefined_function
expect_refused "$F/transaction_compensation_handler_body_local.pgy" PGY_SEM_UNDEFINED_SYMBOL undefined_symbol
expect_refused "$W/slot_wrapper_transaction_compensation_own_invalid.pgy" PGY_SEM_BORROW_ESCAPE slot_borrow_escape
# fail outside every transaction.
expect_refused "$F/transaction_fail_outside.pgy" PGY_SEM_TRANSACTION_CONTROL_INVALID transaction_control_invalid

echo "[$LABEL] eight native direct scalar positives required and passed; $REFUSED explicit remaining/invalid refusal contracts passed (self-host/resource-bearing transaction still HOLD)"
