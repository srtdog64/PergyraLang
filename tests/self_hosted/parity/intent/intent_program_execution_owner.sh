#!/usr/bin/env bash
# Intent programs (placed steps, nested child intents written `on:` and
# `intent:`, priority, concurrency, post checks, completion and compensation) run through the installed
# self-host driver on C and LLVM, through the public routes and the direct
# MIR-to-C emitter, and must match the native compiler and an independent
# expected observation.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
source "$ROOT_DIR/tests/self_hosted/parity/emitted_c_runtime_header_owner.sh"
pgy_prepend_windows_runtime_paths
export PATH

LABEL="self-host-intent-program-execution"
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
PYTHON_BIN="${PYTHON_BIN:-python3}"
CC="${CC:-cc}"
WORK_BASE="$ROOT_DIR/.tmp/self_hosted/intent_program_execution"

fail() { echo "[$LABEL] $*" >&2; exit 1; }
pgy_require_runnable_binary_here "$LABEL" "$PGY" || exit 1
pgy_require_runnable_binary_here "$LABEL" "$DRIVER" || exit 1
command -v "$PYTHON_BIN" >/dev/null 2>&1 && command -v "$CC" >/dev/null 2>&1 || fail "missing Python or C compiler"
pgy_selfhost_select_emitted_c_compile_profile || fail "emitted C compile profile is invalid"
mkdir -p "$WORK_BASE"
WORK_DIR="$(mktemp -d "$WORK_BASE/run.XXXXXX")"
WORK_REL="${WORK_DIR#"$ROOT_DIR"/}"
echo "[$LABEL] evidence: $WORK_DIR"
suffix=""; [[ "$PGY" != *.exe ]] || suffix=".exe"
driver_for_pgy="$(pgy_path_for_compiler "$PGY" "$DRIVER")"

# A reserve step that fails its post check and compensates, and a root
# completion that is false after every step succeeded.
COMPOSITE="examples/composite_intent_orchestration/main.pgy"
"$PYTHON_BIN" - "$ROOT_DIR/$COMPOSITE" "$WORK_DIR" <<'PY'
from pathlib import Path
import sys
text = Path(sys.argv[1]).read_text(encoding="utf-8")
out = Path(sys.argv[2])
needle = "reserved = reserved + 1;"
if text.count(needle) != 1:
    raise SystemExit("canonical reserve mutation anchor drifted")
(out / "failure.pgy").write_text(text.replace(needle, "reserved = reserved + 0;"),
                                 encoding="utf-8", newline="\n")
head, marker, tail = text.rpartition("success: shipping.clerk.shipped > 0;")
if not marker:
    raise SystemExit("root completion anchor drifted")
(out / "completion.pgy").write_text(head + "success: shipping.clerk.shipped > 1;" + tail,
                                    encoding="utf-8", newline="\n")
PY

FIXTURE="tests/self_hosted/parity/fixture"
printf 'active.count=2\nactive.0.name=OuterPriority\nactive.0.priority=1\nactive.0.concurrent=false\nactive.1.name=InnerPriority\nactive.1.priority=9\nactive.1.concurrent=true\nouter.ok=true\ncaptures=1\n' \
    >"$WORK_DIR/nested.expected"
printf 'hit=1 depth=2 innermost=Child\nhit=2 depth=1 innermost=PlacedChild\nplaced.ok=true\nhit=3 depth=2 innermost=Child\nverdict.ok=false\nhits=3\n' >"$WORK_DIR/child_forms.expected"
# Each visit toasts once. Each failing visit exposes the earliest failed check.
printf 'true\nfailure=\n1\nfalse\nfailure=guard:toast\n1\nfalse\nfailure=expect:toast\n1\nfalse\nfailure=post:toast\n1\n' >"$WORK_DIR/guard.expected"
# A failed pre skips this step. A failed guard undoes marks 7, 6, 5, then 9.
printf 'true\nfailure=\n134\n423\n134\n423\n2\nfalse\nfailure=pre:finish\n139\n42\n139\n42\n2\nfalse\nfailure=guard:finish\n134759\n4236\n134759\n4236\n2\n' >"$WORK_DIR/schedule.expected"
printf 'true\n7\n7\n10\n10\n80\nfalse\n0\n0\n3\n3\n80\n' >"$WORK_DIR/zone_receiver.expected"
printf '11\n22\ntrue\n14\n27\n' >"$WORK_DIR/fresh.expected"
# name|source|exact expected observation ("" when lines are checked below)
CASES="legacy|$FIXTURE/direct_mir_legacy_intent_program_llvm.pgy|true
guard|$FIXTURE/intent_guard_order.pgy|@guard.expected
participants|$FIXTURE/intent_step_participants.pgy|true
fresh|$FIXTURE/intent_fresh_participant.pgy|@fresh.expected
schedule|$FIXTURE/intent_step_schedule.pgy|@schedule.expected
zone_receiver|$FIXTURE/intent_zone_receiver_schedule.pgy|@zone_receiver.expected
order|$FIXTURE/direct_mir_legacy_intent_binding_order.pgy|true
names|$FIXTURE/direct_mir_legacy_intent_binding_names.pgy|false
spelling|$FIXTURE/intent_carrier_spelling_local.pgy|6
completion_false|$FIXTURE/direct_mir_legacy_intent_binding_completion_false.pgy|false
completion_true|$FIXTURE/direct_mir_legacy_intent_binding_completion_true.pgy|true
nested|$FIXTURE/intent_priority_nested_observability.pgy|@nested.expected
child_forms|$FIXTURE/intent_child_step_forms.pgy|@child_forms.expected
composite|$COMPOSITE|
composite_failure|$WORK_REL/failure.pgy|
composite_completion|$WORK_REL/completion.pgy|"

run_leg() {
    local stem="$1"
    timeout 20 "$WORK_DIR/$stem$suffix" >"$WORK_DIR/$stem.raw" 2>"$WORK_DIR/$stem.run.err" ||
        fail "$stem execution failed"
    [[ ! -s "$WORK_DIR/$stem.run.err" ]] || fail "$stem emitted runtime diagnostics"
    tr -d '\r' <"$WORK_DIR/$stem.raw" >"$WORK_DIR/$stem.run"
}

legs=0
while IFS='|' read -r name source_rel expected; do
    [[ -n "$name" ]] || continue
    for backend in c llvm; do
        for origin in native public; do
            stem="$name.$origin.$backend"
            command=("$PGY" "$source_rel" "--backend=$backend" --opt=dev
                -o "$WORK_REL/$stem$suffix")
            [[ "$origin" == public ]] || command+=(--native-pipeline)
            (cd "$ROOT_DIR" && PGY_SELF_DRIVER_BIN="$driver_for_pgy" \
                PGY_DEBUG_PIPELINE_TIMING=1 timeout 120 "${command[@]}") \
                >"$WORK_DIR/$stem.compile.out" 2>"$WORK_DIR/$stem.compile.err" ||
                fail "$stem compilation failed (see $WORK_DIR/$stem.compile.err)"
            if [[ "$origin" == public ]]; then
                ! grep -Fq '[pipeline timing]' "$WORK_DIR/$stem.compile.err" ||
                    fail "$stem re-entered the native compiler"
            fi
            run_leg "$stem"
        done
    done
    # The general MIR-to-C emitter, which the default source-C route does not
    # yet reach for programs with declarations.
    stem="$name.direct.c"
    (cd "$ROOT_DIR" && "$DRIVER" --emit-mir-json-verified "$source_rel" \
        -o "$WORK_REL/$name.mir.json" && "$DRIVER" --mir-json-backend=c \
        "$WORK_REL/$name.mir.json" -o "$WORK_REL/$stem.c") \
        >"$WORK_DIR/$stem.emit.out" 2>"$WORK_DIR/$stem.emit.err" ||
        fail "$stem emission failed (see $WORK_DIR/$stem.emit.err)"
    c_command=("$CC" -x c -std=c11 -Wall -Wextra -Werror "${PGY_SELFHOST_EMITTED_C_COMPILE_FLAGS[@]}")
    if pgy_selfhost_emitted_c_uses_runtime_headers "$WORK_DIR/$stem.c"; then
        case "$(uname -s 2>/dev/null)" in
            Linux|*BSD|SunOS) c_command+=(-D_POSIX_C_SOURCE=200809L -D_XOPEN_SOURCE=700 -D_DEFAULT_SOURCE) ;;
            Darwin) c_command+=(-D_DARWIN_C_SOURCE -D_XOPEN_SOURCE=700) ;;
        esac
        c_command+=(-DPGY_ZONE_THREADSAFE "-I$ROOT_DIR/src" "-I$ROOT_DIR/src/runtime" -pthread)
    fi
    "${c_command[@]}" "$WORK_DIR/$stem.c" -lm -o "$WORK_DIR/$stem$suffix" \
        >"$WORK_DIR/$stem.cc.out" 2>"$WORK_DIR/$stem.cc.err" ||
        fail "$stem was not warning-clean C (see $WORK_DIR/$stem.cc.err)"
    run_leg "$stem"

    oracle="$WORK_DIR/$name.native.llvm.run"
    if [[ "$expected" == @* ]]; then
        cmp -s "$WORK_DIR/${expected#@}" "$oracle" || fail "$name native output differs from its contract"
    elif [[ -n "$expected" ]]; then
        printf '%s\n' "$expected" | cmp -s - "$oracle" || fail "$name native output differs from $expected"
    fi
    for leg in native.c public.c public.llvm direct.c; do
        cmp -s "$oracle" "$WORK_DIR/$name.$leg.run" || fail "$name $leg output differs from native LLVM"
        legs=$((legs + 1))
    done
done <<<"$CASES"

require_line() { grep -Fxq "$2" "$WORK_DIR/$1.native.llvm.run" || fail "$1 lost: $2"; }
require_line composite '[Intent] ProcessOrder=true'
require_line composite_failure '[Intent] ProcessOrder=false'
require_line composite_failure '[CanonicalClerk] reserved=-1 charged=0 shipped=0'
require_line composite_completion '[Intent] ProcessOrder=false'
require_line composite_completion '[Runtime] name=ProcessOrder steps=1 failed=false'
require_line composite_completion '[CanonicalClerk] reserved=1 charged=1 shipped=1'

echo "[$LABEL] sixteen Intent programs, $legs comparisons equal to native LLVM and to independent observations: PASS"
