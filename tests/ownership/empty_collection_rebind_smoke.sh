#!/usr/bin/env bash
# A plain `=` to an Array<String> born from `[]` replaces its value. The
# semantic element premise and the MIR transition state follow the assigned
# value: `[]` is a fresh empty array again, any other value keeps owned
# replacement, owned pop and deep drop away from elements no fact describes.
# Positive programs compile and run on every requested backend; negative
# programs must be refused without an artifact.
set -euo pipefail
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
source "$ROOT_DIR/tests/portable_process_helpers.sh"
pgy_prepend_windows_runtime_paths
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
pgy_require_runnable_binary_here empty-collection-rebind "$PGY"
mkdir -p "$ROOT_DIR/.tmp"
WORK="$(mktemp -d "$ROOT_DIR/.tmp/empty-collection-rebind.XXXXXX")"
fail() { echo "[empty-collection-rebind] $*; evidence: $WORK" >&2; exit 1; }

# The fuzz finding: a push under a branch, then a rebind (a MIR DEF).
cat > "$WORK/branch_push_rebind.pgy" <<'PGY'
func Main() -> Int {
    var names: Array<String> = [];
    if StringLength("x1") % 2 == 0 {
        ArrayPush(names, Concat("p", "2"));
    }
    names = ["q"];
    Log(ArrayLength(names));
    return 0;
}
PGY
cat > "$WORK/branch_borrowed_rebind_call.pgy" <<'PGY'
func Names() -> Array<String> {
    var out: Array<String> = [];
    ArrayPush(out, Concat("n", "1"));
    return out;
}

func Main() -> Int {
    var names: Array<String> = [];
    if StringLength("x1") % 2 == 0 {
        ArrayPush(names, "p");
    }
    names = Names();
    Log(ArrayLength(names));
    return 0;
}
PGY
cat > "$WORK/branch_rebind_then_push.pgy" <<'PGY'
func Main() -> Int {
    var names: Array<String> = [];
    if StringLength("x1") % 2 == 0 {
        names = ["q"];
    }
    ArrayPush(names, Concat("r", "3"));
    Log(ArrayLength(names));
    return 0;
}
PGY
cat > "$WORK/loop_rebind_empty.pgy" <<'PGY'
func Main() -> Int {
    var names: Array<String> = [];
    var i: Int = 0;
    while i < 3 {
        names = [];
        ArrayPush(names, Concat("r", "3"));
        i = i + 1;
    }
    Log(ArrayLength(names));
    return 0;
}
PGY
# An ArraySet or ArrayPop after a rebind to a literal used to free "q".
cat > "$WORK/straight_rebind_set.pgy" <<'PGY'
func Main() -> Int {
    var names: Array<String> = [];
    ArrayPush(names, Concat("p", "2"));
    names = ["q"];
    ArraySet(names, 0, Concat("s", "4"));
    Log(names[0]);
    return 0;
}
PGY
cat > "$WORK/branch_rebind_set.pgy" <<'PGY'
func Main() -> Int {
    var names: Array<String> = [];
    if StringLength("x1") % 2 == 0 {
        names = ["q"];
    } else {
        ArrayPush(names, Concat("p", "2"));
    }
    ArraySet(names, 0, Concat("s", "4"));
    Log(names[0]);
    return 0;
}
PGY
cat > "$WORK/straight_rebind_pop.pgy" <<'PGY'
func Main() -> Int {
    var names: Array<String> = [];
    ArrayPush(names, Concat("p", "2"));
    names = ["q"];
    ArrayPop(names);
    Log(ArrayLength(names));
    return 0;
}
PGY
# A rebind to `[]` admits owned replacement and deep drop again.
cat > "$WORK/branch_rebind_empty_owned.pgy" <<'PGY'
func Main() -> Int {
    var names: Array<String> = [];
    if StringLength("x1") % 2 == 0 {
        ArrayPush(names, Concat("p", "2"));
    }
    names = [];
    ArrayPush(names, Concat("r", "3"));
    ArraySet(names, 0, Concat("s", "4"));
    Log(names[0]);
    ArrayDropOwnedStrings(names);
    return 0;
}
PGY
# Deep drops of a value no fact of the binding describes.
cat > "$WORK/branch_rebind_literal_drop_invalid.pgy" <<'PGY'
func Main() -> Int {
    var names: Array<String> = [];
    if StringLength("x1") % 2 == 0 {
        ArrayPush(names, Concat("p", "2"));
    }
    names = ["q"];
    ArrayDropOwnedStrings(names);
    return 0;
}
PGY
cat > "$WORK/straight_rebind_literal_drop_invalid.pgy" <<'PGY'
func Main() -> Int {
    var names: Array<String> = [];
    ArrayPush(names, Concat("p", "2"));
    names = ["q"];
    ArrayDropOwnedStrings(names);
    return 0;
}
PGY

expected_output() {
    case "$1" in
        branch_push_rebind|branch_borrowed_rebind_call|loop_rebind_empty) echo 1 ;;
        branch_rebind_then_push) echo 2 ;;
        straight_rebind_set|branch_rebind_set|branch_rebind_empty_owned) echo s4 ;;
        straight_rebind_pop) echo 0 ;;
        *) fail "no expected output for $1" ;;
    esac
}

for backend in ${PGY_TEST_BACKENDS:-c llvm}; do
    [[ "$backend" == c || "$backend" == llvm ]] || fail "unknown backend $backend"
    for name in branch_push_rebind branch_borrowed_rebind_call \
        branch_rebind_then_push loop_rebind_empty straight_rebind_set \
        branch_rebind_set straight_rebind_pop branch_rebind_empty_owned; do
        artifact="$WORK/$name.$backend.exe"
        pgy_run_with_timeout 45 "$WORK/$name.$backend.build.out" "$WORK/$name.$backend.build.err" \
            "$PGY" --native-pipeline "--backend=$backend" \
            "$(pgy_path_for_compiler "$PGY" "$WORK/$name.pgy")" \
            -o "$(pgy_path_for_compiler "$PGY" "$artifact")" || fail "$name/$backend compile"
        pgy_run_with_timeout 10 "$WORK/$name.$backend.out" "$WORK/$name.$backend.err" \
            "$artifact" || fail "$name/$backend execution"
        [[ ! -s "$WORK/$name.$backend.err" ]] || fail "$name/$backend stderr"
        actual="$(tr -d '\r\n' < "$WORK/$name.$backend.out")"
        [[ "$actual" == "$(expected_output "$name")" ]] || fail "$name/$backend output $actual"
    done
    for invalid in branch_rebind_literal_drop straight_rebind_literal_drop; do
        artifact="$WORK/$invalid.$backend.exe"
        if pgy_run_with_timeout 45 "$WORK/$invalid.$backend.out" "$WORK/$invalid.$backend.err" \
            "$PGY" --native-pipeline "--backend=$backend" \
            "$(pgy_path_for_compiler "$PGY" "$WORK/${invalid}_invalid.pgy")" \
            -o "$(pgy_path_for_compiler "$PGY" "$artifact")"; then
            fail "$invalid released elements of a rebound value"
        else
            status=$?
            [[ "$status" == 1 ]] || fail "$invalid exit $status"
        fi
        grep -q 'ArrayDropOwnedStrings cannot release' \
            "$WORK/$invalid.$backend.out" "$WORK/$invalid.$backend.err" || fail "$invalid unrelated refusal"
        [[ ! -e "$artifact" ]] || fail "$invalid published an artifact"
    done
done
echo "[empty-collection-rebind] PASS: rebinds under a branch, in a loop and in straight-line code compile and run; owned set, pop and drop follow the assigned value; deep drops of a rebound literal refuse; evidence: $WORK"
