#!/usr/bin/env bash
# A plain `=` to an Array<String> whose birth owned its String elements (an
# owned literal, Clone, MapKeys, a call result or a moved binding) replaces
# the value that ownership describes. Before the fix an owned ArraySet,
# ArrayPop or ArrayDropOwnedStrings after such a rebind freed the string
# literal "q" and crashed on C and LLVM. The binding is now rebound on that
# path: owned replacement, owned pop, deep drop and a move out of it are
# refused, while reads, pushes, an owned operation before the rebind and a
# new birth in a loop compile and run. A fresh Clone assigned over the live
# value owns its elements, so owned operations after it run. Negative
# programs must be refused without an artifact.
set -euo pipefail
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
source "$ROOT_DIR/tests/portable_process_helpers.sh"
pgy_prepend_windows_runtime_paths
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
pgy_require_runnable_binary_here owned-collection-rebind "$PGY"
mkdir -p "$ROOT_DIR/.tmp"
WORK="$(mktemp -d "$ROOT_DIR/.tmp/owned-collection-rebind.XXXXXX")"
fail() { echo "[owned-collection-rebind] $*; evidence: $WORK" >&2; exit 1; }

main_of() { printf 'func Main() -> Int {\n%s\n    return 0;\n}\n' "$1"; }
OWNED_BIRTH='    var names: Array<String> = [Concat("a", "b")];'

# Positive programs: name, expected output, source.
main_of "$OWNED_BIRTH
    names = [\"q\"];
    Log(names[0]);" > "$WORK/read_after_rebind.pgy"
main_of "$OWNED_BIRTH
    if StringLength(\"x1\") % 2 == 0 {
        names = [\"q\"];
    }
    Log(names[0]);" > "$WORK/branch_rebind_read.pgy"
main_of "$OWNED_BIRTH
    names = [\"q\"];
    ArrayPush(names, Concat(\"r\", \"3\"));
    Log(ArrayLength(names));" > "$WORK/push_after_rebind.pgy"
main_of "$OWNED_BIRTH
    ArraySet(names, 0, Concat(\"s\", \"4\"));
    Log(names[0]);
    names = [\"q\"];
    Log(names[0]);" > "$WORK/set_before_rebind.pgy"
main_of "$OWNED_BIRTH
    ArrayDropOwnedStrings(names);
    names = [\"q\"];
    Log(names[0]);" > "$WORK/drop_before_rebind.pgy"
main_of "    var i: Int = 0;
    while i < 3 {
        var names: Array<String> = [Concat(\"a\", ToString(i))];
        ArraySet(names, 0, Concat(\"s\", ToString(i)));
        Log(names[0]);
        names = [\"q\"];
        i = i + 1;
    }" > "$WORK/loop_birth_each_iteration.pgy"
main_of "    var src: Array<String> = [];
    ArrayPush(src, Concat(\"a\", \"b\"));
    var names: Array<String> = Clone(src);
    names = [\"q\"];
    Log(names[0]);
    Log(src[0]);" > "$WORK/clone_rebind_read.pgy"
{ printf 'func Reset(inout xs: Array<String>) {\n    ArraySet(xs, 0, Concat("z", "9"));\n}\n\n'
  main_of "$OWNED_BIRTH
    names = [\"q\"];
    Reset(names);
    Log(names[0]);"; } > "$WORK/inout_set_after_rebind.pgy"
# A fresh Clone over the live value: Clone copies the borrowed "p".
CLONE_SOURCE='    var src: Array<String> = ["p"];'
main_of "$CLONE_SOURCE
$OWNED_BIRTH
    names = Clone(src);
    ArraySet(names, 0, Concat(\"s\", \"4\"));
    Log(names[0]);
    Log(src[0]);
    ArrayDropOwnedStrings(names);" > "$WORK/clone_value_set_drop.pgy"
main_of "$CLONE_SOURCE
$OWNED_BIRTH
    if StringLength(\"x1\") % 2 == 0 {
        names = Clone(src);
    }
    Log(names[0]);
    ArrayDropOwnedStrings(names);" > "$WORK/branch_clone_value_drop.pgy"
main_of "$CLONE_SOURCE
$OWNED_BIRTH
    names = [\"q\"];
    names = Clone(src);
    ArrayPop(names);
    Log(ArrayLength(names));
    ArrayDropOwnedStrings(names);" > "$WORK/rebound_then_clone_pop.pgy"
main_of "$CLONE_SOURCE
$OWNED_BIRTH
    var i: Int = 0;
    while i < 3 {
        names = Clone(src);
        ArraySet(names, 0, Concat(\"s\", ToString(i)));
        Log(names[0]);
        i = i + 1;
    }
    ArrayDropOwnedStrings(names);" > "$WORK/loop_clone_value_set.pgy"

# Negative programs: an owned operation reads the birth premise of a
# rebound value.
main_of "$OWNED_BIRTH
    names = [\"q\"];
    ArraySet(names, 0, Concat(\"s\", \"4\"));" > "$WORK/straight_set_invalid.pgy"
main_of "$OWNED_BIRTH
    names = [\"q\"];
    ArrayPop(names);" > "$WORK/straight_pop_invalid.pgy"
main_of "$OWNED_BIRTH
    names = [\"q\"];
    ArrayDropOwnedStrings(names);" > "$WORK/straight_drop_invalid.pgy"
main_of "$OWNED_BIRTH
    if StringLength(\"x1\") % 2 == 0 {
        names = [\"q\"];
    }
    ArraySet(names, 0, Concat(\"s\", \"4\"));" > "$WORK/branch_set_invalid.pgy"
main_of "$OWNED_BIRTH
    if StringLength(\"x1\") % 2 == 0 {
        names = [\"q\"];
    }
    ArrayDropOwnedStrings(names);" > "$WORK/branch_drop_invalid.pgy"
main_of "$OWNED_BIRTH
    var i: Int = 0;
    while i < 3 {
        ArraySet(names, 0, Concat(\"s\", ToString(i)));
        names = [\"q\"];
        i = i + 1;
    }" > "$WORK/loop_set_invalid.pgy"
main_of "    var src: Array<String> = [];
    ArrayPush(src, Concat(\"a\", \"b\"));
    var names: Array<String> = Clone(src);
    names = [\"q\"];
    ArrayDropOwnedStrings(names);" > "$WORK/clone_drop_invalid.pgy"
main_of "    var m: HashMap<String, Int> = MapNew();
    MapSet(m, Concat(\"k\", \"1\"), 1);
    var names: Array<String> = MapKeys(m);
    names = [\"q\"];
    ArrayDropOwnedStrings(names);" > "$WORK/map_keys_drop_invalid.pgy"
main_of "    var a: Array<String> = [Concat(\"a\", \"b\")];
    var names: Array<String> = a;
    names = [\"q\"];
    ArrayDropOwnedStrings(names);" > "$WORK/moved_drop_invalid.pgy"
main_of "$OWNED_BIRTH
    names = [\"q\"];
    var other: Array<String> = names;
    ArrayDropOwnedStrings(other);" > "$WORK/move_out_invalid.pgy"
# Decided boundary: the flag does not look at the assigned value, so an
# owned set into a rebound owned literal is refused too.
main_of "$OWNED_BIRTH
    names = [Concat(\"c\", \"d\")];
    ArraySet(names, 0, Concat(\"s\", \"4\"));" > "$WORK/owned_value_set_invalid.pgy"
# One path assigns a Clone, the other a literal: the join is rebound.
main_of "$CLONE_SOURCE
$OWNED_BIRTH
    if StringLength(\"x1\") % 2 == 0 {
        names = Clone(src);
    } else {
        names = [\"q\"];
    }
    ArrayDropOwnedStrings(names);" > "$WORK/mixed_clone_drop_invalid.pgy"
# A Clone assigned after the literal rebind, then a literal again.
main_of "$CLONE_SOURCE
$OWNED_BIRTH
    names = Clone(src);
    names = [\"q\"];
    ArrayPop(names);" > "$WORK/clone_then_literal_pop_invalid.pgy"

expected_output() {
    case "$1" in
        read_after_rebind|branch_rebind_read|drop_before_rebind) echo q ;;
        push_after_rebind) echo 2 ;;
        set_before_rebind) echo s4q ;;
        loop_birth_each_iteration) echo s0s1s2 ;;
        clone_rebind_read) echo qab ;;
        inout_set_after_rebind) echo z9 ;;
        clone_value_set_drop) echo s4p ;;
        branch_clone_value_drop) echo p ;;
        rebound_then_clone_pop) echo 0 ;;
        loop_clone_value_set) echo s0s1s2 ;;
        *) fail "no expected output for $1" ;;
    esac
}
expected_refusal() {
    case "$1" in
        straight_set|straight_pop|branch_set|owned_value_set)
            echo "String elements of 'names' after a rebind" ;;
        straight_drop|branch_drop|clone_drop|map_keys_drop|moved_drop|mixed_clone_drop)
            echo "a rebind withdrew the owned String-element premise" ;;
        clone_then_literal_pop) echo "String elements of 'names' after a rebind" ;;
        loop_set) echo "rebind" ;;
        move_out) echo "cannot move until its current transition is carried" ;;
        *) fail "no expected refusal for $1" ;;
    esac
}

for backend in ${PGY_TEST_BACKENDS:-c llvm}; do
    [[ "$backend" == c || "$backend" == llvm ]] || fail "unknown backend $backend"
    for name in read_after_rebind branch_rebind_read push_after_rebind \
        set_before_rebind drop_before_rebind loop_birth_each_iteration \
        clone_rebind_read inout_set_after_rebind clone_value_set_drop \
        branch_clone_value_drop rebound_then_clone_pop loop_clone_value_set; do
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
    for invalid in straight_set straight_pop straight_drop branch_set \
        branch_drop loop_set clone_drop map_keys_drop moved_drop move_out \
        owned_value_set mixed_clone_drop clone_then_literal_pop; do
        artifact="$WORK/$invalid.$backend.exe"
        if pgy_run_with_timeout 45 "$WORK/$invalid.$backend.out" "$WORK/$invalid.$backend.err" \
            "$PGY" --native-pipeline "--backend=$backend" \
            "$(pgy_path_for_compiler "$PGY" "$WORK/${invalid}_invalid.pgy")" \
            -o "$(pgy_path_for_compiler "$PGY" "$artifact")"; then
            fail "$invalid admitted an owned operation on a rebound value"
        else
            status=$?
            [[ "$status" == 1 ]] || fail "$invalid exit $status"
        fi
        grep -q "$(expected_refusal "$invalid")" \
            "$WORK/$invalid.$backend.out" "$WORK/$invalid.$backend.err" || fail "$invalid unrelated refusal"
        [[ ! -e "$artifact" ]] || fail "$invalid published an artifact"
    done
done
echo "[owned-collection-rebind] PASS: reads, pushes, owned operations before a rebind, per-iteration births and owned operations after a fresh Clone run; owned set, pop, drop and moves after any other rebind of an owned birth refuse; evidence: $WORK"
