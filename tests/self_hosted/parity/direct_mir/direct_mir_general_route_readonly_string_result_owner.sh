#!/usr/bin/env bash
# A routine with a readonly ref String formal may return a String on the
# general route. The caller frees its own argument, so the result must never
# be that loan: owned_result_lifetime_owner.pgy copies each return that lends
# the formal (or a literal beside it), and refuses by name a return it cannot
# prove, such as a local or member that may name the formal.
# Each positive program prints native's stdout on the general emitter's C and
# LLVM under ASan with leak detection; each negative is refused with the
# routine named and no program written.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
pgy_prepend_windows_runtime_paths

LABEL="direct-mir-general-route-readonly-string-result"
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
WORK_REL=".tmp/self_hosted/direct_mir_general_route_readonly_string_result"
WORK_DIR="$ROOT_DIR/$WORK_REL"
CC="${PGY_SELFHOST_CC:-gcc}"; CLANG="${PGY_SELFHOST_CLANG:-clang}"

fail() { echo "[$LABEL] $*" >&2; exit 1; }
pgy_require_runnable_binary_here "$LABEL" "$PGY" || exit 1
pgy_require_runnable_binary_here "$LABEL" "$DRIVER" || exit 1

rm -rf "$WORK_DIR"
mkdir -p "$WORK_DIR"
CASES="$ROOT_DIR/tests/cases/function_param_flow_summary"
cp "$CASES/physical_return_default_string_valid.pgy" "$WORK_DIR/formal_returned.pgy"
cp "$CASES/result_frame_formal_return_landed_valid.pgy" "$WORK_DIR/formal_returned_into_record.pgy"
cp "$CASES/physical_call_alias_inout_valid.pgy" "$WORK_DIR/formal_returned_beside_inout.pgy"
cp "$CASES/nested_call_independent_result_valid.pgy" "$WORK_DIR/literal_returned.pgy"
cp "$CASES/callee_alias_branch_return_record_landed_valid.pgy" "$WORK_DIR/local_may_name_formal.pgy"

# One exit lends the formal and one returns a literal; both are copied.
cat >"$WORK_DIR/formal_or_literal.pgy" <<'PGY'
func Pick(ref text: String, wanted: Bool) -> String {
    if wanted { return text; }
    return "none";
}

func Main() -> Void {
    let text = Concat("heap", " text");
    Log(Pick(text, true));
    Log(Pick(text, false));
    Log(text);
}
PGY

# The returned local is bound to the formal; no proof copies it.
cat >"$WORK_DIR/local_bound_to_formal.pgy" <<'PGY'
func Keep(ref text: String) -> String {
    let alias = text;
    return alias;
}

func Main() -> Void {
    let text = Concat("heap", " text");
    Log(Keep(text));
}
PGY

"$CLANG" -DPGY_LLVM_ENABLED -I"$ROOT_DIR/src" -I"$ROOT_DIR/src/runtime" \
    -c "$ROOT_DIR/src/runtime/pgy_runtime_lib.c" -o "$WORK_DIR/runtime.o" 2>/dev/null ||
    fail "runtime object did not compile"

# native_stdout NAME: native C and LLVM print one stdout, kept as NAME-native.out.
native_stdout() {
    local name="$1" leg
    for leg in c llvm; do
        (cd "$ROOT_DIR" && "$PGY" "$WORK_REL/$name.pgy" --native-pipeline --backend=$leg \
            -o "$WORK_REL/$name-native-$leg.exe") >"$WORK_DIR/$name-native-$leg.log" 2>&1 ||
            fail "native $leg did not compile $name"
        "$WORK_DIR/$name-native-$leg.exe" </dev/null | tr -d '\r' >"$WORK_DIR/$name-native-$leg.out" ||
            fail "native $leg $name failed"
    done
    cmp -s "$WORK_DIR/$name-native-c.out" "$WORK_DIR/$name-native-llvm.out" || fail "native C and LLVM differ on $name"
    cp "$WORK_DIR/$name-native-c.out" "$WORK_DIR/$name-native.out"
}

# expect_same NAME: both general legs print native's stdout under ASan with
# leak detection, and leak nothing.
expect_same() {
    local name="$1" run status
    native_stdout "$name"
    (cd "$ROOT_DIR" && "$DRIVER" --emit-mir-json-verified "$WORK_REL/$name.pgy" -o "$WORK_REL/$name.mir.json" &&
        "$DRIVER" --mir-json-backend=c "$WORK_REL/$name.mir.json" -o "$WORK_REL/$name-direct.c" &&
        "$DRIVER" --mir-json-backend=llvm "$WORK_REL/$name.mir.json" -o "$WORK_REL/$name-direct.ll") \
        >"$WORK_DIR/$name-direct.log" 2>&1 || { cat "$WORK_DIR/$name-direct.log" >&2; fail "general route did not emit $name"; }
    ! grep -Fq 'CODEGEN ERROR' "$WORK_DIR/$name-direct.c" "$WORK_DIR/$name-direct.ll" || fail "general route refused $name"
    (cd "$ROOT_DIR" && "$CC" -x c -std=c11 -O0 -g -fsanitize=address -fno-omit-frame-pointer \
        -D_POSIX_C_SOURCE=200809L -Isrc -Isrc/runtime -pthread "$WORK_REL/$name-direct.c" \
        -o "$WORK_REL/$name-c-asan.exe" -lm) >"$WORK_DIR/$name-c-asan.compile.log" 2>&1 ||
        fail "general C of $name did not compile"
    sed -E 's/^(define [^{]*\))([^{]*)\{[[:space:]]*$/\1\2 sanitize_address {/' \
        "$WORK_DIR/$name-direct.ll" >"$WORK_DIR/$name-llvm-asan.ll"
    "$CLANG" -g -O0 -fsanitize=address -x ir "$WORK_DIR/$name-llvm-asan.ll" -x none "$WORK_DIR/runtime.o" -pthread -lm \
        -o "$WORK_DIR/$name-llvm-asan.exe" >"$WORK_DIR/$name-llvm-asan.compile.log" 2>&1 ||
        fail "general LLVM of $name did not compile with ASan"
    for run in c-asan llvm-asan; do
        status=0
        ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 LSAN_OPTIONS=use_stacks=0:use_registers=0 \
            "$WORK_DIR/$name-$run.exe" </dev/null \
            2>"$WORK_DIR/$name-$run.err" | tr -d '\r' >"$WORK_DIR/$name-$run.out" || status=$?
        [[ "$status" == 0 ]] && ! grep -q 'ERROR: \(AddressSanitizer\|LeakSanitizer\)' "$WORK_DIR/$name-$run.err" ||
            { cat "$WORK_DIR/$name-$run.err" >&2; fail "$name failed or leaked under $run"; }
        cmp -s "$WORK_DIR/$name-native.out" "$WORK_DIR/$name-$run.out" ||
            { diff -u "$WORK_DIR/$name-native.out" "$WORK_DIR/$name-$run.out" >&2 || true
              fail "$run $name runs unlike native"; }
    done
}

# expect_refused NAME ROUTINE: native runs NAME, and both general legs refuse
# it naming ROUTINE as a String result that may lend the formal.
expect_refused() {
    local name="$1" routine="$2" leg
    native_stdout "$name"
    (cd "$ROOT_DIR" && "$DRIVER" --emit-mir-json-verified "$WORK_REL/$name.pgy" -o "$WORK_REL/$name.mir.json") \
        >"$WORK_DIR/$name-mir.log" 2>&1 || fail "self-host front end did not emit MIR for $name"
    for leg in c llvm; do
        rm -f "$WORK_DIR/$name-direct.$leg"
        if (cd "$ROOT_DIR" && "$DRIVER" --mir-json-backend=$leg "$WORK_REL/$name.mir.json" \
                -o "$WORK_REL/$name-direct.$leg") >"$WORK_DIR/$name-$leg.log" 2>&1; then
            fail "general $leg admitted $name"
        fi
        grep -Fq "String result may lend a readonly ref String formal: routine=$routine" "$WORK_DIR/$name-$leg.log" ||
            { cat "$WORK_DIR/$name-$leg.log" >&2; fail "general $leg refused $name for another reason"; }
        [[ ! -s "$WORK_DIR/$name-direct.$leg" ]] || fail "general $leg wrote a program for refused $name"
    done
}

expect_same formal_returned
expect_same formal_returned_into_record
expect_same formal_returned_beside_inout
expect_same literal_returned
expect_same formal_or_literal
expect_refused local_bound_to_formal Keep
expect_refused local_may_name_formal Alias
echo "[$LABEL] 5 programs return a readonly ref String formal's copy or a literal on general C and LLVM under ASan without a leak; 2 unproved returns are refused by name: PASS"
