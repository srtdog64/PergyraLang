#!/usr/bin/env bash
# A signed constant range initial value is the exact two-node Int literal
# plus unary minus graph. Both raw MIR backends consume one range receipt.
# Arbitrary effectful start expressions and forged graph identities remain refused.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
source "$ROOT_DIR/tests/self_hosted/parity/linked_runtime_compile_profile_owner.sh"
pgy_selfhost_select_linked_runtime_compile_profile
pgy_prepend_windows_runtime_paths
cd "$ROOT_DIR"

LABEL=direct-mir-signed-range
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
CC="${PGY_SELFHOST_CC:-gcc}"
CLANG="${PGY_SELFHOST_CLANG:-clang}"
PYTHON_BIN="${PYTHON_BIN:-$(command -v python3 || command -v python || true)}"
fail() { echo "[$LABEL] $*" >&2; exit 1; }
pgy_require_runnable_binary_here "$LABEL" "$PGY" || exit 1
pgy_require_runnable_binary_here "$LABEL" "$DRIVER" || exit 1
command -v "$CC" >/dev/null || fail "C compiler unavailable"
command -v "$CLANG" >/dev/null || fail "LLVM compiler unavailable"
[[ -n "$PYTHON_BIN" ]] || fail "Python unavailable"
mkdir -p .tmp/self_hosted
WORK_DIR="$(mktemp -d "$ROOT_DIR/.tmp/self_hosted/signed_range.XXXXXX")"
WORK_REL="${WORK_DIR#"$ROOT_DIR/"}"

"$CLANG" "${PGY_SELFHOST_RUNTIME_C_COMPILE_FLAGS[@]}" -Isrc -Isrc/runtime \
    -c src/runtime/pgy_runtime_lib.c -o "$WORK_DIR/runtime.o" \
    >"$WORK_DIR/runtime.log" 2>&1 || fail "runtime object build failed"

project() { # INPUT_JSON TARGET OUTPUT_PATH
    "$DRIVER" "--mir-json-backend=$2" "$WORK_REL/$1" -o "$WORK_REL/$3" \
        >"$WORK_DIR/$3.log" 2>&1
}

produce_native() { # SOURCE NAME: never execute a refused native input
    "$PGY" "$1" --native-pipeline --backend=c -o "$WORK_REL/$2-native.exe" \
        >"$WORK_DIR/$2-native.compile" 2>&1 || fail "native refused $1 (no target run)"
    [[ -s "$WORK_DIR/$2-native.exe" ]] || fail "native artifact absent: $1"
    "$DRIVER" --emit-mir-json-verified "$1" -o "$WORK_REL/$2.mir.json" \
        >"$WORK_DIR/$2.mir.log" 2>&1 || fail "source MIR refused $1"
}

positive() { # SOURCE NAME [EXPECTED_PRINTF]
    local source="$1" name="$2" target
    produce_native "$source" "$name"
    "$WORK_DIR/$name-native.exe" >"$WORK_DIR/$name-native.raw" 2>"$WORK_DIR/$name-native.err" \
        || fail "native run failed: $name"
    tr -d '\r' <"$WORK_DIR/$name-native.raw" >"$WORK_DIR/$name.expected"
    if [[ $# == 3 ]]; then
        printf '%b' "$3" | cmp -s "$WORK_DIR/$name.expected" - || fail "native output drift: $name"
    fi
    for target in c llvm; do
        project "$name.mir.json" "$target" "$name.$target" || fail "$target refused $name"
        if [[ "$target" == c ]]; then
            "$CC" -x c -std=c11 -O0 -D_POSIX_C_SOURCE=200809L -Isrc -Isrc/runtime -pthread \
                "$WORK_DIR/$name.c" -o "$WORK_DIR/$name-c.exe" -lm \
                >"$WORK_DIR/$name-c.build" 2>&1 || fail "C build failed: $name"
        else
            "$CLANG" -x ir "$WORK_DIR/$name.llvm" -x none "$WORK_DIR/runtime.o" -pthread -lm \
                -o "$WORK_DIR/$name-llvm.exe" >"$WORK_DIR/$name-llvm.build" 2>&1 \
                || fail "LLVM build failed: $name"
        fi
        "$WORK_DIR/$name-$target.exe" >"$WORK_DIR/$name.$target.raw" 2>"$WORK_DIR/$name.$target.err" \
            || fail "$target run failed: $name"
        tr -d '\r' <"$WORK_DIR/$name.$target.raw" | cmp -s "$WORK_DIR/$name.expected" - \
            || fail "$target output mismatch: $name"
    done
}

refused() { # INPUT_JSON NAME DIAGNOSTIC: compile/emit only, no execution
    local target status
    for target in c llvm; do
        status=0
        project "$1" "$target" "$2.$target" || status=$?
        [[ "$status" == 1 && ! -e "$WORK_DIR/$2.$target" ]] \
            || fail "$target did not refuse $2 without an artifact"
        grep -Fq "$3" "$WORK_DIR/$2.$target.log" || fail "$target wrong refusal: $2"
    done
}

positive tests/cases/backend_compare/option_for_match_slot/main.pgy signed-original '12\n'
positive tests/self_hosted/parity/fixture/signed_range/signed_range_probes.pgy signed-probes '-5\n-9\n0\n1\n1\n'
for name in for_range_explicit for_range_sum for_range_nested for_range_match_parity \
    inclusive_range_sum quest_collect_for_range array_minmax_range range_three_method_test; do
    positive "tests/cases/backend_compare/$name/main.pgy" "$name"
done
# This source is native-admitted, but its nonliteral start needs a different
# CFG operation. It is deliberately not executed (native or direct).
produce_native tests/cases/function_param_flow_summary/readfile_result_control_flow_valid.pgy dynamic-readfile
literal_error='direct MIR CFG single-node literal graph is invalid'
refused dynamic-readfile.mir.json dynamic-readfile "$literal_error"

PYTHONDONTWRITEBYTECODE=1 "$PYTHON_BIN" -B tests/self_hosted/parity/direct_mir/direct_mir_signed_range_forged.py \
    "$WORK_DIR/signed-original.mir.json" "$WORK_DIR"
for target in c llvm; do
    project unchanged.json "$target" "unchanged.$target" || fail "$target refused unchanged wire control"
    cmp -s "$WORK_DIR/signed-original.$target" "$WORK_DIR/unchanged.$target" \
        || fail "$target changed artifact on unchanged wire control"
done
for mutant in contradictory-root-text forged-right-operand invalid-child-edge noncanonical-magnitude nonconstant-leaf; do
    refused "$mutant.json" "$mutant" "$literal_error"
done
for mutant in foreign-leaf-binding foreign-root-target-id; do
    refused "$mutant.json" "$mutant" 'MIR instruction expression graph is missing or invalid'
done
echo "[$LABEL] 10 native-admitted runtime cases agree on C/LLVM; dynamic start + seven re-sealed wire mutations refuse: PASS"
