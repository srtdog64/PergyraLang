#!/usr/bin/env bash
# A call of an extern "C" member on the general MIR emitter, linked with a
# real C host. The general route used to refuse every such program before
# emission, so the default LLVM route could not call C at all.
# - values: Int, Long, Float, Double, Bool, String and function values cross in
#   their C widths in both directions, a negative Int and a callback the host
#   calls among them;
# - kept: the host keeps every text it is given and hands it back later, so
#   nothing passed to it or answered by it may be released;
# - storage: Array and record values cross to C by value. LLVM has no rule for
#   the C convention of a struct, so native LLVM and default LLVM refuse the
#   call and name the member; native LLVM used to pass registers the host does
#   not read, and the program crashed;
# - inout: native C, native LLVM and default C pass the address of the
#   caller's variable. Default C used to declare the parameter by value. The
#   general emitter refuses it instead of passing the value;
# - temporary_array: a program whose only Array<Int>, Array<Bool> and
#   Array<String> are operands had no layout row for them, so general C refused
#   it and default LLVM wrote a load of a type without a size.
# Default C still takes the MIR to AST round trip, which has no C type for a
# function value and none for a temporary array, so those two skip that leg.
# The C legs run under ASan. The host owns what it keeps, so leaks are not
# checked here.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
source "$ROOT_DIR/tests/self_hosted/parity/linked_runtime_compile_profile_owner.sh"
pgy_selfhost_select_linked_runtime_compile_profile
pgy_prepend_windows_runtime_paths

LABEL="extern-member-call"
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
CC="${PGY_SELFHOST_CC:-gcc}"
CLANG="${PGY_SELFHOST_CLANG:-clang}"
WORK_REL=".tmp/self_hosted/extern_member_call"
WORK_DIR="$ROOT_DIR/$WORK_REL"
FIXTURES="tests/self_hosted/fixtures/extern_calls"

fail() { echo "[$LABEL] $*" >&2; exit 1; }
pgy_require_runnable_binary_here "$LABEL" "$PGY" || exit 1
pgy_require_runnable_binary_here "$LABEL" "$DRIVER" || exit 1
command -v "$CLANG" >/dev/null 2>&1 || fail "missing LLVM compiler: $CLANG"

rm -rf "$WORK_DIR"
mkdir -p "$WORK_DIR"
cd "$ROOT_DIR"
runtime_object="$WORK_DIR/pgy-runtime-lib.o"
"$CLANG" "${PGY_SELFHOST_RUNTIME_C_COMPILE_FLAGS[@]}" -Isrc -Isrc/runtime \
    -c src/runtime/pgy_runtime_lib.c -o "$runtime_object" >"$WORK_DIR/runtime.log" 2>&1 ||
    { cat "$WORK_DIR/runtime.log" >&2; fail "LLVM runtime object did not compile"; }

# emit NAME LEG: write the leg's C or LLVM; its log stays beside it.
emit() {
    local name="$1" leg="$2" source="$FIXTURES/$1.pgy" out="$WORK_REL/$1-$2"
    case "$leg" in
        native-c) "$PGY" "$source" --native-pipeline --emit-c -o "$out.c" ;;
        native-llvm) "$PGY" "$source" --native-pipeline --emit-llvm -o "$out.ll" ;;
        default-c) PGY_SELF_DRIVER_BIN="$DRIVER" "$PGY" "$source" --emit-c -o "$out.c" ;;
        default-llvm) PGY_SELF_DRIVER_BIN="$DRIVER" "$PGY" "$source" --emit-llvm -o "$out.ll" ;;
        general-c) "$DRIVER" --emit-mir-json-verified "$source" -o "$out.json" &&
            "$DRIVER" --mir-json-backend=c "$out.json" -o "$out.c" ;;
        *) fail "unknown leg $leg" ;;
    esac >"$out.log" 2>&1
}

# expect_run NAME LEG...: every leg prints the fixture's expected output.
expect_run() {
    local name="$1" leg out host=()
    shift
    [[ ! -f "$FIXTURES/$name.c" ]] || host=("$FIXTURES/$name.c")
    for leg in "$@"; do
        out="$WORK_REL/$name-$leg"
        emit "$name" "$leg" || { tail -5 "$out.log" >&2; fail "$leg did not emit $name"; }
        if [[ -f "$out.c" ]]; then
            "$CC" -std=gnu11 -w -g -Isrc -Isrc/runtime -pthread -fsanitize=address \
                "$out.c" "${host[@]}" -o "$out.exe" -lm >"$out.cc.log" 2>&1
        else
            "$CLANG" -w -O2 -Isrc -Isrc/runtime -pthread "$out.ll" "${host[@]}" "$runtime_object" \
                -o "$out.exe" -lm >"$out.cc.log" 2>&1
        fi || { tail -5 "$out.cc.log" >&2; fail "$leg $name did not link with its host"; }
        ASAN_OPTIONS=detect_leaks=0 "$out.exe" >"$out.out" 2>"$out.err" ||
            { head -12 "$out.err" >&2; fail "$leg $name failed at run time"; }
        diff -u <(tr -d '\r' <"$FIXTURES/$name.expected") <(tr -d '\r' <"$out.out") >&2 ||
            fail "$leg printed another value for $name"
    done
}

# expect_refused NAME LEG REASON: the leg writes no program and says why.
expect_refused() {
    local out="$WORK_REL/$1-$2"
    ! emit "$1" "$2" || fail "$2 emitted $1"
    [[ ! -e "$out.c" && ! -e "$out.ll" ]] || fail "$2 refused $1 and still wrote it"
    grep -Fq -- "$3" "$out.log" || { tail -5 "$out.log" >&2; fail "$2 refused $1 for another reason than '$3'"; }
}

expect_run values native-c native-llvm default-llvm general-c
expect_run kept native-c native-llvm default-c default-llvm general-c
expect_run storage native-c default-c general-c
expect_refused storage native-llvm "extern member 'host_hold' takes or returns a record or a collection by value"
expect_refused storage default-llvm "extern member parameter has no LLVM C ABI rule: host_total"
expect_run inout native-c native-llvm default-c
expect_refused inout general-c "stage=direct-call"
expect_refused inout default-llvm "stage=direct-call"
expect_run temporary_array native-c native-llvm default-llvm general-c

echo "[$LABEL] scalar, text, function, array and record values cross to a C host and back, and the forms without a C rule are refused: PASS"
