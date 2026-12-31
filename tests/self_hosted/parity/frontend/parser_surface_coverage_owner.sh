#!/usr/bin/env bash
# Source surfaces native parses that the self-host parser used to refuse
# (surface_not_covered, expected_token, statement_head_unexpected_token) or
# printed differently from native's tree (ast_artifact_invalid downstream).
# For each construct in tests/self_hosted/fixtures/parser_surface/:
#
# - the installed driver's `pgy --ast` prints the tree native's
#   `--native-pipeline --ast` prints, byte for byte;
# - on default C and LLVM the program either runs with native's stdout and
#   exit code, or stops after the parser at the named refusal the row
#   expects; a row marked `run` must run on both backends, `run-c` on C;
# - its `_malformed` variant is refused by native at parse or lex, and the
#   default route refuses it with the same public code.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
pgy_prepend_windows_runtime_paths

LABEL="self-host-parser-surface-coverage"
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
WORK_REL=".tmp/self_hosted/parser_surface_coverage"
WORK_DIR="$ROOT_DIR/$WORK_REL"
FIXTURES="tests/self_hosted/fixtures/parser_surface"

fail() { echo "[$LABEL] $*" >&2; exit 1; }
pgy_require_runnable_binary_here "$LABEL" "$PGY" || exit 1
pgy_require_runnable_binary_here "$LABEL" "$DRIVER" || exit 1

rm -rf "$WORK_DIR"
mkdir -p "$WORK_DIR"

# construct:expectation. `run` runs equal to native on C and LLVM; `run-c`
# runs equal on C, and LLVM either runs equal or refuses after the parser;
# `run-llvm` is the same with the two targets exchanged;
# `refuse:CODE` refuses with CODE on both; `later` either runs equal or
# refuses after the parser on both.
ROWS=(
    pin_block:run
    parallel_arm_block:run
    select_statement:run
    match_guard:run-llvm
    zone_bind_participant:run-c
    imported_export:run
    slice_range:run
    map_literal:refuse:initializer_type_unresolved
    named_arguments:run
    tuple_literal:refuse:expression_native_pipeline_only
    unsafe_label:run
    lambda_return_type:refuse:expression_native_pipeline_only
    utf8_bom:run
    type_test:run
    role_include:run-c
    effect_relation_members:run-c
    use_stdlib:run
)

native_ast() {
    (cd "$ROOT_DIR" && "$PGY" --native-pipeline --ast "$1") >"$2" 2>&1
}

driver_ast() {
    (cd "$ROOT_DIR" && PGY_SELF_DRIVER_BIN="$DRIVER" "$PGY" --ast "$1") >"$2" 2>&1
}

compile() {
    local fixture="$1" leg="$2" out_rel="$3" format="${4:-text}"
    local flags=()
    case "$leg" in
        native-c) flags=(--native-pipeline --backend=c) ;;
        native-llvm) flags=(--native-pipeline --backend=llvm) ;;
        default-c) flags=(--backend=c) ;;
        default-llvm) flags=(--backend=llvm) ;;
        *) fail "unknown leg $leg" ;;
    esac
    (cd "$ROOT_DIR" && PGY_SELF_DRIVER_BIN="$DRIVER" \
        "$PGY" "$fixture" "${flags[@]}" --error-format="$format" -o "$out_rel") \
        >"$ROOT_DIR/$out_rel.log" 2>&1 </dev/null
}

run_binary() {
    local exe="$1" out="$2"
    set +e
    (cd "$ROOT_DIR" && timeout 20 "$exe") >"$out" 2>/dev/null </dev/null
    echo $?
    set -e
}

# Prints `equal` when the default leg runs with native's output and status,
# `refused:CODE` when it stops after the parser, and fails otherwise.
default_leg_outcome() {
    local name="$1" fixture="$2" be="$3" native_out="$4" native_status="$5"
    local out_rel="$WORK_REL/$name-default-$be.exe"
    local log="$ROOT_DIR/$out_rel.log"
    if compile "$fixture" "default-$be" "$out_rel"; then
        local status
        status="$(run_binary "$out_rel" "$WORK_DIR/$name-default-$be.out")"
        [[ "$status" == "$native_status" ]] ||
            fail "$name default-$be exited $status, native $native_status"
        cmp -s "$native_out" "$WORK_DIR/$name-default-$be.out" ||
            fail "$name default-$be printed other output than native"
        echo equal
        return
    fi
    [[ ! -e "$ROOT_DIR/$out_rel" ]] || fail "$name default-$be left a binary"
    if grep -Fxq "Stage: parse" "$log"; then
        cat "$log" >&2
        fail "$name default-$be still refuses at parse"
    fi
    local code
    code="$(grep -m1 '^Code: ' "$log" | cut -c7- || true)"
    [[ -n "$code" ]] || code="route"
    echo "refused:$code"
}

for row in "${ROWS[@]}"; do
    name="${row%%:*}"
    expect="${row#*:}"
    fixture="$FIXTURES/$name.pgy"
    [[ -f "$ROOT_DIR/$fixture" ]] || fail "missing fixture $fixture"

    native_ast "$fixture" "$WORK_DIR/$name.native.ast" ||
        fail "native refused to print the tree of $fixture"
    driver_ast "$fixture" "$WORK_DIR/$name.driver.ast" || {
        cat "$WORK_DIR/$name.driver.ast" >&2
        fail "the installed driver refused to parse $fixture"
    }
    if ! cmp -s <(tr -d '\r' <"$WORK_DIR/$name.native.ast") \
        <(tr -d '\r' <"$WORK_DIR/$name.driver.ast"); then
        diff <(tr -d '\r' <"$WORK_DIR/$name.native.ast") \
            <(tr -d '\r' <"$WORK_DIR/$name.driver.ast") | head -20 >&2 || true
        fail "the installed driver's tree of $fixture differs from native's"
    fi

    for be in c llvm; do
        out_rel="$WORK_REL/$name-native-$be.exe"
        compile "$fixture" "native-$be" "$out_rel" ||
            { cat "$ROOT_DIR/$out_rel.log" >&2; fail "native-$be refused $fixture"; }
        native_status="$(run_binary "$out_rel" "$WORK_DIR/$name-native-$be.out")"
        outcome="$(default_leg_outcome "$name" "$fixture" "$be" \
            "$WORK_DIR/$name-native-$be.out" "$native_status")"
        case "$expect" in
            run) [[ "$outcome" == equal ]] ||
                { head -c 16384 "$ROOT_DIR/$WORK_REL/$name-default-$be.exe.log" >&2; printf '\n' >&2; fail "$name default-$be: $outcome, expected to run equal to native"; } ;;
            run-c) [[ "$be" != c || "$outcome" == equal ]] ||
                { head -c 16384 "$ROOT_DIR/$WORK_REL/$name-default-$be.exe.log" >&2; printf '\n' >&2; fail "$name default-c: $outcome, expected to run equal to native"; } ;;
            run-llvm) [[ "$be" != llvm || "$outcome" == equal ]] ||
                { head -c 16384 "$ROOT_DIR/$WORK_REL/$name-default-$be.exe.log" >&2; printf '\n' >&2; fail "$name default-llvm: $outcome, expected to run equal to native"; } ;;
            refuse:*) [[ "$outcome" == "refused:${expect#refuse:}" ]] ||
                { head -c 16384 "$ROOT_DIR/$WORK_REL/$name-default-$be.exe.log" >&2; printf '\n' >&2; fail "$name default-$be: $outcome, expected refused:${expect#refuse:}"; } ;;
            later) ;;
            *) fail "unknown expectation $expect" ;;
        esac
    done

    malformed_count=0
    for malformed in "$ROOT_DIR/$FIXTURES/${name}"*_malformed.pgy; do
        [[ -f "$malformed" ]] || continue
        malformed_count=$((malformed_count + 1))
        rel="$FIXTURES/$(basename "$malformed")"
        base="$(basename "$malformed" .pgy)"
        if native_ast "$rel" "$WORK_DIR/$base.native.ast"; then
            fail "native accepted $rel"
        fi
        native_code="$(grep -m1 -o 'PGY_\(PARSE\|LEX\)_[A-Z_]*' "$WORK_DIR/$base.native.ast" || true)"
        [[ -n "$native_code" ]] || fail "native refused $rel without a parse or lex code"
        out_rel="$WORK_REL/$base-default-c.exe"
        if compile "$rel" default-c "$out_rel" json; then
            fail "default-c accepted $rel"
        fi
        [[ ! -e "$ROOT_DIR/$out_rel" ]] || fail "default-c left a binary for $rel"
        grep -Fq "\"code\":\"$native_code\"" "$ROOT_DIR/$out_rel.log" || {
            cat "$ROOT_DIR/$out_rel.log" >&2
            fail "default-c refused $rel without native's code $native_code"
        }
    done
    [[ "$malformed_count" -gt 0 ]] || fail "no malformed variant for $name"
done

echo "[$LABEL] ${#ROWS[@]} constructs parse to native's tree on the installed driver, run equal to native or stop at their named later refusal on C and LLVM, and their malformed variants keep native's parse code: PASS"
