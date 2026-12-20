#!/usr/bin/env bash
# An Array<String> local assigned after its birth (a rebound local) on the
# installed driver's default C and LLVM routes
# (docs/truth/evidence/2026-12-21_rebound_string_array.md). Before
# 2026-12-21 both routes refused a read after a write in a child block (a
# branch or a loop body). A write there now leaves the local untracked, and
# a Clone written there stays a fresh value. When every definition of the
# local is a Clone or a fresh runtime result, direct MIR releases a value a
# later definition replaces and the one the local holds at exit.
# - MUST_EQUAL: native admits; both default routes print native's output and
#   exit status, and the default C build runs under ASan and UBSan.
# - MUST_REFUSE: native refuses; both default routes refuse.
# - EQUAL_OR_REFUSED: native admits; a route may refuse (a user call result
#   assigned after the birth, a reassignment in the birth's scope and a
#   write after a move or a drop are still OPEN) but never run with other
#   output, and the default C build runs under ASan and UBSan.
# - SAFE_OR_REFUSED: native refuses; the default C route may admit it but
#   must then run under ASan and UBSan.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
pgy_prepend_windows_runtime_paths

LABEL="rebound-string-array"
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
SANITIZE_CC="${PGY_SANITIZE_CC:-gcc}"
WORK_REL=".tmp/self_hosted/rebound_string_array"
WORK_DIR="$ROOT_DIR/$WORK_REL"

fail() { echo "[$LABEL] $*" >&2; exit 1; }
pgy_require_runnable_binary_here "$LABEL" "$PGY" || exit 1
pgy_require_runnable_binary_here "$LABEL" "$DRIVER" || exit 1
command -v "$SANITIZE_CC" >/dev/null 2>&1 || fail "missing sanitizer compiler $SANITIZE_CC"

rm -rf "$WORK_DIR"
mkdir -p "$WORK_DIR"

# program NAME: the shared functions and a Main whose body is stdin.
program() {
    {
        cat <<'PGY'
func Names(n: Int) -> Array<String> {
    var out: Array<String> = [];
    var i: Int = 0;
    while i < n {
        ArrayPush(out, Concat("n", ToString(i)));
        i = i + 1;
    }
    return out;
}

func JoinAll(ns: Array<String>) -> String {
    var s: String = "";
    for x in ns {
        s = Concat(s, x);
    }
    return s;
}

func Take(own ns: Array<String>) -> Int {
    return ArrayLength(ns);
}

func Main() -> Int {
PGY
        cat
        printf '    return 0;\n}\n'
    } >"$WORK_DIR/$1.pgy"
}

program call_straight <<'PGY'
    var n: Array<String> = Names(1);
    n = Names(3);
    Log(JoinAll(n));
PGY
program call_if <<'PGY'
    var n: Array<String> = Names(1);
    if ArrayLength(n) > 0 {
        n = Names(2);
    }
    Log(JoinAll(n));
PGY
program call_loop <<'PGY'
    var n: Array<String> = Names(1);
    var i: Int = 0;
    while i < 2 {
        n = Names(i + 2);
        i = i + 1;
    }
    Log(JoinAll(n));
PGY
program loop_read_inside <<'PGY'
    var n: Array<String> = Names(1);
    var i: Int = 0;
    while i < 2 {
        n = Names(i + 1);
        Log(JoinAll(n));
        i = i + 1;
    }
PGY
program empty_then_call <<'PGY'
    var n: Array<String> = [];
    n = Names(2);
    Log(JoinAll(n));
PGY
program clone_straight <<'PGY'
    var m: Array<String> = Names(2);
    var n: Array<String> = Names(1);
    n = Clone(m);
    Log(JoinAll(n));
    Log(JoinAll(m));
PGY
program clone_clone <<'PGY'
    var m: Array<String> = Names(2);
    var n: Array<String> = Clone(m);
    n = Clone(Names(3));
    Log(JoinAll(n));
    Log(JoinAll(m));
PGY
program clone_loop <<'PGY'
    var m: Array<String> = Names(2);
    var n: Array<String> = Names(1);
    var i: Int = 0;
    while i < 2 {
        n = Clone(m);
        i = i + 1;
    }
    Log(JoinAll(n));
PGY
program clone_in_loop_birth <<'PGY'
    var m: Array<String> = Names(2);
    var n: Array<String> = Clone(m);
    var i: Int = 0;
    while i < 3 {
        n = Clone(m);
        i = i + 1;
    }
    Log(JoinAll(n));
PGY
program clone_branch_birth <<'PGY'
    var m: Array<String> = Names(2);
    var n: Array<String> = Clone(m);
    if ArrayLength(m) > 1 {
        n = Clone(Names(3));
    }
    Log(JoinAll(n));
    Log(JoinAll(m));
PGY
program clone_loop_read_inside <<'PGY'
    var m: Array<String> = Names(2);
    var n: Array<String> = Clone(m);
    var i: Int = 0;
    while i < 2 {
        n = Clone(m);
        Log(JoinAll(n));
        i = i + 1;
    }
PGY
program split_branch <<'PGY'
    var n: Array<String> = Split("a,b", ",");
    if ArrayLength(n) > 1 {
        n = Split("c,d,e", ",");
    }
    Log(JoinAll(n));
PGY
program moved_then_branch_clone <<'PGY'
    var m: Array<String> = Names(2);
    var n: Array<String> = Clone(m);
    var k: Array<String> = n;
    if ArrayLength(m) > 1 {
        n = Clone(m);
    }
    Log(JoinAll(k));
PGY
program taken_then_branch_clone <<'PGY'
    var m: Array<String> = Names(2);
    var n: Array<String> = Clone(m);
    Log(ToString(Take(n)));
    if ArrayLength(m) > 1 {
        n = Clone(m);
    }
PGY
program dropped_then_branch_clone <<'PGY'
    var m: Array<String> = Names(2);
    var n: Array<String> = Clone(m);
    ArrayDropOwnedStrings(n);
    if ArrayLength(m) > 1 {
        n = Clone(m);
    }
PGY
program push_after_branch_clone <<'PGY'
    var m: Array<String> = Names(2);
    var n: Array<String> = Clone(m);
    if ArrayLength(m) > 1 {
        n = Clone(m);
        ArrayPush(n, "x");
    }
    Log(JoinAll(n));
PGY
program drop_after_rebind <<'PGY'
    var n: Array<String> = Names(1);
    n = Names(3);
    ArrayDropOwnedStrings(n);
PGY
program take_after_rebind <<'PGY'
    var n: Array<String> = Names(1);
    n = Names(2);
    Log(ToString(Take(n)));
PGY
program take_after_rebind_in_branch <<'PGY'
    var n: Array<String> = Names(1);
    n = Names(2);
    if ArrayLength(n) > 1 {
        Log(ToString(Take(n)));
    }
PGY
program dropped_then_loop <<'PGY'
    var n: Array<String> = Names(1);
    ArrayDropOwnedStrings(n);
    var i: Int = 0;
    while i < 1 {
        n = Clone(Names(2));
        i = i + 1;
    }
    Log(JoinAll(n));
PGY
program moved_then_loop <<'PGY'
    var n: Array<String> = Names(1);
    var k: Array<String> = n;
    var i: Int = 0;
    while i < 1 {
        n = Names(2);
        i = i + 1;
    }
    Log(JoinAll(n));
    Log(JoinAll(k));
PGY
program taken_then_branch <<'PGY'
    var n: Array<String> = Names(1);
    Log(ToString(Take(n)));
    if ArrayLength(Names(1)) > 5 {
        n = Names(2);
    }
    Log(JoinAll(n));
PGY
program moved_then_rebind <<'PGY'
    var n: Array<String> = Names(1);
    var k: Array<String> = n;
    n = Names(2);
    Log(JoinAll(n));
    Log(JoinAll(k));
PGY
program split_moved_then_rebind <<'PGY'
    var n: Array<String> = Split("a,b", ",");
    var k: Array<String> = n;
    n = Split("c,d", ",");
    Log(JoinAll(k));
    Log(JoinAll(n));
PGY
program push_after_rebind <<'PGY'
    var n: Array<String> = Names(1);
    n = Names(2);
    ArrayPush(n, "z");
    Log(JoinAll(n));
    Log(n[2]);
PGY
program set_after_rebind <<'PGY'
    var m: Array<String> = Names(2);
    var n: Array<String> = Names(1);
    n = Clone(m);
    ArraySet(n, 0, Concat("a", "b"));
    Log(JoinAll(n));
PGY
program alias_after_rebind <<'PGY'
    var n: Array<String> = Names(1);
    n = Names(2);
    var k: Array<String> = n;
    Log(JoinAll(k));
PGY

MUST_EQUAL=(clone_in_loop_birth clone_branch_birth clone_loop_read_inside)
MUST_REFUSE=(drop_after_rebind take_after_rebind take_after_rebind_in_branch
    dropped_then_loop moved_then_loop taken_then_branch)
EQUAL_OR_REFUSED=(call_straight call_if call_loop loop_read_inside
    empty_then_call clone_straight clone_clone clone_loop split_branch
    moved_then_rebind split_moved_then_rebind moved_then_branch_clone
    taken_then_branch_clone dropped_then_branch_clone)
SAFE_OR_REFUSED=(push_after_rebind set_after_rebind alias_after_rebind
    push_after_branch_clone)

# compile NAME LEG FLAGS...: prints "refused" for the compiler's own
# fail-closed exit 1, "built" for an artifact. Anything else fails the gate.
compile() {
    local name="$1" leg="$2" stem status
    shift 2
    stem="$WORK_DIR/$name-$leg"
    status=0
    (cd "$ROOT_DIR" && PGY_SELF_DRIVER_BIN="$DRIVER" "$PGY" "$WORK_REL/$name.pgy" "$@") \
        >"$stem.compile.log" 2>&1 || status=$?
    if [[ "$status" == 0 ]]; then
        echo built
        return
    fi
    [[ "$status" == 1 ]] || { cat "$stem.compile.log" >&2; fail "$leg exited $status on $name"; }
    grep -Eq '^pgy: [0-9]+ error\(s\); aborting$|^pgy: self-host driver failed \(exit 1\) |^pgy: self-host source LLVM intent failed with code 1$' \
        "$stem.compile.log" || { cat "$stem.compile.log" >&2; fail "$leg failed on $name without a refusal"; }
    echo refused
}

# run NAME LEG EXE: the program's stdout and exit status.
run() {
    local stem="$WORK_DIR/$1-$2" status=0
    (export ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1
     "$3" >"$stem.out" 2>"$stem.err" </dev/null) || status=$?
    if [[ "$2" == default-c && "$status" != 0 ]]; then
        cat "$stem.err" >&2
        fail "$1 default C exited $status under ASan and UBSan"
    fi
    printf 'exit=%s\n' "$status" >>"$stem.out"
    tr -d '\r' <"$stem.out" | od -An -c
}

# leg NAME LEG: "refused" or the program's output on that leg. The default
# C leg builds the emitted C with ASan and UBSan. A failure inside a command
# substitution exits that subshell, so each caller checks the status.
leg() {
    local name="$1" which="$2" stem="$WORK_DIR/$1-$2" built
    case "$which" in
        native) built="$(compile "$name" native --native-pipeline --backend=c -o "$WORK_REL/$name-native.exe")" || exit 1 ;;
        default-llvm) built="$(compile "$name" default-llvm --backend=llvm -o "$WORK_REL/$name-default-llvm.exe")" || exit 1 ;;
        default-c) built="$(compile "$name" default-c --backend=c --emit-c -o "$WORK_REL/$name-default-c.c")" || exit 1 ;;
    esac
    if [[ "$built" == refused ]]; then
        echo refused
        return
    fi
    if [[ "$which" == default-c ]]; then
        (cd "$ROOT_DIR" && "$SANITIZE_CC" -x c -std=c11 -O1 -g -fno-omit-frame-pointer \
            -fsanitize=address,undefined -fno-sanitize-recover=undefined \
            -fwrapv -fno-strict-aliasing -D_POSIX_C_SOURCE=200809L -D_XOPEN_SOURCE=700 \
            -Isrc -Isrc/runtime -pthread "$stem.c" -o "$stem.exe" -lm) >"$stem.cc.log" 2>&1 ||
            { cat "$stem.cc.log" >&2; fail "$name default C did not build with ASan and UBSan"; }
    fi
    run "$name" "$which" "$stem.exe"
}

for name in "${MUST_EQUAL[@]}"; do
    native="$(leg "$name" native)"
    [[ "$native" != refused ]] || fail "native refused $name"
    for which in default-c default-llvm; do
        got="$(leg "$name" "$which")"
        [[ "$got" != refused ]] || { cat "$WORK_DIR/$name-$which.compile.log" >&2; fail "$which refused $name"; }
        [[ "$got" == "$native" ]] || fail "$which ran $name unlike native: native [$native] $which [$got]"
    done
    echo "[$LABEL] equal $name"
done
for name in "${MUST_REFUSE[@]}"; do
    for which in native default-c default-llvm; do
        got="$(leg "$name" "$which")"
        [[ "$got" == refused ]] || fail "$which admitted $name"
    done
    echo "[$LABEL] refused $name"
done
for name in "${EQUAL_OR_REFUSED[@]}"; do
    native="$(leg "$name" native)"
    [[ "$native" != refused ]] || fail "native refused $name"
    for which in default-c default-llvm; do
        got="$(leg "$name" "$which")"
        [[ "$got" == refused || "$got" == "$native" ]] ||
            fail "$which ran $name unlike native: native [$native] $which [$got]"
    done
    echo "[$LABEL] equal or refused $name"
done
for name in "${SAFE_OR_REFUSED[@]}"; do
    got="$(leg "$name" default-c)"
    echo "[$LABEL] safe or refused $name"
done
echo "[$LABEL] PASS: ${#MUST_EQUAL[@]} equal, ${#MUST_REFUSE[@]} refused, ${#EQUAL_OR_REFUSED[@]} equal or refused, ${#SAFE_OR_REFUSED[@]} safe or refused"
