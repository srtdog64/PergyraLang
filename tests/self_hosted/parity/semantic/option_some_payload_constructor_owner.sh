#!/usr/bin/env bash
# A Some(...) call with no expected Option type picks its C constructor from
# the Option its payload builds, the way an expected Option type does
# (CodegenOptionExpectedValueFactFromGraph): a struct payload has its own
# Option struct and constructor. Default C used to map any payload it did
# not know to the Int constructor, so UnwrapOption(Some(Held(text))) emitted
# pgy_option_some((Held){...}) and the C compiler refused it. That fallback
# is deleted (option_result_runtime_owner.pgy):
#   - a struct payload whose Option type the program declares, and Int and
#     String payloads, compile and print the same output on native C/LLVM
#     and default C. Default LLVM must print the same or refuse at codegen
#     (CODEGEN ERROR).
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
pgy_prepend_windows_runtime_paths

LABEL="option-some-payload-constructor"
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
WORK_REL=".tmp/self_hosted/option_some_payload_constructor"
WORK_DIR="$ROOT_DIR/$WORK_REL"

fail() { echo "[$LABEL] $*" >&2; exit 1; }
pgy_require_runnable_binary_here "$LABEL" "$PGY" || exit 1
pgy_require_runnable_binary_here "$LABEL" "$DRIVER" || exit 1

rm -rf "$WORK_DIR"
mkdir -p "$WORK_DIR"

cat > "$WORK_DIR/struct_payload.pgy" <<'PGY'
struct Held {
    value: String;
}

func Present(maybe: Option<Held>) -> Bool {
    return IsSome(maybe);
}

func Main() -> Void {
    let text: String = "abc";
    let held: Held = UnwrapOption(Some(Held(text)));
    Log(StringLength(held.value));
    Log(Present(None));
}
PGY
cat > "$WORK_DIR/scalar_payloads.pgy" <<'PGY'
func Main() -> Void {
    let n: Int = UnwrapOption(Some(4));
    Log(n);
    let s: String = UnwrapOption(Some("x"));
    Log(s);
}
PGY

flags_for() {
    case "$1" in
        native-c) flags=(--native-pipeline --backend=c) ;;
        native-llvm) flags=(--native-pipeline --backend=llvm) ;;
        default-c) flags=(--backend=c) ;;
        default-llvm) flags=(--backend=llvm) ;;
    esac
}

# build NAME LEG: compile NAME on LEG; the exit status is the compiler's.
build() {
    local name="$1" leg="$2"
    flags_for "$leg"
    (cd "$ROOT_DIR" && env -u PGY_NATIVE_PIPELINE PGY_SELF_DRIVER_BIN="$DRIVER" \
        "$PGY" "$WORK_REL/$name.pgy" "${flags[@]}" -o "$WORK_REL/$name-$leg.exe") \
        >"$WORK_DIR/$name-$leg.log" 2>&1
}

# runs_equal NAME LEG: the artifact prints NAME's expected output.
runs_equal() {
    local name="$1" leg="$2"
    "$WORK_DIR/$name-$leg.exe" </dev/null 2>&1 | tr -d '\r' >"$WORK_DIR/$name-$leg.out" ||
        fail "$leg $name exited non-zero"
    cmp -s "$WORK_DIR/$name.expected" "$WORK_DIR/$name-$leg.out" ||
        fail "$leg $name printed $(tr '\n' ' ' <"$WORK_DIR/$name-$leg.out")"
}

# admitted NAME EXPECTED: prints EXPECTED on native C/LLVM and default C;
# default LLVM prints it or refuses at codegen.
admitted() {
    local name="$1" leg
    printf '%s\n' "$2" >"$WORK_DIR/$name.expected"
    for leg in native-c native-llvm default-c; do
        build "$name" "$leg" || { cat "$WORK_DIR/$name-$leg.log" >&2; fail "$leg refused $name"; }
        runs_equal "$name" "$leg"
    done
    if build "$name" default-llvm; then
        runs_equal "$name" default-llvm
        return
    fi
    [[ ! -e "$WORK_DIR/$name-default-llvm.exe" ]] ||
        fail "default-llvm published an artifact for refused $name"
    tr -d '\r' <"$WORK_DIR/$name-default-llvm.log" | grep -q '^CODEGEN ERROR: ' ||
        { cat "$WORK_DIR/$name-default-llvm.log" >&2; fail "default-llvm refused $name before codegen"; }
}

admitted struct_payload $'3\nfalse'
admitted scalar_payloads $'4\nx'

echo "[$LABEL] struct, Int and String Some payloads print native's output on native C/LLVM and default C (default LLVM equal or refused at codegen): PASS"
