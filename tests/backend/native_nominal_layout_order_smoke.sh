#!/usr/bin/env bash
# One owner (src/codegen/codegen_type_decl_dependency.c) decides which value
# type declarations a nominal's layout needs first; the C type declaration
# schedule and the LLVM nominal registration both read it.
#   - A layout that names nominals declared after it, and a nominal held in
#     a container of itself, compile and run with the same output on each
#     backend. LLVM refused the later nominal as unregistered before.
#   - A by-value cycle is refused by each backend with the cycle diagnosis
#     and no artifact. LLVM refused it only as an unregistered type before.

set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
pgy_prepend_windows_runtime_paths

# Subject of this gate: the native backends' nominal declaration order.
PGY_NATIVE_PIPELINE=1
export PGY_NATIVE_PIPELINE

PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
BACKENDS="${PGY_NATIVE_BOUNDARY_BACKENDS:-c}"
TMP_BASE="${TMPDIR:-${TEMP:-$ROOT_DIR/.tmp}}"
mkdir -p "$TMP_BASE"
WORK_DIR="$(mktemp -d "${TMP_BASE%/}/pgy-native-nominal-layout-order.XXXXXX")"
trap 'rm -rf -- "$WORK_DIR"' EXIT

fail() {
    echo "[native-nominal-layout-order] $*" >&2
    exit 1
}

pgy_require_runnable_binary_here "native-nominal-layout-order" "$PGY" || exit 1

suffix=""
pgy_binary_expects_windows_paths "$PGY" && suffix=".exe"
printf '39\n16\n7\n10\n24\n2\n' >"$WORK_DIR/expected"

source_arg="$(pgy_path_for_compiler "$PGY" \
    "$ROOT_DIR/tests/self_hosted/fixtures/nominal_layout_order/after_use_main.pgy")"
for backend in $BACKENDS; do
    program="$WORK_DIR/after-use-$backend$suffix"
    (cd "$ROOT_DIR" && "$PGY" "$source_arg" --native-pipeline \
        "--backend=$backend" -o "$(pgy_path_for_compiler "$PGY" "$program")") \
        >"$WORK_DIR/after-use-$backend.out" 2>&1 || {
            cat "$WORK_DIR/after-use-$backend.out" >&2
            fail "$backend refused the later-declared layouts"
        }
    "$program" | tr -d '\r' >"$WORK_DIR/after-use-$backend.run"
    cmp -s "$WORK_DIR/expected" "$WORK_DIR/after-use-$backend.run" ||
        fail "$backend runtime output drifted"
done

refusals=0
for source_rel in \
    src/self_hosted/codegen/reject_fixture/cyclic_value_declarations.pgy \
    src/self_hosted/codegen/reject_fixture/cyclic_result_value_declaration.pgy \
    src/self_hosted/codegen/reject_fixture/cyclic_nested_option_result_value_declaration.pgy \
    tests/self_hosted/parity/fixture/nominal_array_value_cycle.pgy; do
    name="$(basename "$source_rel" .pgy)"
    for backend in $BACKENDS; do
        program="$WORK_DIR/$name-$backend$suffix"
        if (cd "$ROOT_DIR" && "$PGY" \
                "$(pgy_path_for_compiler "$PGY" "$ROOT_DIR/$source_rel")" \
                --native-pipeline "--backend=$backend" \
                -o "$(pgy_path_for_compiler "$PGY" "$program")") \
            >"$WORK_DIR/$name-$backend.out" 2>&1; then
            fail "$backend accepted the by-value cycle $name"
        fi
        grep -Fq 'cyclic by-value type declaration dependency' \
            "$WORK_DIR/$name-$backend.out" ||
            fail "$backend refused $name without the cycle diagnosis"
        [[ ! -e "$program" ]] ||
            fail "$backend published an artifact for $name"
        refusals=$((refusals + 1))
    done
done

echo "[native-nominal-layout-order] $BACKENDS: later-declared layouts run, $refusals by-value cycle refusals: PASS"
