#!/usr/bin/env bash
# Installed-pair source/canonical AIR gate. No compiler build, target emission,
# target execution, machine-payload publication, or complete AIR closure claim.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd -P)"
cd "$ROOT"
source tests/pgy_binary_path_helpers.sh
pgy_prepend_windows_runtime_paths
LABEL=air-current-intent-installed
N="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT/bin/pgy}")"
D="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT/bin/pgy-self-driver}")"
for bin in "$N" "$D"; do pgy_require_runnable_binary_here "$LABEL" "$bin"; done
test -s "$D.machine-layer-manifest.json"
ORACLE=tests/self_hosted/parity/mir/air_current_intent_native_oracle.py
test "$(sha256sum "$ORACLE" | cut -d' ' -f1)" = 8ec5b2eabce7afb303beb1c1962a4a83b6ce615f9db298c4f8c0b327a4c6fc83
mkdir -p "$ROOT/.tmp/self_hosted"
W="$(mktemp -d "$ROOT/.tmp/self_hosted/air-current-intent-installed.XXXXXX")"
REL="${W#"$ROOT"/}"
echo "[$LABEL] evidence=$REL"
fail() { echo "[$LABEL] $*; evidence=$REL" >&2; exit 1; }
sha256sum "$N" "$D" "$D.machine-layer-manifest.json" "$ORACLE" | tee "$W/binaries.sha256"
digest() { sha256sum "$1" | cut -d' ' -f1; }
# The existing hosted shard is bounded to 30 minutes; this gate adds at most 3.
deadline=$((SECONDS + 180))
leg() {
    local label="$1" out="$2"; shift 2
    local rc=0 remaining=$((deadline - SECONDS))
    (( remaining > 0 )) || fail "aggregate 180-second gate budget expired before $label"
    (( remaining <= 60 )) || remaining=60
    printf '%q ' "$@" >"$W/$label.command"
    printf '\n' >>"$W/$label.command"
    timeout --signal=TERM --kill-after=5s "${remaining}s" "$@" >"$out" 2>"$W/$label.stderr" || rc=$?
    printf '%s\n' "$rc" >"$W/$label.status"
    echo "[$LABEL] $label status=$rc stdout=$(digest "$out") stderr=$(digest "$W/$label.stderr")"
    LEG_STATUS="$rc"
}
cat >"$W/cases" <<'CASES'
ordinary|examples/basic.pgy|281e0a3e01c6cf2cc58f2f09b0d9e89496eb12bd8c811ab835d753b893560262
domain|tests/cases/backend_compare/zone_minimal/main.pgy|a1269b7e4944e431297ebd3cd1ae1c260a373d27295bd3f8c549e82fe0cdb112
typed|tests/self_hosted/parity/fixture/intent_typed_outcome_compensation.pgy|1e9bcfb9707765b33a6d04412ecf13a817f9a41a338f56ce68d74adce2cea343
unsupported|tests/self_hosted/parity/fixture/intent_typed_outcome_execution.pgy|1326b063425fb5313265b42ebb487b0fe0e000fa35f23adcc1fb2c8e3670f3ea
no-step|tests/cases/backend_compare/intent_minimal/main.pgy|4537fec2a070d6dfd33415e7935d46f978416fbf50ad23daf43c6ee708abe92e
CASES
native_ok=1
while IFS='|' read -r label src pin; do
    [[ "$(digest "$src")" == "$pin" ]] || fail "$label fixture digest differs"
    sha256sum "$src" >>"$W/inputs.sha256"
    for mode in air mir; do
        flags=(--native-pipeline --air-json)
        [[ "$mode" != mir ]] || flags=(--test-native-mir-json-oracle)
        out="$W/$label.native.$mode.json"
        leg "$label.native.$mode" "$out" "$N" "${flags[@]}" "$src"
        if [[ "$LEG_STATUS" != 0 || ! -s "$out" ]]; then native_ok=0; fi
    done
done <"$W/cases"
[[ "$native_ok" == 1 ]] || fail 'native AIR/MIR admission failed; installed driver not run'
oracle_ok=1
while IFS='|' read -r label src pin; do
    leg "$label.native.oracle" "$W/$label.native.oracle.stdout" python3 -B "$ORACLE" \
        "$label" "$W/$label.native.air.json" "$W/$label.native.mir.json"
    if [[ "$LEG_STATUS" != 0 ]]; then oracle_ok=0; fi
done <"$W/cases"
[[ "$oracle_ok" == 1 ]] || fail 'native independent oracle failed; installed driver not run'
printf '%s\n' 'MIR intent projection requires participants and steps' >"$W/no-step.expected"
while IFS='|' read -r label src pin; do
    [[ "$(digest "$src")" == "$pin" ]] || fail "$label fixture changed after native oracle"
    for mode in plain replay; do
        flags=(--emit-mir-json-verified "$src")
        [[ "$mode" != replay ]] || flags+=(--verify-reuse)
        out="$REL/$label.$mode.mir.json"
        [[ ! -e "$out" ]] || fail "$label.$mode artifact path already exists"
        leg "$label.$mode" "$W/$label.$mode.stdout" "$D" "${flags[@]}" -o "$out"
        if [[ "$label" == no-step ]]; then
            [[ "$LEG_STATUS" == 1 && ! -e "$out" ]] || fail "$label.$mode lost exact refusal or published MIR"
            cat "$W/$label.$mode.stdout" "$W/$label.$mode.stderr" | tr -d '\r' >"$W/$label.$mode.diagnostic"
            cmp -s "$W/no-step.expected" "$W/$label.$mode.diagnostic" || fail "$label.$mode refusal changed"
        else
            [[ "$LEG_STATUS" == 0 && -s "$out" ]] || fail "$label.$mode canonical MIR unavailable"
            sha256sum "$out" | tee -a "$W/canonical.sha256"
        fi
    done
    [[ "$label" != no-step ]] || continue
    plain="$W/$label.plain.mir.json"
    cmp -s "$plain" "$W/$label.replay.mir.json" || fail "$label verify-reuse changed MIR"
    if [[ "$label" == typed ]]; then
        leg "$label.canonical.oracle" "$W/$label.canonical.oracle.stdout" python3 -B "$ORACLE" \
            "$label" "$W/$label.native.air.json" "$W/$label.native.mir.json" "$plain"
    else
        leg "$label.canonical.oracle" "$W/$label.canonical.oracle.stdout" python3 -B -c \
            'import json,sys; assert all(json.load(open(p, encoding="utf-8")).get("intent_execution") is None for p in sys.argv[1:])' \
            "$W/$label.native.mir.json" "$plain"
    fi
    [[ "$LEG_STATUS" == 0 ]] || fail "$label canonical intent oracle failed"
done <"$W/cases"
echo "[$LABEL] PASS: native AIR/MIR 10/10 + independent native oracle 5/5; canonical 4/4 + byte-identical reuse; no-step two exact refusals; no target execution or AIR attachment; evidence=$REL"
