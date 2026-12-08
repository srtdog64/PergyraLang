#!/usr/bin/env bash
# An own argument after a block that ends the function. The owned-argument
# verdict took the binding's first retiring call in syntax order as the one
# retirement an own call may be, so a release inside a block ending in
# `return` refused every later own call of the same binding on the path that
# skips that block (owned_argument_storage_not_live). Native admits these
# programs. The verdict now passes a first retirement that is off the use's
# path (SemanticAstCollectionOwnRetirementVisibleAtUse), and ordered transfer
# use still refuses one that is on it:
#   - a release in a returning branch followed by a release, or by a read and
#     a release, of the same binding: native C/LLVM and default C/LLVM print
#     the expected output, and the installed driver produces verified MIR;
#   - a second release after that, a release after a branch that continues,
#     and a release in a loop whose binding lives outside it stay refused on
#     native C and default C/LLVM, the default legs with an ownership code.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
pgy_prepend_windows_runtime_paths

LABEL="own-argument-after-returning-branch"
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
WORK_REL=".tmp/self_hosted/own_argument_after_returning_branch"
WORK_DIR="$ROOT_DIR/$WORK_REL"

fail() { echo "[$LABEL] $*" >&2; exit 1; }
pgy_require_runnable_binary_here "$LABEL" "$PGY" || exit 1
pgy_require_runnable_binary_here "$LABEL" "$DRIVER" || exit 1

rm -rf "$WORK_DIR"
mkdir -p "$WORK_DIR"

PRELUDE='func Clear(own rows: Array<String>) -> Void {
    ArrayDropOwnedStrings(rows);
}

func Fill(inout rows: Array<String>) -> Bool {
    ArrayPush(rows, "x");
    return true;
}
'
program() { printf '%s\n%s\n' "$PRELUDE" "$(cat)" >"$WORK_DIR/$1.pgy"; }

program returning_branch <<'PGY'
func Check() -> Bool {
    var names: Array<String> = [];
    if !Fill(names) || ArrayLength(names) != 1 {
        Clear(names);
        return false;
    }
    Clear(names);
    return true;
}

func Main() -> Void {
    Log(Check());
}
PGY
program read_after_returning_branch <<'PGY'
func Check() -> Bool {
    var names: Array<String> = [];
    if !Fill(names) {
        Clear(names);
        return false;
    }
    Log(ArrayLength(names));
    Clear(names);
    return true;
}

func Main() -> Void {
    Log(Check());
}
PGY
program twice_after_returning_branch <<'PGY'
func Check() -> Bool {
    var names: Array<String> = [];
    if !Fill(names) {
        Clear(names);
        return false;
    }
    Clear(names);
    Clear(names);
    return true;
}

func Main() -> Void {
    Log(Check());
}
PGY
program after_continuing_branch <<'PGY'
func Check() -> Bool {
    var names: Array<String> = [];
    if !Fill(names) {
        Clear(names);
    }
    Clear(names);
    return true;
}

func Main() -> Void {
    Log(Check());
}
PGY
program loop_outer_binding <<'PGY'
func Check() -> Bool {
    var names: Array<String> = [];
    var i: Int = 0;
    while i < 2 {
        if !Fill(names) {
            Clear(names);
            return false;
        }
        Clear(names);
        i = i + 1;
    }
    return true;
}

func Main() -> Void {
    Log(Check());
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

# admitted NAME EXPECTED: the driver produces verified MIR, and native C/LLVM
# and default C/LLVM print EXPECTED.
admitted() {
    local name="$1" leg
    printf '%s\n' "$2" >"$WORK_DIR/$name.expected"
    (cd "$ROOT_DIR" && "$DRIVER" --emit-mir-json-verified "$WORK_REL/$name.pgy" \
        -o "$WORK_REL/$name.mir.json") >"$WORK_DIR/$name.mir.log" 2>&1 ||
        { tail -20 "$WORK_DIR/$name.mir.log" >&2; fail "verified MIR production refused $name"; }
    for leg in native-c native-llvm default-c default-llvm; do
        build "$name" "$leg" || { cat "$WORK_DIR/$name-$leg.log" >&2; fail "$leg refused $name"; }
        runs_equal "$name" "$leg"
    done
}

# refused NAME: refused on native C and default C/LLVM, the default legs with
# an ownership code, and no artifact on any leg.
refused() {
    local name="$1" leg
    for leg in native-c default-c default-llvm; do
        if build "$name" "$leg"; then fail "$leg accepted $name"; fi
        [[ ! -e "$WORK_DIR/$name-$leg.exe" ]] || fail "$leg published an artifact for $name"
        [[ "$leg" != native-c ]] || continue
        tr -d '\r' <"$WORK_DIR/$name-$leg.log" |
            grep -Eq '^Code: (move_from_released|borrow_boundary_escape)$' ||
            { cat "$WORK_DIR/$name-$leg.log" >&2; fail "$leg refused $name without an ownership code"; }
    done
}

admitted returning_branch true
admitted read_after_returning_branch $'1\ntrue'
refused twice_after_returning_branch
refused after_continuing_branch
refused loop_outer_binding

echo "[$LABEL] 2 releases after a returning branch print native's output on native C/LLVM and default C/LLVM with verified MIR, 3 releases a prior release reaches refused on native C and default C/LLVM: PASS"
