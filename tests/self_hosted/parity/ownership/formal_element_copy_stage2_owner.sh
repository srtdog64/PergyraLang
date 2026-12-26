#!/usr/bin/env bash
set -Eeuo pipefail
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd -P)"
cd "$ROOT_DIR"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
source "$ROOT_DIR/tests/self_hosted/parity/semantic_owner_probe_owner.sh"
pgy_prepend_windows_runtime_paths
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
pgy_require_runnable_binary_here formal-element-copy-stage2 "$PGY"
mkdir -p .tmp/self_hosted
WORK="$(mktemp -d .tmp/self_hosted/formal-element-copy-stage2.XXXXXX)"
trap 'echo "formal-element-copy-stage2 failed: $WORK" >&2' ERR
F=tests/self_hosted/parity/fixture/formal_element_copy_stage2
O=tests/cases/inout_formal_element_store/struct_literal_field_then_set_copied_valid.pgy
source_path() {
    case "$1" in
        named) printf '%s\n' "$O";;
        named-renamed) printf '%s\n' "$F/renamed.pgy";;
        named-index1) printf '%s\n' "$F/index1.pgy";;
        *) printf '%s\n' "$F/$1.pgy";;
    esac
}
# Native admission is mandatory before running any source-inspection probe.
# Real native/target execution and strict LSan are in the separately required gate.
for name in named named-renamed named-index1 explicit explicit-renamed explicit-index1 foreign explicit-foreign; do
    src="$(source_path "$name")"
    for backend in c llvm; do
        if [[ "$backend" == c ]]; then flag=--emit-c; ext=c; else flag=--emit-llvm; ext=ll; fi
        timeout --signal=TERM --kill-after=2s 30 "$PGY" --native-pipeline "$src" "$flag" -o "$WORK/native-$name.$ext" \
            >"$WORK/native-$name-$backend.out" 2>"$WORK/native-$name-$backend.err"
        test -s "$WORK/native-$name.$ext"
    done
done
for backend in c llvm; do
    pgy_semantic_owner_probe_install "$ROOT_DIR" "$PGY" "$backend" formal-element-copy-stage1 "$WORK/$backend-facts.exe"
    pgy_semantic_owner_probe_install "$ROOT_DIR" "$PGY" "$backend" formal-element-copy-stage2-claim "$WORK/$backend-claim.exe"
    for name in named named-renamed named-index1 explicit explicit-renamed explicit-index1; do
        src="$(source_path "$name")"
        if [[ "$name" == named* ]]; then want=2; claim=2; else want=0; claim=3; fi
        timeout --signal=TERM --kill-after=2s 30 "$WORK/$backend-facts.exe" "$src" "$want" facts >"$WORK/$backend-$name-facts.out" 2>"$WORK/$backend-$name-facts.err"
        test ! -s "$WORK/$backend-$name-facts.err"
        if [[ "$want" == 2 ]]; then
            printf 'COPY_COUNT 1\nCOPY 4 6 0 9 10 5 7 5 6 -1 1 3 11 4 15\nEFFECTS 2 2\nNAMED 2 1\n' | cmp - "$WORK/$backend-$name-facts.out"
        else
            printf 'COPY_COUNT 0\n' | cmp - "$WORK/$backend-$name-facts.out"
        fi
        timeout --signal=TERM --kill-after=2s 30 "$WORK/$backend-claim.exe" "$src" "$claim" facts >"$WORK/$backend-$name-claim.out" 2>"$WORK/$backend-$name-claim.err"
        test ! -s "$WORK/$backend-$name-claim.err"
        printf 'CLAIM %s\n' "$claim" | cmp - "$WORK/$backend-$name-claim.out"
    done
    # Same-spelling foreign field: native admission and positive typed proof
    # before an independent in-memory field identity forgery.
    for mode in facts foreign-field; do
        timeout --signal=TERM --kill-after=2s 30 "$WORK/$backend-facts.exe" "$F/foreign.pgy" 2 "$mode" >"$WORK/$backend-foreign-$mode.out" 2>"$WORK/$backend-foreign-$mode.err"
        test ! -s "$WORK/$backend-foreign-$mode.err"
        {
            printf 'COPY_COUNT 1\nCOPY 7 9 0 12 13 7 7 5 6 -1 1 3 14 4 15\nEFFECTS 2 2\nNAMED 2 1\n'
            if [[ "$mode" == foreign-field ]]; then printf 'MUTATION_REJECTED foreign-field\n'; fi
        } | cmp - "$WORK/$backend-foreign-$mode.out"
    done
    timeout --signal=TERM --kill-after=2s 30 "$WORK/$backend-facts.exe" "$F/explicit-foreign.pgy" 0 facts >"$WORK/$backend-explicit-foreign-facts.out" 2>"$WORK/$backend-explicit-foreign-facts.err"
    test ! -s "$WORK/$backend-explicit-foreign-facts.err"
    printf 'COPY_COUNT 0\n' | cmp - "$WORK/$backend-explicit-foreign-facts.out"
    timeout --signal=TERM --kill-after=2s 30 "$WORK/$backend-claim.exe" "$F/explicit-foreign.pgy" 0 facts >"$WORK/$backend-explicit-foreign-claim.out" 2>"$WORK/$backend-explicit-foreign-claim.err"
    test ! -s "$WORK/$backend-explicit-foreign-claim.err"
    printf 'CLAIM_OUTSIDE\n' | cmp - "$WORK/$backend-explicit-foreign-claim.out"
    for mode in field constructor formal consumer mutation aux ordinal generation duplicate remove-all receipt tag literal call consumer-root stale-index-pair stale-index-remove-all wrong-binding graph-right multiplicity remove-clone duplicate-clone; do
        timeout --signal=TERM --kill-after=2s 30 "$WORK/$backend-facts.exe" "$O" 2 "$mode" >"$WORK/$backend-named-$mode.out" 2>"$WORK/$backend-named-$mode.err"
        test ! -s "$WORK/$backend-named-$mode.err"
        printf 'COPY_COUNT 1\nCOPY 4 6 0 9 10 5 7 5 6 -1 1 3 11 4 15\nEFFECTS 2 2\nNAMED 2 1\nMUTATION_REJECTED %s\n' "$mode" | cmp - "$WORK/$backend-named-$mode.out"
    done
    for mode in source-stale-index-pair source-wrong-abi source-wrong-formal source-foreign-field source-remove-clone source-wrong-order canonical-field canonical-marker canonical-index canonical-order; do
        timeout --signal=TERM --kill-after=2s 30 "$WORK/$backend-claim.exe" "$F/explicit.pgy" 3 "$mode" >"$WORK/$backend-explicit-$mode.out" 2>"$WORK/$backend-explicit-$mode.err"
        test ! -s "$WORK/$backend-explicit-$mode.err"
        printf 'CLAIM_MUTATION_REFUSED %s\n' "$mode" | cmp - "$WORK/$backend-explicit-$mode.out"
    done
done
echo "formal-element-copy-stage2: native-first source owner proofs pass; evidence=$WORK"
