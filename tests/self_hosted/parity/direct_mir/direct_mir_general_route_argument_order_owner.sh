#!/usr/bin/env bash
# Pergyra evaluates call arguments and binary operands left to right. The
# general emitter's LLVM backend emits each node once in that order; its C
# backend wrote them inside one C call or operator, where C leaves the order
# unspecified, and gcc took them right to left. It now binds them to
# temporaries in order when one of them can change state, read input or stop
# (direct_mir_scalar_program_c_argument_order_owner.pgy). Each program runs on
# native C, native LLVM, the general emitter's C and LLVM, and the general C
# under ASan, with the same stdout.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
pgy_prepend_windows_runtime_paths

LABEL="direct-mir-general-route-argument-order"
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
WORK_REL=".tmp/self_hosted/direct_mir_general_route_argument_order"
WORK_DIR="$ROOT_DIR/$WORK_REL"
CC="${PGY_SELFHOST_CC:-gcc}"; CLANG="${PGY_SELFHOST_CLANG:-clang}"

fail() { echo "[$LABEL] $*" >&2; exit 1; }
pgy_require_runnable_binary_here "$LABEL" "$PGY" || exit 1
pgy_require_runnable_binary_here "$LABEL" "$DRIVER" || exit 1

rm -rf "$WORK_DIR"
mkdir -p "$WORK_DIR"

# Each argument prints before it yields its value (Print adds no newline).
cat >"$WORK_DIR/call_arguments_said.pgy" <<'PGY'
func Say(word: String, value: Int) -> Int {
    Print(word);
    return value;
}

func Sum(a: Int, b: Int, c: Int) -> Int {
    return a * 100 + b * 10 + c;
}

func Main() -> Int {
    Print(ToString(Sum(Say("first", 1), Say("second", 2), Say("third", 3))));
    return 0;
}
PGY

# Each operand prints before it yields its value.
cat >"$WORK_DIR/binary_operands_said.pgy" <<'PGY'
func Say(word: String, value: Int) -> Int {
    Print(word);
    return value;
}

func Main() -> Int {
    let total: Int = Say("left", 4) * 10 - Say("right", 3);
    Print(ToString(total));
    return 0;
}
PGY

# Two Int elements that each print; the literal stays one element list
# whose emitter evaluates each element once, in order.
cat >"$WORK_DIR/array_literal_elements_said.pgy" <<'PGY'
func Say(word: String, value: Int) -> Int {
    Print(word);
    return value;
}

func Main() -> Int {
    let values: Array<Int> = [Say("first", 7), Say("second", 8)];
    Print(ToString(values[0] + values[1]));
    return 0;
}
PGY

# The second argument writes the Array the first one reads.
cp "$ROOT_DIR/tests/cases/function_param_flow_summary/array_handoff_same_return_value_landed_valid.pgy" \
    "$WORK_DIR/array_handoff_same_return_value.pgy"

"$CLANG" -DPGY_LLVM_ENABLED -I"$ROOT_DIR/src" -I"$ROOT_DIR/src/runtime" \
    -c "$ROOT_DIR/src/runtime/pgy_runtime_lib.c" -o "$WORK_DIR/runtime.o" 2>/dev/null ||
    fail "runtime object did not compile"

# expect_same NAME: native C, native LLVM and both general legs print one
# stdout, and the general C prints it under ASan.
expect_same() {
    local name="$1" leg
    for leg in c llvm; do
        (cd "$ROOT_DIR" && "$PGY" "$WORK_REL/$name.pgy" --native-pipeline --backend=$leg \
            -o "$WORK_REL/$name-native-$leg.exe") >"$WORK_DIR/$name-native-$leg.log" 2>&1 ||
            fail "native $leg did not compile $name"
        "$WORK_DIR/$name-native-$leg.exe" </dev/null | tr -d '\r' >"$WORK_DIR/$name-native-$leg.out" ||
            fail "native $leg $name failed"
    done
    cmp -s "$WORK_DIR/$name-native-c.out" "$WORK_DIR/$name-native-llvm.out" || fail "native C and LLVM differ on $name"
    (cd "$ROOT_DIR" && "$DRIVER" --emit-mir-json-verified "$WORK_REL/$name.pgy" -o "$WORK_REL/$name.mir.json" &&
        "$DRIVER" --mir-json-backend=c "$WORK_REL/$name.mir.json" -o "$WORK_REL/$name-direct.c" &&
        "$DRIVER" --mir-json-backend=llvm "$WORK_REL/$name.mir.json" -o "$WORK_REL/$name-direct.ll") \
        >"$WORK_DIR/$name-direct.log" 2>&1 || fail "general route did not emit $name"
    ! grep -Fq 'CODEGEN ERROR' "$WORK_DIR/$name-direct.c" "$WORK_DIR/$name-direct.ll" || fail "general route refused $name"
    (cd "$ROOT_DIR" && "$CC" -x c -std=c11 -O0 -g -fsanitize=address -fno-omit-frame-pointer \
        -D_POSIX_C_SOURCE=200809L -Isrc -Isrc/runtime -pthread "$WORK_REL/$name-direct.c" \
        -o "$WORK_REL/$name-direct-c.exe" -lm) >"$WORK_DIR/$name-direct-c.compile.log" 2>&1 ||
        fail "general C of $name did not compile"
    ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 "$WORK_DIR/$name-direct-c.exe" </dev/null \
        2>"$WORK_DIR/$name-direct-c.err" | tr -d '\r' >"$WORK_DIR/$name-direct-c.out" ||
        fail "general C $name failed under ASan"
    "$CLANG" -x ir "$WORK_DIR/$name-direct.ll" -x none "$WORK_DIR/runtime.o" -pthread -lm \
        -o "$WORK_DIR/$name-direct-llvm.exe" >"$WORK_DIR/$name-direct-llvm.compile.log" 2>&1 ||
        fail "general LLVM of $name did not link"
    "$WORK_DIR/$name-direct-llvm.exe" </dev/null | tr -d '\r' >"$WORK_DIR/$name-direct-llvm.out" ||
        fail "general LLVM $name failed"
    for leg in direct-c direct-llvm; do
        cmp -s "$WORK_DIR/$name-native-c.out" "$WORK_DIR/$name-$leg.out" ||
            { diff -u "$WORK_DIR/$name-native-c.out" "$WORK_DIR/$name-$leg.out" >&2 || true
              fail "$leg $name runs unlike native"; }
    done
}

expect_same call_arguments_said
expect_same binary_operands_said
expect_same array_handoff_same_return_value
expect_same array_literal_elements_said
printf 'firstsecondthird123' | cmp -s - "$WORK_DIR/call_arguments_said-direct-c.out" ||
    fail "call arguments were not evaluated left to right"
printf 'leftright37' | cmp -s - "$WORK_DIR/binary_operands_said-direct-c.out" ||
    fail "binary operands were not evaluated left to right"
printf 'firstsecond15' | cmp -s - "$WORK_DIR/array_literal_elements_said-direct-c.out" ||
    fail "Array literal elements were not evaluated once each, left to right"
echo "[$LABEL] 4 programs with effectful arguments or operands run left to right on native, general C (ASan) and general LLVM: PASS"
