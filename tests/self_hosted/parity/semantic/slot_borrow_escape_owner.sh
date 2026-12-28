#!/usr/bin/env bash
# Borrowed anchored resource handles (Slot, SecureSlot, DeviceSlot) at their
# call boundary. Native refuses a `ref` handle formal that leaves its call on
# any statement it executes, through its parameter escape summary ("Borrowed
# ref slot handle (anchored) ... cannot escape through helper/function call"
# or "... through return"): handed to an `own` parameter, handed to a builtin
# at an argument the retention registry does not borrow (DeviceRead,
# DeviceWrite, ReleaseDeviceSlot), or returned. The self-host semantic owns the
# same rule in ast_borrowed_handle_escape_owner.pgy. The default routes used
# to accept these programs. This gate checks that:
# - native C and both default routes refuse each program with the same first
#   public code and leave no binary, and the default routes name the owned
#   code; release authority, which native checks before the escape summary,
#   reports first;
# - the borrowed and owned paths native admits, including own calls and
#   device builtins in statements that never execute, compile on every route
#   and print the same values.
set -euo pipefail

unset PGY_NATIVE_PIPELINE

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
pgy_prepend_windows_runtime_paths

LABEL="slot-borrow-escape"
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
WORK_REL=".tmp/self_hosted/slot_borrow_escape"
WORK_DIR="$ROOT_DIR/$WORK_REL"

fail() { echo "[$LABEL] $*" >&2; exit 1; }
pgy_require_runnable_binary_here "$LABEL" "$PGY" || exit 1
pgy_require_runnable_binary_here "$LABEL" "$DRIVER" || exit 1

rm -rf "$WORK_DIR"
mkdir -p "$WORK_DIR"

compile() {
    local fixture="$1" leg="$2" out_rel="$3"
    local flags=()
    case "$leg" in
        native-c) flags=(--native-pipeline --backend=c) ;;
        native-llvm) flags=(--native-pipeline --backend=llvm) ;;
        default-c) flags=(--backend=c) ;;
        default-llvm) flags=(--backend=llvm) ;;
        *) fail "unknown leg $leg" ;;
    esac
    (cd "$ROOT_DIR" && PGY_SELF_DRIVER_BIN="$DRIVER" \
        "$PGY" "$fixture" "${flags[@]}" --error-format=json -o "$out_rel") \
        >"$ROOT_DIR/$out_rel.log" 2>&1
}

first_code() {
    grep -o '"code": *"PGY_[A-Z_]*"' "$1" | head -1 | sed 's/.*"\(PGY_[A-Z_]*\)"/\1/'
}

# expect_refused FIXTURE [PUBLIC_CODE OWNED_CODE]
REFUSED=0
expect_refused() {
    local fixture="$1" public="${2:-PGY_SEM_BORROW_ESCAPE}" owned="${3:-slot_borrow_escape}"
    local name leg out_rel actual
    name="$(echo "$fixture" | tr '/.' '__')"
    for leg in native-c default-c default-llvm; do
        out_rel="$WORK_REL/$name-$leg.exe"
        if compile "$fixture" "$leg" "$out_rel"; then
            [[ -e "$ROOT_DIR/$out_rel" ]] && fail "$leg accepted $fixture"
        fi
        [[ ! -e "$ROOT_DIR/$out_rel" ]] || fail "$leg left a binary for $fixture"
        actual="$(first_code "$ROOT_DIR/$out_rel.log")"
        [[ "$actual" == "$public" ]] ||
            { tail -20 "$ROOT_DIR/$out_rel.log" >&2
              fail "$leg refused $fixture with '${actual:-no code}', expected $public"; }
        case "$leg" in
            default-*)
                grep -Fq "Code: $owned" "$ROOT_DIR/$out_rel.log" ||
                    { tail -20 "$ROOT_DIR/$out_rel.log" >&2
                      fail "$leg refused $fixture without the owned code $owned"; } ;;
        esac
    done
    REFUSED=$((REFUSED + 1))
}

# The census programs: the own call stands in a let, an assignment, a
# return, an argument, a statement, an array element, an index base and an
# index. Then the other positions that reach this rule; the rest stop earlier
# in the self-host parser or checker for an unrelated reason.
W=tests/cases/function_param_flow_summary
for position in array assignment call_argument direct index_base index_index let return \
                binary_equal binary_rhs unary cast match_subject; do
    expect_refused "$W/slot_wrapper_${position}_own_invalid.pgy"
done
F=tests/self_hosted/fixtures
for probe in secure device branch loop defer method condition forwarded match_arm \
             device_read device_write device_release return; do
    expect_refused "$F/slot_borrow_escape_$probe.pgy"
done
expect_refused "$F/slot_borrow_escape_after_release.pgy" PGY_SEM_BUILTIN_ARGS_INVALID slot_release_not_owner

# expect_runs NAME OUTPUT: every route admits a path native admits and prints
# OUTPUT (newlines as spaces). The default LLVM route has no Slot value plan
# yet (the machine-layer projection and Slot<Int> definitions are refused
# after semantic admission); there the gate requires only that no semantic
# diagnostic refused the program.
LLVM_CODEGEN_GAPS=0
expect_runs() {
    local name="$1" want="$2" leg out_rel actual
    for leg in native-c native-llvm default-c default-llvm; do
        out_rel="$WORK_REL/$name-$leg.exe"
        if ! (
            if [[ "$name" == slot_borrow_escape_paths_ok && "$leg" == default-c ]]; then
                export PGY_DEBUG_SELFHOST_DIAGNOSTIC_RECEIPT=1
            fi
            compile "$F/$name.pgy" "$leg" "$out_rel"
        ) && [[ "$leg" == default-llvm ]] &&
            ! grep -Fq 'pgy.selfhost.semantic' "$ROOT_DIR/$out_rel.log"; then
            LLVM_CODEGEN_GAPS=$((LLVM_CODEGEN_GAPS + 1))
            continue
        fi
        [[ -x "$ROOT_DIR/$out_rel" ]] ||
            { tail -20 "$ROOT_DIR/$out_rel.log" >&2; fail "$leg refused $name"; }
        actual="$("$ROOT_DIR/$out_rel" < /dev/null | tr -d '\r' | tr '\n' ' ')" ||
            fail "$leg $name exited non-zero"
        [[ "$actual" == "$want" ]] || fail "$leg $name printed '$actual', expected '$want'"
    done
}

expect_runs slot_borrow_escape_paths_ok "5 60 9 9 18 20 16 60 13 12 "
expect_runs slot_borrow_escape_builtin_paths_ok "7 17 5 6 10 9 "

echo "[$LABEL] PASS: $REFUSED programs refused on native C and both default routes with native's first public code; 2 borrowed-path programs run equal on native C/LLVM and default C, semantically admitted on default LLVM ($LLVM_CODEGEN_GAPS refused later by its Slot code generation)"
