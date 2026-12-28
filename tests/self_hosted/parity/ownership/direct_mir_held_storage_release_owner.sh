#!/usr/bin/env bash
# A local's scope-exit release goes when another place still names the storage
# (owned_held_release_owner.pgy). A record built from the local, or forwarded
# by a call, may be given to an `own` formal, pushed into an Array the caller
# sees, wrapped in a returned Option, or kept past one pass of a loop. A
# growth through one name leaves the others with the old backing
# (owned_storage_growth_owner.pgy). An `own` formal its callee only reads
# takes nothing: the caller still ends that storage. A local bound again ends
# the value it had (owned_storage_rebind_owner.pgy), and a new value given
# straight to a reader ends there (owned_operand_retirement_owner.pgy).
# Each program prints its stdout on the general C and LLVM routes under ASan.
# Those marked 1 also run under LSan. The others show the cost of the rule:
# an `own` formal the callee does not end, or storage inside an Option or a
# record Array, has no release of its own and leaks.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
pgy_prepend_windows_runtime_paths

LABEL="direct-mir-held-storage-release"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
WORK_REL=".tmp/self_hosted/direct_mir_held_storage_release"
WORK_DIR="$ROOT_DIR/$WORK_REL"
CC="${PGY_SELFHOST_CC:-gcc}"; CLANG="${PGY_SELFHOST_CLANG:-clang}"

fail() { echo "[$LABEL] $*" >&2; exit 1; }
pgy_require_runnable_binary_here "$LABEL" "$DRIVER" || exit 1
mkdir -p "$WORK_DIR"
rm -rf "${WORK_DIR:?}"/*

"$CLANG" -g -O0 -fsanitize=address -DPGY_LLVM_ENABLED -D_POSIX_C_SOURCE=200809L -D_XOPEN_SOURCE=700 -D_DEFAULT_SOURCE \
    -std=c11 -pthread -I"$ROOT_DIR/src" -I"$ROOT_DIR/src/runtime" \
    -c "$ROOT_DIR/src/runtime/pgy_runtime_lib.c" -o "$WORK_DIR/runtime.o" 2>"$WORK_DIR/runtime.log" ||
    { cat "$WORK_DIR/runtime.log" >&2; fail "runtime object did not compile"; }

PRELUDE='struct Rows { let label: String; var values: Array<Int>; }
struct Named { let text: String; let count: Int; }
struct Pair { let left: Rows; let count: Int; }

func Seed(value: Int) -> Rows {
    let numbers: Array<Int> = [value];
    return Rows("made", numbers);
}

func Carry(own rows: Rows) -> Rows {
    return rows;
}

func Extended(own rows: Rows, value: Int) -> Rows {
    var values: Array<Int> = rows.values;
    ArrayPush(values, value);
    return Rows(rows.label, values);
}

func First(own rows: Rows) -> Int {
    return rows.values[0];
}

func Text(value: Int) -> String {
    return Concat("n", ToString(value));
}

func Show(own named: Named) -> Int {
    Log(named.text);
    return named.count;
}'

# produce NAME: the program on stdin after the prelude, and its MIR.
produce() {
    { printf '%s\n' "$PRELUDE"; cat; } >"$WORK_DIR/$1.pgy"
    (cd "$ROOT_DIR" && "$DRIVER" --emit-mir-json-verified "$WORK_REL/$1.pgy" -o "$WORK_REL/$1.mir.json") \
        >"$WORK_DIR/$1.producer.log" 2>&1 ||
        { tail -3 "$WORK_DIR/$1.producer.log" >&2; fail "$1: MIR production failed"; }
}

# runs NAME LEAKS STDOUT: LEAKS is 1 when the program must also free all.
runs() {
    local name="$1" leaks="$2" backend status
    produce "$name"
    printf '%s\n' "$3" >"$WORK_DIR/$name.expected"
    for backend in c llvm; do
        (cd "$ROOT_DIR" && "$DRIVER" "--mir-json-backend=$backend" "$WORK_REL/$name.mir.json" -o "$WORK_REL/$name.$backend") \
            >"$WORK_DIR/$name.$backend.log" 2>&1 ||
            { tail -3 "$WORK_DIR/$name.$backend.log" >&2; fail "$backend refused $name"; }
        if [[ "$backend" == c ]]; then
            "$CC" -x c -std=c11 -O0 -g -fsanitize=address,undefined -fno-omit-frame-pointer -D_POSIX_C_SOURCE=200809L \
                -I"$ROOT_DIR/src" -I"$ROOT_DIR/src/runtime" -pthread "$WORK_DIR/$name.c" -o "$WORK_DIR/$name-c.exe" -lm \
                >"$WORK_DIR/$name.c.build" 2>&1 || { cat "$WORK_DIR/$name.c.build" >&2; fail "C of $name did not compile"; }
        else
            sed -E 's/^(define [^{]*\))([^{]*)\{[[:space:]]*$/\1\2 sanitize_address {/' "$WORK_DIR/$name.llvm" >"$WORK_DIR/$name.ll"
            "$CLANG" -g -O0 -fsanitize=address -x ir "$WORK_DIR/$name.ll" -x none "$WORK_DIR/runtime.o" -pthread -lm \
                -o "$WORK_DIR/$name-llvm.exe" >"$WORK_DIR/$name.llvm.build" 2>&1 ||
                { cat "$WORK_DIR/$name.llvm.build" >&2; fail "LLVM of $name did not compile"; }
        fi
        status=0
        ASAN_OPTIONS="detect_leaks=$leaks:halt_on_error=1" LSAN_OPTIONS=use_stacks=0:use_registers=0 \
            "$WORK_DIR/$name-$backend.exe" </dev/null >"$WORK_DIR/$name.$backend.raw" 2>"$WORK_DIR/$name.$backend.err" || status=$?
        [[ "$status" == 0 ]] && ! grep -Eq 'ERROR: (Address|Leak)Sanitizer|runtime error:' "$WORK_DIR/$name.$backend.err" ||
            { cat "$WORK_DIR/$name.$backend.err" >&2; fail "$name: $backend run failed with status $status"; }
        tr -d '\r' <"$WORK_DIR/$name.$backend.raw" | cmp -s "$WORK_DIR/$name.expected" - ||
            { cat "$WORK_DIR/$name.$backend.raw" >&2; fail "$name: $backend printed other output"; }
    done
}

runs built_then_consumed 0 $'made 2 4' <<'PGY'
func Main() -> Void {
    let numbers: Array<Int> = [7];
    let rows: Rows = Rows("made", numbers);
    let last: Rows = Extended(rows, 4);
    Log("${last.label} ${ArrayLength(last.values)} ${last.values[1]}");
}
PGY

runs forwarded_then_consumed 0 $'made 2 4' <<'PGY'
func Main() -> Void {
    let rows: Rows = Seed(7);
    let first: Rows = Carry(rows);
    let last: Rows = Extended(first, 4);
    Log("${last.label} ${ArrayLength(last.values)} ${last.values[1]}");
}
PGY

runs either_definition_consumed 0 $'8 7' <<'PGY'
func Pick(flag: Bool) -> Int {
    let one: Rows = Seed(7);
    let other: Rows = Seed(8);
    var first: Rows = Carry(one);
    if flag { first = Carry(other); }
    let last: Rows = Extended(first, 4);
    return last.values[0];
}

func Main() -> Void {
    Log("${Pick(true)} ${Pick(false)}");
}
PGY

runs consumed_each_pass 0 $'6' <<'PGY'
func Main() -> Void {
    var index: Int = 0;
    var total: Int = 0;
    while index < 3 {
        let rows: Rows = Seed(index);
        let first: Rows = Carry(rows);
        let last: Rows = Extended(first, 4);
        total = total + ArrayLength(last.values);
        index = index + 1;
    }
    Log("${total}");
}
PGY

runs pushed_into_result 0 $'1 7' <<'PGY'
func Kept() -> Array<Pair> {
    var all: Array<Pair> = [];
    let rows: Rows = Seed(7);
    let first: Pair = Pair(rows, 1);
    ArrayPush(all, first);
    return all;
}

func Main() -> Void {
    let all: Array<Pair> = Kept();
    let one: Pair = all[0];
    Log("${ArrayLength(all)} ${one.left.values[0]}");
}
PGY

runs set_into_result 0 $'9' <<'PGY'
func Swapped() -> Array<Rows> {
    var all: Array<Rows> = [];
    ArrayPush(all, Seed(7));
    let numbers: Array<Int> = [9];
    let rows: Rows = Rows("set", numbers);
    ArraySet(all, 0, rows);
    return all;
}

func Main() -> Void {
    let all: Array<Rows> = Swapped();
    let one: Rows = all[0];
    Log("${one.values[0]}");
}
PGY

runs wrapped_in_result 0 $'7' <<'PGY'
func Kept() -> Option<Rows> {
    let rows: Rows = Seed(7);
    let first: Rows = Carry(rows);
    return Some(first);
}

func Main() -> Void {
    let kept: Option<Rows> = Kept();
    if IsSome(kept) {
        let one: Rows = UnwrapOption(kept);
        Log("${one.values[0]}");
    }
}
PGY

runs text_rebuilt_by_callee 0 $'n7 8' <<'PGY'
func Bumped(own named: Named) -> Named {
    return Named(named.text, named.count + 1);
}

func Made(value: Int) -> Named {
    let text: String = Text(value);
    let named: Named = Named(text, value);
    let last: Named = Bumped(named);
    return last;
}

func Main() -> Void {
    let one: Named = Made(7);
    Log("${one.text} ${one.count}");
}
PGY

runs text_pushed_into_result 0 $'n7 1' <<'PGY'
func Collected() -> Array<Named> {
    var all: Array<Named> = [];
    let text: String = Text(7);
    let named: Named = Named(text, 1);
    ArrayPush(all, named);
    return all;
}

func Main() -> Void {
    let all: Array<Named> = Collected();
    let one: Named = all[0];
    Log("${one.text} ${one.count}");
}
PGY

runs pushed_into_inout 0 $'1 7' <<'PGY'
func Fill(inout all: Array<Rows>) -> Void {
    let rows: Rows = Seed(7);
    ArrayPush(all, rows);
}

func Main() -> Void {
    var all: Array<Rows> = [];
    Fill(all);
    let one: Rows = all[0];
    Log("${ArrayLength(all)} ${one.values[0]}");
}
PGY

runs stored_by_callee 0 $'7' <<'PGY'
func Store(inout all: Array<Rows>, one: Rows) -> Void {
    ArrayPush(all, one);
}

func Kept(inout all: Array<Rows>) -> Void {
    let rows: Rows = Seed(7);
    Store(all, rows);
}

func Main() -> Void {
    var all: Array<Rows> = [];
    Kept(all);
    let one: Rows = all[0];
    Log("${one.values[0]}");
}
PGY

runs text_kept_in_inout_member 0 $'n9 1' <<'PGY'
func Rename(inout named: Named, value: Int) -> Void {
    let text: String = Text(value);
    let made: Named = Named(text, 0);
    named = Named(made.text, named.count);
}

func Main() -> Void {
    var named: Named = Named("first", 1);
    Rename(named, 9);
    Log("${named.text} ${named.count}");
}
PGY

runs two_holders_one_leaves 0 $'7\n7' <<'PGY'
func Kept() -> Array<Rows> {
    var all: Array<Rows> = [];
    let numbers: Array<Int> = [7];
    let one: Rows = Rows("one", numbers);
    let two: Rows = Rows("two", numbers);
    ArrayPush(all, one);
    Log("${two.values[0]}");
    return all;
}

func Main() -> Void {
    let all: Array<Rows> = Kept();
    let one: Rows = all[0];
    Log("${one.values[0]}");
}
PGY

runs kept_past_the_pass 0 $'0\n1\n2' <<'PGY'
func Main() -> Void {
    let start: Array<Int> = [0];
    var last: Rows = Rows("start", start);
    var pass: Int = 0;
    while pass < 3 {
        Log("${last.values[0]}");
        let numbers: Array<Int> = [pass + 1];
        last = Rows("made", numbers);
        pass = pass + 1;
    }
}
PGY

runs grown_through_the_result 0 $'made 5 8' <<'PGY'
func Main() -> Void {
    let rows: Rows = Seed(7);
    var first: Rows = Carry(rows);
    ArrayPush(first.values, 4);
    ArrayPush(first.values, 5);
    ArrayPush(first.values, 6);
    ArrayPush(first.values, 8);
    Log("${first.label} ${ArrayLength(first.values)} ${first.values[4]}");
}
PGY

runs read_by_callee 1 $'0\n1\n2\n3' <<'PGY'
func Main() -> Void {
    var pass: Int = 0;
    var total: Int = 0;
    while pass < 3 {
        let numbers: Array<Int> = [pass];
        let rows: Rows = Rows("made", numbers);
        let first: Int = First(rows);
        Log("${first}");
        total = total + first;
        pass = pass + 1;
    }
    Log("${total}");
}
PGY

runs read_while_shared 1 $'3 3' <<'PGY'
func Main() -> Void {
    let numbers: Array<Int> = [3];
    let one: Rows = Rows("one", numbers);
    let two: Rows = Rows("two", numbers);
    let first: Int = First(one);
    Log("${two.values[0]} ${first}");
}
PGY

runs read_through_two_callees 1 $'3' <<'PGY'
func Outer(own rows: Rows) -> Int {
    return First(rows);
}

func Main() -> Void {
    let numbers: Array<Int> = [3];
    let rows: Rows = Rows("made", numbers);
    let first: Int = Outer(rows);
    Log("${first}");
}
PGY

runs text_read_by_callee 1 $'n0\nn1\n1' <<'PGY'
func Main() -> Void {
    var pass: Int = 0;
    var total: Int = 0;
    while pass < 2 {
        let text: String = Text(pass);
        let named: Named = Named(text, pass);
        let count: Int = Show(named);
        total = total + count;
        pass = pass + 1;
    }
    Log("${total}");
}
PGY

# A variable that is bound again ends the value it had. The new value is
# stored first, so the last reader of the old one has already run.
runs bound_again 1 $'n1 2 1\nn2 3 2\nn3 4 3\n0 end' <<'PGY'
func Main() -> Void {
    var numbers: Array<Int> = [1];
    var rows: Rows = Seed(0);
    var index: Int = 1;
    while index < 4 {
        numbers = [index, index + 1];
        rows = Rows(Text(index), [index]);
        Log("${rows.label} ${numbers[1]} ${rows.values[0]}");
        index = index + 1;
    }
    numbers = [];
    rows = Rows("end", []);
    Log("${ArrayLength(rows.values)} ${rows.label}");
}
PGY

# A value that names another local when it is bound has no such proof yet, so
# every value of both locals stays allocated.
runs bound_again_from_a_local 0 $'1 end' <<'PGY'
func Main() -> Void {
    var numbers: Array<Int> = [1];
    var rows: Rows = Seed(0);
    numbers = [2];
    rows = Rows("end", numbers);
    Log("${ArrayLength(rows.values)} ${rows.label}");
}
PGY

# A new value given straight to a call or a read that keeps nothing of it has
# no local to end it. The reader ends it after its own result is computed.
runs given_to_a_reader 1 $'6\n9\n2\n8\nn5!\n4\n1\n2' <<'PGY'
func Numbers(value: Int) -> Array<Int> { return [value, value + 1]; }
func Sum(numbers: Array<Int>) -> Int {
    var total: Int = 0;
    for number in numbers { total = total + number; }
    return total;
}
func Label(rows: Rows) -> String { return Concat(rows.label, "!"); }
func Doubled(numbers: Array<Int>) -> Array<Int> { return [numbers[0] * 2, numbers[1] * 2]; }
func Main() -> Void {
    Log(Sum([1, 2, 3]));
    Log(Sum(Numbers(4)));
    Log(ArrayLength(Numbers(2)));
    Log(Numbers(7)[1]);
    Log(Label(Rows(Text(5), [5])));
    Log(Doubled(Doubled(Numbers(1)))[0]);
    var index: Int = 0;
    while index < 3 {
        if index > 0 && Sum(Numbers(index)) > 2 { Log(index); }
        index = index + 1;
    }
}
PGY

# What a reader hands back may be part of what it was given, so the argument
# stays. A second holder of the old value keeps it past the new binding.
runs kept_by_another_holder 0 $'n4\nn6\n8\n5 1\n1 7' <<'PGY'
func LabelOf(rows: Rows) -> String { return rows.label; }
func Same(numbers: Array<Int>) -> Array<Int> { return numbers; }
func Numbers(value: Int) -> Array<Int> { return [value, value + 1]; }
func Main() -> Void {
    let first: String = LabelOf(Rows(Text(4), [4]));
    let second: String = Rows(Text(6), [6]).label;
    Log(first);
    Log(second);
    let kept: Array<Int> = Same(Numbers(7));
    Log(kept[1]);
    var numbers: Array<Int> = [5];
    let rows: Rows = Rows("held", numbers);
    numbers = [1];
    Log("${rows.values[0]} ${numbers[0]}");
    var again: Array<Int> = [1];
    let other: Array<Int> = again;
    again = [7];
    Log("${other[0]} ${again[0]}");
}
PGY

echo "[$LABEL] 23 programs run under ASan on C and LLVM, 6 of them without a leak: PASS"
