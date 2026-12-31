#!/usr/bin/env bash
# Focused parser gate for registry-owned language-word selectors.

set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
source "$ROOT_DIR/tests/self_hosted/parity/parser_tool_build_leg.sh"
pgy_prepend_windows_runtime_paths

PGY="${PGY_BIN:-$ROOT_DIR/bin/pgy.exe}"
BUILD_DIR="${PGY_SELFHOST_BUILD_DIR:-$ROOT_DIR/.tmp/self_hosted/parser_language_word_registry}"
POSITIVE_REL="src/self_hosted/parser/fixture/language_word_roles.pgy"
NEGATIVE_CASES=(
    "src/self_hosted/parser/reject_fixture/systemic_slot.pgy"
    "src/self_hosted/parser/reject_fixture/record_alias_reserved_field.pgy"
    "src/self_hosted/parser/reject_fixture/generic_where_ability_missing_bound.pgy"
    "src/self_hosted/parser/reject_fixture/generic_where_function_trailing_plus.pgy"
    "src/self_hosted/parser/reject_fixture/generic_where_function_duplicate.pgy"
    "src/self_hosted/parser/reject_fixture/generic_where_method_duplicate.pgy"
    "src/self_hosted/parser/reject_fixture/reserved_type_name.pgy"
    "src/self_hosted/parser/reject_fixture/placeholder_type_name.pgy"
    "src/self_hosted/parser/reject_fixture/numeric_type_name.pgy"
    "src/self_hosted/parser/reject_fixture/function_type_missing_return.pgy"
    "src/self_hosted/parser/reject_fixture/function_type_extra_comma.pgy"
    "src/self_hosted/parser/reject_fixture/grouped_type_extra_comma.pgy"
    "src/self_hosted/parser/reject_fixture/grouped_type_reserved_name.pgy"
    "src/self_hosted/parser/reject_fixture/generic_parameter_reserved_name.pgy"
    "src/self_hosted/parser/reject_fixture/generic_parameter_placeholder.pgy"
    "src/self_hosted/parser/reject_fixture/generic_parameter_numeric_name.pgy"
    "src/self_hosted/parser/reject_fixture/container_type_intersection.pgy"
    "src/self_hosted/parser/reject_fixture/container_grouped_intersection.pgy"
    "src/self_hosted/parser/reject_fixture/async_block_missing_brace.pgy"
    "src/self_hosted/parser/reject_fixture/async_block_unclosed.pgy"
)
SELF_BIN="$BUILD_DIR/parser_c.exe"
mkdir -p "$BUILD_DIR"

if [[ ! -x "$PGY" ]]; then
    echo "[self-host-parity:parser-language-word] missing compiler binary: $PGY" >&2
    exit 1
fi
PGY_EXEC="$(pgy_path_for_bash_tool "$PGY")"

pgy_selfhost_compile_parser_tool \
    "self-host-parity:parser-language-word" \
    "$ROOT_DIR/src/self_hosted/parser/main.pgy" c \
    "$SELF_BIN" "$BUILD_DIR/parser_c.compile.log"

(cd "$ROOT_DIR" && "$PGY_EXEC" --native-pipeline --ast \
    "$(pgy_path_for_compiler "$PGY" "$ROOT_DIR/$POSITIVE_REL")") \
    >"$BUILD_DIR/positive.native.ast" 2>"$BUILD_DIR/positive.native.err"
(cd "$ROOT_DIR" && "$SELF_BIN" "$POSITIVE_REL") \
    >"$BUILD_DIR/positive.self.ast" 2>"$BUILD_DIR/positive.self.err"
tr -d '\r' <"$BUILD_DIR/positive.native.ast" >"$BUILD_DIR/positive.native.norm"
tr -d '\r' <"$BUILD_DIR/positive.self.ast" >"$BUILD_DIR/positive.self.norm"
if ! cmp -s "$BUILD_DIR/positive.native.norm" "$BUILD_DIR/positive.self.norm"; then
    echo "[self-host-parity:parser-language-word] action/impl/ref/own/type AST parity failed" >&2
    diff -u "$BUILD_DIR/positive.native.norm" "$BUILD_DIR/positive.self.norm" >&2 || true
    exit 1
fi

for negative_rel in "${NEGATIVE_CASES[@]}"; do
    label="$(basename "$negative_rel" .pgy)"
    set +e
    (cd "$ROOT_DIR" && "$PGY_EXEC" --native-pipeline --ast \
        "$(pgy_path_for_compiler "$PGY" "$ROOT_DIR/$negative_rel")") \
        >"$BUILD_DIR/$label.native.out" 2>"$BUILD_DIR/$label.native.err"
    native_rc=$?
    (cd "$ROOT_DIR" && "$SELF_BIN" "$negative_rel") \
        >"$BUILD_DIR/$label.self.out" 2>"$BUILD_DIR/$label.self.err"
    self_rc=$?
    set -e
    if [[ "$native_rc" -ne 1 || "$self_rc" -ne 1 ]]; then
        echo "[self-host-parity:parser-language-word] $label rejection drifted (native=$native_rc self=$self_rc)" >&2
        cat "$BUILD_DIR/$label.native.out" "$BUILD_DIR/$label.native.err" \
            "$BUILD_DIR/$label.self.out" "$BUILD_DIR/$label.self.err" >&2
        exit 1
    fi
    if grep -Fq "Program:" "$BUILD_DIR/$label.native.out" \
        "$BUILD_DIR/$label.self.out"; then
        echo "[self-host-parity:parser-language-word] $label rejection emitted an AST" >&2
        exit 1
    fi
done

echo "[self-host-parity:parser-language-word] typed selectors and parser boundaries ok"
