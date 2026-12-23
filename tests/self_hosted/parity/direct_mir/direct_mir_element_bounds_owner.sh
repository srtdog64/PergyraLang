#!/usr/bin/env bash
# An index outside its collection stops the program whatever the element type:
# on the general C and LLVM routes, then on the default C route. All of them
# take the checked accessors of collection_bounds_owner.pgy.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../../../.."
CASES=tests/self_hosted/parity/fixture/element_bounds
WORK=.tmp/self_hosted/direct_mir_element_bounds
bash tests/self_hosted/parity/direct_mir/direct_mir_ownership_cases.sh \
    direct-mir-element-bounds tests/self_hosted/parity/fixture/element_bounds
source tests/pgy_binary_path_helpers.sh
pgy_prepend_windows_runtime_paths
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$PWD/bin/pgy-self-driver}")"
fail() { echo "[direct-mir-element-bounds] default C: $*" >&2; exit 1; }

ran=0
for path in "$CASES"/*.pgy; do
    name="${path##*/}"; name="${name%.pgy}"; out="$WORK/$name.default"
    stops="$(sed -n 's,^// stops ,,p' "$path" | tr -d '\r')"; ends=0
    [[ -z "$stops" ]] || ends=134
    "$DRIVER" --emit-c-artifact-verified "$path" "$out.c" >"$out.log" 2>&1 ||
        { tail -3 "$out.log" >&2; fail "refused $name"; }
    "${PGY_SELFHOST_CC:-gcc}" -std=c11 -g -fsanitize=address -D_POSIX_C_SOURCE=200809L -Isrc -Isrc/runtime -pthread \
        "$out.c" -o "$out.exe" -lm >"$out.build" 2>&1 || { cat "$out.build" >&2; fail "$name did not compile"; }
    status=0
    ASAN_OPTIONS=detect_leaks=0 "$out.exe" >"$out.raw" 2>"$out.err" || status=$?
    [[ "$status" == "$ends" ]] || { cat "$out.err" >&2; fail "$name ended with status $status, not $ends"; }
    [[ -z "$stops" ]] || grep -Fq "$stops" "$out.err" || { cat "$out.err" >&2; fail "$name stopped for another reason"; }
    tr -d '\r' <"$out.raw" | cmp -s "$WORK/$name.expected" - || { cat "$out.raw" >&2; fail "$name printed other output"; }
    ran=$((ran + 1))
done
echo "[direct-mir-element-bounds] $ran programs end the same way on the default C route: PASS"
