#!/usr/bin/env bash
# Private actual gate for the production source-capture/canonical intent slice.
# No AIR backend-attachment or full AIR verification claim.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
cd "$ROOT"
source tests/pgy_binary_path_helpers.sh
pgy_prepend_windows_runtime_paths
N="$(pgy_select_optional_exe_binary "${PGY_BIN:?native seed required}")"
B="$(pgy_select_optional_exe_binary "${PGY_AIR_BASE_DRIVER:?exact prior driver required}")"
D="$(pgy_select_optional_exe_binary "${PGY_AIR_NEXT_DRIVER:?exact candidate driver required}")"
Q="$(pgy_select_optional_exe_binary "${PGY_AIR_PROBE:?exact actual native probe required}")"
for bin in "$N" "$B" "$D" "$Q"; do pgy_require_runnable_binary_here air-current-source "$bin"; done
test "$(sha256sum "$N" | cut -d' ' -f1)" = "${PGY_AIR_NATIVE_SHA:?seed SHA required}"
test "$(sha256sum "$B" | cut -d' ' -f1)" = "${PGY_AIR_BASE_SHA:?prior SHA required}"
test "$(sha256sum "$D" | cut -d' ' -f1)" = "${PGY_AIR_NEXT_SHA:?candidate SHA required}"
test "$(sha256sum "$Q" | cut -d' ' -f1)" = "${PGY_AIR_PROBE_SHA:?probe SHA required}"
mkdir -p .tmp/self_hosted
W="$(mktemp -d .tmp/self_hosted/air-current-source.XXXXXX)"
echo "air-current-source evidence=$W"
sha256sum "$N" "$B" "$D" "$Q" >"$W/binaries.sha256"
leg() {
    local label="$1" artifact="$2"; shift 2
    local status=0
    "$@" -o "$artifact" >"$W/$label.stdout" 2>"$W/$label.stderr" || status=$?
    printf '%s\n' "$status" >"$W/$label.status"
    if [[ "$status" == 0 ]]; then test -s "$artifact"; else test ! -e "$artifact"; fi
}
same() {
    local old="$1" next="$2" a="$3" b="$4"
    cmp "$W/$old.status" "$W/$next.status"
    if [[ "$(cat "$W/$old.status")" == 0 ]]; then cmp "$a" "$b"; fi
    cmp "$W/$old.stdout" "$W/$next.stdout"
    cmp "$W/$old.stderr" "$W/$next.stderr"
}
cat >"$W/cases" <<'CASES'
ordinary|examples/basic.pgy|281e0a3e01c6cf2cc58f2f09b0d9e89496eb12bd8c811ab835d753b893560262|1|0|0
domain|tests/cases/backend_compare/zone_minimal/main.pgy|a1269b7e4944e431297ebd3cd1ae1c260a373d27295bd3f8c549e82fe0cdb112|1|0|0
typed|tests/self_hosted/parity/fixture/intent_typed_outcome_compensation.pgy|1e9bcfb9707765b33a6d04412ecf13a817f9a41a338f56ce68d74adce2cea343|2|2|3
unsupported|tests/self_hosted/parity/fixture/intent_typed_outcome_execution.pgy|1326b063425fb5313265b42ebb487b0fe0e000fa35f23adcc1fb2c8e3670f3ea|3|0|0
no-step|tests/cases/backend_compare/intent_minimal/main.pgy|4537fec2a070d6dfd33415e7935d46f978416fbf50ad23daf43c6ee708abe92e|3|0|0
CASES
while IFS='|' read -r label src pin scope steps terminals; do
    test "$(sha256sum "$src" | cut -d' ' -f1)" = "$pin"
    sha256sum "$src" >>"$W/inputs.sha256"
    for mode in air mir; do
        flags=(--native-pipeline --air-json)
        [[ "$mode" == mir ]] && flags=(--test-native-mir-json-oracle)
        status=0
        "$N" "${flags[@]}" "$src" >"$W/$label.native.$mode.json" 2>"$W/$label.native.$mode.stderr" || status=$?
        printf '%s\n' "$status" >"$W/$label.native.$mode.status"
        test "$status" = 0
    done
    python3 tests/self_hosted/parity/mir/air_current_intent_native_oracle.py "$label" "$W/$label.native.air.json" "$W/$label.native.mir.json"
done <"$W/cases"
while IFS='|' read -r label src pin scope steps terminals; do
    test "$(sha256sum "$src" | cut -d' ' -f1)" = "$pin"
    status=0
    "$Q" "$src" "$scope" "$steps" "$terminals" >"$W/$label.probe.stdout" 2>"$W/$label.probe.stderr" || status=$?
    printf '%s\n' "$status" >"$W/$label.probe.status"
    test ! -s "$W/$label.probe.stderr"
    if [[ "$label" == no-step ]]; then
        test "$status" = 1
        python3 -c 'import pathlib,sys; assert pathlib.Path(sys.argv[1]).read_bytes() in (b"MIR intent projection requires participants and steps\n",b"MIR intent projection requires participants and steps\r\n")' "$W/$label.probe.stdout"
    else
        test "$status" = 0
        python3 -c 'import pathlib,sys; e=("AIR CURRENT INTENT STATUS %s STEPS %s TERMINALS %s PASS\n"%tuple(sys.argv[2:])).encode(); assert pathlib.Path(sys.argv[1]).read_bytes() in (e,e.replace(b"\n",b"\r\n"))' "$W/$label.probe.stdout" "$scope" "$steps" "$terminals"
    fi
done <"$W/cases"
while IFS='|' read -r label src pin scope steps terminals; do
    [[ "$label" == no-step ]] && continue
    test "$(sha256sum "$src" | cut -d' ' -f1)" = "$pin"
    "$B" --emit-mir-json-verified "$src" -o "$W/$label.base.mir.json"
    "$D" --emit-mir-json-verified "$src" -o "$W/$label.next.mir.json"
    "$D" --emit-mir-json-verified "$src" --verify-reuse -o "$W/$label.replay.mir.json"
    cmp "$W/$label.base.mir.json" "$W/$label.next.mir.json"
    cmp "$W/$label.next.mir.json" "$W/$label.replay.mir.json"
    if [[ "$scope" == 2 ]]; then
        python3 tests/self_hosted/parity/mir/air_current_intent_native_oracle.py "$label" "$W/$label.native.air.json" "$W/$label.native.mir.json" "$W/$label.next.mir.json"
    fi
    for target in c llvm; do
        for origin in native self; do
            input="$W/$label.native.mir.json"
            [[ "$origin" == self ]] && input="$W/$label.next.mir.json"
            stem="$label.$target.$origin"
            leg "$stem.base" "$W/$stem.base.out" "$B" "--mir-json-backend=$target" "$input"
            leg "$stem.next" "$W/$stem.next.out" "$D" "--mir-json-backend=$target" "$input"
            leg "$stem.replay" "$W/$stem.replay.out" "$D" "--mir-json-backend=$target" "$input" --verify-reuse
            same "$stem.base" "$stem.next" "$W/$stem.base.out" "$W/$stem.next.out"
            same "$stem.next" "$stem.replay" "$W/$stem.next.out" "$W/$stem.replay.out"
            if [[ "$label" == ordinary && "$origin" == self ]]; then test "$(cat "$W/$stem.next.status")" == 0; fi
        done
        flag=--emit-c
        [[ "$target" == llvm ]] && flag=--emit-llvm
        leg "$label.$target.source.base" "$W/$label.$target.source.base.out" env PGY_SELF_DRIVER_BIN="$B" "$N" "$src" "$flag"
        leg "$label.$target.source.next" "$W/$label.$target.source.next.out" env PGY_SELF_DRIVER_BIN="$D" "$N" "$src" "$flag"
        same "$label.$target.source.base" "$label.$target.source.next" "$W/$label.$target.source.base.out" "$W/$label.$target.source.next.out"
        if [[ "$label" == ordinary ]]; then test "$(cat "$W/$label.$target.source.next.status")" == 0; fi
    done
done <"$W/cases"
echo "AIR current intent source/canonical slice PASS; machine publication connection remains unimplemented"
