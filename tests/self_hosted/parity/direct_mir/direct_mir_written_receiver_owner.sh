#!/usr/bin/env bash
# `inout self` of a class method: the method writes the caller's value, and a
# plain `self` is read-only. Native C and LLVM and the general C and LLVM
# routes print the same and refuse the same programs; the general routes run
# under ASan and LSan.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../../../.."
source tests/pgy_binary_path_helpers.sh
pgy_prepend_windows_runtime_paths
LABEL=direct-mir-written-receiver
CASES=tests/self_hosted/parity/fixture/written_receiver
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$PWD/bin/pgy}")"
pgy_require_runnable_binary_here "$LABEL" "$PGY" || exit 1
WORK=.tmp/self_hosted/written_receiver_native
rm -rf "$WORK"
mkdir -p "$WORK"
fail() { echo "[$LABEL] $*" >&2; exit 1; }
says() { sed -n "s,^// $2 ,,p" "$1" | tr -d '\r'; }

native() { # native FILE BACKEND
    local name backend="$2" prints reason status=0
    name="$(basename "$1" .pgy)"
    prints="$(says "$1" 'native prints')"
    [[ -n "$prints" ]] || prints="$(says "$1" prints)"
    reason="$(says "$1" 'native refuses')"
    "$PGY" "$1" --native-pipeline "--backend=$backend" -o "$WORK/$name-$backend.exe" \
        >"$WORK/$name-$backend.log" 2>&1 || status=$?
    if [[ -n "$reason" ]]; then
        [[ "$status" != 0 && ! -e "$WORK/$name-$backend.exe" ]] || fail "native $backend admitted $name"
        grep -Fq "$reason" "$WORK/$name-$backend.log" ||
            { tail -5 "$WORK/$name-$backend.log" >&2; fail "native $backend refused $name for another reason"; }
        return 0
    fi
    [[ "$status" == 0 ]] || { tail -5 "$WORK/$name-$backend.log" >&2; fail "native $backend refused $name"; }
    "$WORK/$name-$backend.exe" | tr -d '\r' >"$WORK/$name-$backend.out"
    printf '%s\n' "$prints" | tr '|' '\n' | cmp -s - "$WORK/$name-$backend.out" ||
        { cat "$WORK/$name-$backend.out" >&2; fail "native $backend printed other output for $name"; }
}

lanes=()
for backend in c llvm; do
    ( for path in "$CASES"/*.pgy; do native "$path" "$backend"; done ) &
    lanes+=("$!")
done
for lane in "${lanes[@]}"; do wait "$lane" || fail "a native case failed"; done
echo "[$LABEL] native C and LLVM print and refuse as marked"
exec bash tests/self_hosted/parity/direct_mir/direct_mir_ownership_cases.sh "$LABEL" "$CASES"
