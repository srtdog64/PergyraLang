#!/usr/bin/env bash
# Readonly borrowed sequences at their boundaries on the default routes
# (code borrow_boundary_escape, owned by the self-host collection ownership
# checker). Each admitted program below stands for one class of programs
# native admits that the default routes used to refuse:
# - a String element kept past its Array owner is copied where it crosses
#   (decision 2026-10-22_string_crossing_copied_where_it_crosses), and a
#   builtin Clone of the element reads it in place;
# - an element release reaches a loan's read only along a path: not out of a
#   block that returns, not into another branch of one if, and not round a
#   loop past a break;
# - a copy into a holder the first analysis cannot follow, landed where it
#   is copied, is a fresh value in the next analysis (decisions 2026-10-20
#   and 2026-10-21 rule 3);
# - a Clone of a String-valued map is a fresh backing for its MapGet loans
#   (decision 2026-10-24_hashmap_clone_is_deep).
# BOTH programs must compile on default C and LLVM and print what native
# prints, and their verified MIR's C and LLVM artifacts must run under
# AddressSanitizer (LLVM at -O0) with the same output. C_ONLY programs must
# compile on default C and print what native prints, and their default C
# artifact must run under AddressSanitizer with the same output; their
# landing has no direct-MIR copy yet (a landed initializer's record clone
# row, a map Clone), which refuses them on the LLVM route at code
# generation, not here. Each refused fixture under
# tests/self_hosted/fixtures/borrow_boundary/ is a use after free the
# checker keeps refusing, and each DEFAULT_REFUSED program is a use after
# free once a looser rule here admits it as written (an element in an Option
# payload; a defer cleanup after the binding was kept or returned, where
# native passes a copy; a Slice view of a local returned through a call that
# lends it): both default routes refuse each and leave no binary.
set -euo pipefail

unset PGY_NATIVE_PIPELINE

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
source "$ROOT_DIR/tests/self_hosted/parity/linked_runtime_compile_profile_owner.sh"
pgy_selfhost_select_linked_runtime_compile_profile
pgy_prepend_windows_runtime_paths

LABEL="borrow-boundary-class"
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
CC="${PGY_SELFHOST_CC:-gcc}"
CLANG="${PGY_SELFHOST_CLANG:-clang}"
FIXTURE_REL="tests/self_hosted/fixtures/borrow_boundary"
WORK_REL=".tmp/self_hosted/borrow_boundary_class"
WORK_DIR="$ROOT_DIR/$WORK_REL"
CASES="tests/cases/function_param_flow_summary"

fail() { echo "[$LABEL] $*" >&2; exit 1; }
pgy_require_runnable_binary_here "$LABEL" "$PGY" || exit 1
pgy_require_runnable_binary_here "$LABEL" "$DRIVER" || exit 1
command -v "$CC" >/dev/null 2>&1 || fail "missing C compiler: $CC"
command -v "$CLANG" >/dev/null 2>&1 || fail "missing LLVM compiler: $CLANG"

rm -rf "$WORK_DIR"
mkdir -p "$WORK_DIR"
runtime_object="$WORK_DIR/pgy-runtime-lib-asan.o"
"$CLANG" "${PGY_SELFHOST_RUNTIME_C_COMPILE_FLAGS[@]}" -g -fsanitize=address \
    -I"$ROOT_DIR/src" -I"$ROOT_DIR/src/runtime" \
    -c "$ROOT_DIR/src/runtime/pgy_runtime_lib.c" -o "$runtime_object" \
    >"$WORK_DIR/runtime.out" 2>"$WORK_DIR/runtime.err" || {
        cat "$WORK_DIR/runtime.err" >&2; fail "ASan runtime object did not compile"; }

BOTH=(
    "$CASES/array_result_local_owned_element_constructor_landed_valid.pgy"
    "$CASES/array_result_owned_element_local_return_landed_valid.pgy"
    "$CASES/array_result_owned_element_map_value_copy_valid.pgy"
    "$CASES/array_result_local_owned_element_container_copy_landing_valid.pgy"
    "$CASES/string_element_clone_after_drop_valid.pgy"
    tests/cases/inout_call_string_loan/early_return_branch_valid.pgy
    tests/cases/inout_call_string_loan/else_branch_read_valid.pgy
    tests/cases/inout_call_string_loan/loop_call_then_break_valid.pgy
)
C_ONLY=(
    "$CASES/local_let_alias_grown_landed_valid.pgy"
    "$CASES/by_value_getter_two_lends_grown_landed_valid.pgy"
    "$CASES/local_constructor_alias_grown_landed_valid.pgy"
    tests/cases/backend_compare/map_clone_deep/main.pgy
)
DEFAULT_REFUSED=(
    "$CASES/array_result_owned_element_option_some_invalid.pgy"
    "$CASES/defer_array_drop_return_keep_copied_valid.pgy"
    "$CASES/defer_own_handoff_cleanup_kept_copied_valid.pgy"
    "$CASES/slice_view_ref_return_invalid.pgy"
)

# native_expected REL NAME: the native C output and exit status.
native_expected() {
    local rel="$1" name="$2"
    (cd "$ROOT_DIR" && "$PGY" "$rel" --native-pipeline --backend=c -o "$WORK_REL/$name.native.exe") \
        >"$WORK_DIR/$name.native.out" 2>&1 ||
        { cat "$WORK_DIR/$name.native.out" >&2; fail "$name: native compile failed"; }
    set +e
    "$WORK_DIR/$name.native.exe" </dev/null 2>/dev/null | tr -d '\r' >"$WORK_DIR/$name.expected"
    expected_rc=${PIPESTATUS[0]}
    set -e
    [[ -s "$WORK_DIR/$name.expected" ]] || fail "$name: native printed nothing"
}

# default_route NAME REL BACKEND: compile on the default route, run, compare.
default_route() {
    local name="$1" rel="$2" backend="$3" rc
    (cd "$ROOT_DIR" && PGY_SELF_DRIVER_BIN="$DRIVER" "$PGY" "$rel" --backend=$backend \
        -o "$WORK_REL/$name.default-$backend.exe") >"$WORK_DIR/$name.default-$backend.out" 2>&1 ||
        { tail -20 "$WORK_DIR/$name.default-$backend.out" >&2; fail "$name: default $backend refused"; }
    set +e
    "$WORK_DIR/$name.default-$backend.exe" </dev/null 2>/dev/null | tr -d '\r' >"$WORK_DIR/$name.default-$backend.run"
    rc=${PIPESTATUS[0]}
    set -e
    [[ "$rc" == "$expected_rc" ]] || fail "$name: default $backend exit $rc, native $expected_rc"
    cmp -s "$WORK_DIR/$name.expected" "$WORK_DIR/$name.default-$backend.run" || {
        diff "$WORK_DIR/$name.expected" "$WORK_DIR/$name.default-$backend.run" >&2 || true
        fail "$name: default $backend output differs from native"; }
}

# asan_run NAME LEG BIN: run BIN under ASan; no invalid access, native output.
asan_run() {
    local name="$1" leg="$2" bin="$3" rc
    set +e
    ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 "$bin" </dev/null 2>"$WORK_DIR/$name.$leg.asan.err" |
        tr -d '\r' >"$WORK_DIR/$name.$leg.asan.run"
    rc=${PIPESTATUS[0]}
    set -e
    if grep -Eq 'ERROR: AddressSanitizer|runtime error' "$WORK_DIR/$name.$leg.asan.err"; then
        cat "$WORK_DIR/$name.$leg.asan.err" >&2; fail "$name: $leg reads or frees invalid memory"
    fi
    [[ "$rc" == "$expected_rc" ]] || { cat "$WORK_DIR/$name.$leg.asan.err" >&2
        fail "$name: $leg exit $rc under ASan, native $expected_rc"; }
    cmp -s "$WORK_DIR/$name.expected" "$WORK_DIR/$name.$leg.asan.run" || {
        diff "$WORK_DIR/$name.expected" "$WORK_DIR/$name.$leg.asan.run" >&2 || true
        fail "$name: $leg output under ASan differs from native"; }
}

compile_c_asan() {
    local name="$1" source="$2" bin="$3"
    "$CC" -x c -std=c11 -g -O0 -fsanitize=address,undefined -fno-omit-frame-pointer \
        -I"$ROOT_DIR/src" -I"$ROOT_DIR/src/runtime" -pthread "$source" -lm \
        -o "$bin" 2>"$WORK_DIR/$name.c.compile.err" ||
        { cat "$WORK_DIR/$name.c.compile.err" >&2; fail "$name: C artifact did not compile"; }
}

admitted=0
for rel in "${BOTH[@]}"; do
    name="$(basename "$(dirname "$rel")")_$(basename "$rel" .pgy)"
    [[ -f "$ROOT_DIR/$rel" ]] || fail "missing admitted program $rel"
    native_expected "$rel" "$name"
    default_route "$name" "$rel" c
    default_route "$name" "$rel" llvm
    (cd "$ROOT_DIR" && "$DRIVER" --emit-mir-json-verified "$rel" -o "$WORK_REL/$name.mir.json") \
        >"$WORK_DIR/$name.producer.out" 2>&1 ||
        { tail -20 "$WORK_DIR/$name.producer.out" >&2; fail "$name: MIR production failed"; }
    for backend in c llvm; do
        artifact="$WORK_REL/$name.$backend"
        (cd "$ROOT_DIR" && "$DRIVER" "--mir-json-backend=$backend" "$WORK_REL/$name.mir.json" -o "$artifact") \
            >"$WORK_DIR/$name.$backend.out" 2>&1 ||
            { tail -20 "$WORK_DIR/$name.$backend.out" >&2; fail "$name: $backend emission refused"; }
        bin="$WORK_DIR/$name-$backend.asan.exe"
        if [[ "$backend" == c ]]; then
            compile_c_asan "$name" "$ROOT_DIR/$artifact" "$bin"
        else
            # Instrument every emitted definition, as the four-leg memory check does.
            sed -E 's/^(define [^{]*\))([^{]*)\{[[:space:]]*$/\1\2 sanitize_address {/' \
                "$ROOT_DIR/$artifact" >"$WORK_DIR/$name.asan.ll"
            "$CLANG" -g -O0 -fsanitize=address -x ir "$WORK_DIR/$name.asan.ll" -x none "$runtime_object" \
                -pthread -lm -o "$bin" 2>"$WORK_DIR/$name.llvm.compile.err" ||
                { cat "$WORK_DIR/$name.llvm.compile.err" >&2; fail "$name: LLVM artifact did not compile"; }
        fi
        asan_run "$name" "mir-$backend" "$bin"
    done
    admitted=$((admitted + 1))
done
for rel in "${C_ONLY[@]}"; do
    name="$(basename "$(dirname "$rel")")_$(basename "$rel" .pgy)"
    [[ -f "$ROOT_DIR/$rel" ]] || fail "missing admitted program $rel"
    native_expected "$rel" "$name"
    default_route "$name" "$rel" c
    (cd "$ROOT_DIR" && PGY_SELF_DRIVER_BIN="$DRIVER" "$PGY" "$rel" --backend=c --emit-c \
        -o "$WORK_REL/$name.default.c") >"$WORK_DIR/$name.default-c-emit.out" 2>&1 ||
        { tail -20 "$WORK_DIR/$name.default-c-emit.out" >&2; fail "$name: default C emission refused"; }
    compile_c_asan "$name" "$ROOT_DIR/$WORK_REL/$name.default.c" "$WORK_DIR/$name-default-c.asan.exe"
    asan_run "$name" default-c "$WORK_DIR/$name-default-c.asan.exe"
    admitted=$((admitted + 1))
done

refused=0
for rel in "$ROOT_DIR/$FIXTURE_REL"/*_refused.pgy "${DEFAULT_REFUSED[@]}"; do
    rel="${rel#"$ROOT_DIR/"}"
    name="$(basename "$(dirname "$rel")")_$(basename "$rel" .pgy)"
    [[ -f "$ROOT_DIR/$rel" ]] || fail "missing refused program $rel"
    for backend in c llvm; do
        out_rel="$WORK_REL/$name.default-$backend.exe"
        if (cd "$ROOT_DIR" && PGY_SELF_DRIVER_BIN="$DRIVER" "$PGY" "$rel" --backend=$backend -o "$out_rel") \
            >"$WORK_DIR/$name.default-$backend.out" 2>&1; then
            fail "$name: default $backend admitted it"
        fi
        [[ ! -e "$ROOT_DIR/$out_rel" ]] || fail "$name: default $backend left a binary"
        grep -Fq "Code: borrow_boundary_escape" "$WORK_DIR/$name.default-$backend.out" ||
            { tail -20 "$WORK_DIR/$name.default-$backend.out" >&2
              fail "$name: default $backend refused it without borrow_boundary_escape"; }
    done
    refused=$((refused + 1))
done
[[ "$refused" -gt 0 ]] || fail "no refused fixture"
echo "[$LABEL] PASS: $admitted admitted programs equal to native on the default routes and under ASan (${#BOTH[@]} on C and LLVM through verified MIR at LLVM -O0, ${#C_ONLY[@]} on default C); $refused refused programs refused on both default routes"
