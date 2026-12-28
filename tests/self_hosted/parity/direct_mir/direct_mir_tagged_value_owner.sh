#!/usr/bin/env bash
# `Option<T>` and `Result<T, E>` whose layout no compiler ABI row fixes are
# tagged values with two variants, laid out like a declared enum
# (direct_mir_scalar_program_tagged_wrapper_type_owner.pgy). The right side of
# `??` runs only when the option is empty. A MIR row that disagrees with the
# type it names is refused on both routes.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../../../.."
bash tests/self_hosted/parity/direct_mir/direct_mir_forged_cases.sh \
    direct-mir-tagged-value tests/self_hosted/parity/fixture/tagged_value \
    tests/self_hosted/parity/direct_mir/direct_mir_tagged_value_forged.py

# The source entrypoints must use the same selection and lifetime plan
# as the two sanitized MIR projections.
source tests/pgy_binary_path_helpers.sh
pgy_prepend_windows_runtime_paths
driver="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$PWD/bin/pgy-self-driver}")"
work=.tmp/self_hosted/direct_mir_tagged_value
for name in fallback_cell_{none,some,loop,effects,borrow} \
            fallback_concat_{left_none,left_some,both,borrow} fallback_observe_loop fallback_let_then_{some,none} \
            character_return_push borrowed_option_return; do
    path="tests/self_hosted/parity/fixture/tagged_value/$name.pgy"
    "$driver" --emit-c-artifact-verified "$path" "$work/$name.source.c"
    "$driver" --emit-source-llvm-ir-verified "$path" -o "$work/$name.source.llvm"
    for backend in c llvm; do
        cmp "$work/$name.$backend" "$work/$name.source.$backend" ||
            { echo "$backend: $name lost its verified fallback plan" >&2; exit 1; }
    done
done
echo "[direct-mir-tagged-value] call and observer fallbacks agree across source and MIR on C and LLVM: PASS"
