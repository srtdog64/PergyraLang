#!/usr/bin/env bash
# Value/lifetime checks plus source admission; the observed inputs are never emitted.
set -Eeuo pipefail
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd -P)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
source "$ROOT_DIR/tests/self_hosted/parity/semantic_owner_probe_owner.sh"
pgy_prepend_windows_runtime_paths
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
LABEL=generic-instance-owned-actuals
pgy_require_runnable_binary_here "$LABEL" "$PGY"
mkdir -p "$ROOT_DIR/.tmp/self_hosted"
B="$(mktemp -d "$ROOT_DIR/.tmp/self_hosted/generic-owned-actuals.XXXXXX")"
fail() { echo "[$LABEL] $*; evidence=$B" >&2; exit 1; }
cd "$ROOT_DIR"
ALGORITHM=tests/self_hosted/parity/fixture/generic_instance_closure_probe.pgy
COPY=tests/self_hosted/parity/fixture/generic_instance_owned_actuals_probe.pgy
TUPLE=tests/self_hosted/parity/fixture/generic_tuple_borrowed_scalar_store_negative.pgy
PROBE=tests/self_hosted/fixtures/nominal_constructor_source_arity_probe.pgy
sha256sum "$PGY" "$ALGORITHM" "$COPY" "$TUPLE" "$PROBE" >"$B/input.sha256"
find src/self_hosted -name '*.pgy' -type f -print0 | sort -z | xargs -0 sha256sum >"$B/import.sha256"
printf '%s\n' 'PASS: ordered tuples, forwarding, same-instance recursion' \
    'PASS: constant recursive fixed point' 'PASS: constructor-growing recursion refused' \
    'PASS: missing, malformed and crossed identities refused' \
    'PASS: declaration epoch invariance' >"$B/algorithm-expected"
printf 'GENERIC OWNED ACTUALS PASS\n' >"$B/copy-expected"
for backend in c llvm; do
    for target in algorithm copy; do
        input="$ALGORITHM"; [[ "$target" != copy ]] || input="$COPY"
        timeout 120 "$PGY" --native-pipeline --opt=dev "--backend=$backend" "$input" \
            -o "$B/$backend-$target.exe" >"$B/$backend-$target.compile" 2>&1 || fail "$backend $target build refused"
        timeout 30 "$B/$backend-$target.exe" >"$B/$backend-$target.raw" 2>"$B/$backend-$target.err" || fail "$backend $target execution failed"
        test ! -s "$B/$backend-$target.err" || fail "$backend $target wrote stderr"
        tr -d '\r' <"$B/$backend-$target.raw" >"$B/$backend-$target.run"
        cmp "$B/$target-expected" "$B/$backend-$target.run" || fail "$backend $target value/lifetime oracle drift"
    done
    pgy_semantic_owner_probe_install "$ROOT_DIR" "$PGY" "$backend" \
        nominal-constructor-source-arity "$B/$backend-observer.exe" || fail "$backend observer build refused"
    for target in algorithm copy tuple; do
        input="$ALGORITHM"; [[ "$target" != copy ]] || input="$COPY"; [[ "$target" != tuple ]] || input="$TUPLE"
        timeout 60 "$B/$backend-observer.exe" "$input" diagnostic >"$B/$backend-$target.observe" 2>&1 || fail "$backend $target source observation failed"
        tr -d '\r' <"$B/$backend-$target.observe" >"$B/$backend-$target.normalized"
        if [[ "$target" == copy ]]; then
            grep -Fxq 'body_ok=false' "$B/$backend-$target.normalized" || fail "$backend dropped an unproved returned array"
            grep -Fxq 'body_diagnostic=borrow_boundary_escape' "$B/$backend-$target.normalized" || fail "$backend lost borrowed-text diagnostic"
            grep -Fq "boundary: owned_string_drop" "$B/$backend-$target.normalized" || fail "$backend lost exact owned_string_drop boundary"
        else
            # Both front ends admit the tuple push of a borrowed element under
            # the 2026-10-19 String landing decision: native C pushes a strdup
            # copy; the self-host general route still refuses the tuple's
            # Array<String> cleanup (no admitted ownership row).
            grep -Fxq 'body_ok=true' "$B/$backend-$target.normalized" || fail "$backend refused source $target"
        fi
    done
done
sha256sum --quiet -c "$B/input.sha256"
sha256sum --quiet -c "$B/import.sha256"
sha256sum "$B"/*.exe >"$B/binaries.sha256"
echo "[$LABEL] native C/LLVM tuple/cleanup values; source owner and copied tuple-push admission, unproved-returned-array drop refusal PASS; evidence=$B"
