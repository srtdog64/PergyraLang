#!/usr/bin/env bash
# The general direct-MIR route emits List<Int|String>, Set<Int|String> and
# Queue<Int|String> values: ListNew, ListPush, ListGet, ListSet, ListRemove,
# ListSize and `for x in xs`; SetNew, SetAdd, SetHas, SetRemove and SetSize;
# QueueNew, QueuePush, QueuePop, QueueSize and QueueEmpty; and `[a, b]` or
# `{a, b}` literals and empty `[]` or `{}` where a declaration fixes the
# collection type. They run on routine locals, parameters by value and
# `inout`, and results. The general LLVM route refused every List, Set<Int>,
# Queue and collection literal program before.
# Each positive runs on native C/LLVM, the default C/LLVM routes and the
# general emitter's C backend with the same stdout, and the general emitter's
# C and LLVM run under ASan with no memory error and no leak: ListSet and
# ListRemove free the old String element while fresh String operands and Set
# keys are retired after the runtime copies or reads them, a popped String is
# owned by the caller like any fresh String, and each List, Set and Queue
# value a routine creates is dropped with the Strings it holds at the
# routine's exits unless it is returned, and before each fresh rebind,
# including a rebind to a call's fresh result and one inside a loop. Both
# native backends still leak it. A String a List lends stays valid: a local
# bound to one keeps the List alive when it is returned or when the List's
# definition runs again in a loop; those two programs list their exact leak.
# A collection result runs on every leg but default C, whose MIR-to-AST round
# trip refuses a collection local bound to a call result on its own.
# Each negative neighbour runs on native LLVM and stays refused by the default
# LLVM route with a CODEGEN ERROR naming the collection type it does not
# emit: a List<Double>, Set<Double> or Queue<Double> local and an `inout`
# parameter of each; and a fresh String element past a literal's 60th, whose
# retirement bit one Int does not hold.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
source "$ROOT_DIR/tests/self_hosted/parity/linked_runtime_compile_profile_owner.sh"
pgy_selfhost_select_linked_runtime_compile_profile
pgy_prepend_windows_runtime_paths

LABEL="direct-mir-general-route-collection-value"
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
WORK_REL=".tmp/self_hosted/direct_mir_general_route_collection_value"
WORK_DIR="$ROOT_DIR/$WORK_REL"
CC="${PGY_SELFHOST_CC:-gcc}"
CLANG="${PGY_SELFHOST_CLANG:-clang}"
LEGS=(native-c native-llvm default-c default-llvm direct-c)

fail() { echo "[$LABEL] $*" >&2; exit 1; }
pgy_require_runnable_binary_here "$LABEL" "$PGY" || exit 1
pgy_require_runnable_binary_here "$LABEL" "$DRIVER" || exit 1

command -v "$CLANG" >/dev/null 2>&1 || fail "missing LLVM compiler: $CLANG"

rm -rf "$WORK_DIR"
mkdir -p "$WORK_DIR"

source "$ROOT_DIR/tests/ownership/sanitizer_liveness_controls.bash"

pgy_lsan_calibrate "$WORK_DIR" c "$CC" detect_leaks=1:halt_on_error=1 use_stacks=0:use_registers=0:exitcode=0 0 -fsanitize=address || fail "C sanitizer liveness calibration failed"
pgy_lsan_calibrate "$WORK_DIR" llvm "$CLANG" detect_leaks=1:halt_on_error=1 use_stacks=0:use_registers=0:exitcode=0 0 -fsanitize=address || fail "LLVM sanitizer liveness calibration failed"

# The general LLVM leg links the raw collection exports of the runtime.
runtime_object="$WORK_DIR/pgy-runtime-lib.o"
"$CLANG" "${PGY_SELFHOST_RUNTIME_C_COMPILE_FLAGS[@]}" -I"$ROOT_DIR/src" -I"$ROOT_DIR/src/runtime" \
    -c "$ROOT_DIR/src/runtime/pgy_runtime_lib.c" -o "$runtime_object" >"$WORK_DIR/runtime.log" 2>&1 ||
    { cat "$WORK_DIR/runtime.log" >&2; fail "LLVM runtime object did not compile"; }

cat >"$WORK_DIR/list_int.pgy" <<'PGY'
func Main() -> Void {
    var xs: List<Int> = ListNew();
    var i: Int = 0;
    while i < 5 {
        ListPush(xs, i * 3);
        i = i + 1;
    }
    ListSet(xs, 2, 100);
    ListRemove(xs, 0);
    var sum: Int = 0;
    for x in xs {
        sum = sum + x;
    }
    Log(sum);
    Log(ListSize(xs));
    Log(ListGet(xs, 1));
}
PGY

cat >"$WORK_DIR/list_string.pgy" <<'PGY'
func Main() -> Void {
    var names: List<String> = ListNew();
    ListPush(names, "a");
    ListPush(names, Concat("b", "c"));
    ListSet(names, 0, Concat("d", "e"));
    for name in names {
        Log(name);
    }
    ListRemove(names, 1);
    ListPush(names, ToString(42));
    Log(ListSize(names));
    Log(ListGet(names, 0));
    Log(ListGet(names, 1));
}
PGY

cat >"$WORK_DIR/list_double.pgy" <<'PGY'
func Main() -> Void {
    var xs: List<Double> = ListNew();
    ListPush(xs, 1.5);
    Log(ListSize(xs));
}
PGY

# A List, Set and Queue defined in a loop body is released before each new
# pass; a List is released on both exits of a routine.
cat >"$WORK_DIR/loop_body.pgy" <<'PGY'
func Main() -> Void {
    var i: Int = 0;
    var total: Int = 0;
    while i < 4 {
        var q: Queue<String> = QueueNew();
        QueuePush(q, ToString(i));
        QueuePush(q, "x");
        total = total + StringLength(QueuePop(q));
        var s: Set<Int> = SetNew();
        SetAdd(s, i);
        total = total + SetSize(s);
        var xs: List<String> = ListNew();
        ListPush(xs, Concat("p", ToString(i)));
        total = total + ListSize(xs);
        i = i + 1;
    }
    Log(total);
}
PGY

cat >"$WORK_DIR/early_return.pgy" <<'PGY'
func Count(n: Int) -> Int {
    var xs: List<Int> = ListNew();
    ListPush(xs, n);
    if n > 2 {
        return ListSize(xs) + 10;
    }
    ListPush(xs, n + 1);
    return ListSize(xs);
}

func Main() -> Void {
    Log(Count(1));
    Log(Count(5));
}
PGY

# The loop variable borrows each element; the List is still released.
cat >"$WORK_DIR/loan_loop_variable.pgy" <<'PGY'
func Main() -> Void {
    var xs: List<String> = ListNew();
    ListPush(xs, Concat("a", "b"));
    ListPush(xs, "c");
    var total: Int = 0;
    for s in xs {
        total = total + StringLength(s);
    }
    Log(total);
}
PGY

# A bound element returned keeps the List alive: the old route freed it
# before the caller printed it.
# An Array<String> push of a ListGet element stores its own copy (the
# owned-push receipt); ListSet then frees the List's String, and out[0] still
# reads the copy.
cp "$ROOT_DIR/tests/cases/unknown_string_store/list_get_pushed_then_set_copied_valid.pgy" \
    "$WORK_DIR/list_element_pushed_copy.pgy"

cat >"$WORK_DIR/loan_returned.pgy" <<'PGY'
func Pick() -> String {
    var xs: List<String> = ListNew();
    ListPush(xs, Concat("pi", "ck"));
    let s: String = ListGet(xs, 0);
    return s;
}

func Main() -> Void {
    Log(Pick());
}
PGY

# The List is defined in a loop body and its element outlives the pass.
cat >"$WORK_DIR/loan_loop.pgy" <<'PGY'
func Main() -> Void {
    var last: String = "none";
    var i: Int = 0;
    while i < 3 {
        var xs: List<String> = ListNew();
        ListPush(xs, ToString(i * 7));
        last = ListGet(xs, 0);
        i = i + 1;
    }
    Log(last);
}
PGY

cat >"$WORK_DIR/list_param.pgy" <<'PGY'
func Total(xs: List<Int>) -> Int {
    return ListSize(xs) + ListGet(xs, 0);
}

func Main() -> Void {
    var xs: List<Int> = ListNew();
    ListPush(xs, 4);
    Log(Total(xs));
}
PGY

# `first` borrows items[0] and Replace's ListSet frees it, so the compiler
# copies `first` where it is defined.
cat >"$WORK_DIR/list_inout.pgy" <<'PGY'
func Replace(inout items: List<String>) -> Void {
    ListSet(items, 0, ToString(99));
    ListPush(items, Concat("ta", "il"));
}

func Main() -> Void {
    var items: List<String> = ListNew();
    ListPush(items, ToString(5));
    ListPush(items, "b");
    let first: String = ListGet(items, 0);
    Replace(items);
    Log(first);
    Log(ListGet(items, 0));
    Log(ListGet(items, 2));
    Log(ListSize(items));
}
PGY

cat >"$WORK_DIR/list_result.pgy" <<'PGY'
func Make(n: Int) -> List<Int> {
    var xs: List<Int> = ListNew();
    var i: Int = 0;
    while i < n {
        ListPush(xs, i * 10);
        i = i + 1;
    }
    return xs;
}

func Words(n: Int) -> List<String> {
    var ws: List<String> = ListNew();
    var i: Int = 0;
    while i < n {
        ListPush(ws, ToString(i) + "w");
        i = i + 1;
    }
    return ws;
}

func Main() -> Void {
    var xs: List<Int> = Make(3);
    ListPush(xs, 7);
    Log(ListGet(xs, 2));
    Log(ListSize(xs));
    xs = Make(2);
    Log(ListSize(xs));
    var ws: List<String> = Words(2);
    ws = Words(3);
    Log(ListGet(ws, 2));
    var i: Int = 0;
    while i < 2 {
        ws = Words(i + 1);
        i = i + 1;
    }
    Log(ListSize(ws));
}
PGY

cat >"$WORK_DIR/list_inout_double.pgy" <<'PGY'
func Scale(inout items: List<Double>) -> Void {
    ListSet(items, 0, 2.5);
}

func Main() -> Void {
    var items: List<Double> = ListNew();
    ListPush(items, 1.0);
    Scale(items);
    Log(ListSize(items));
}
PGY

cat >"$WORK_DIR/set_int.pgy" <<'PGY'
func Main() -> Void {
    var seen: Set<Int> = SetNew();
    var i: Int = 0;
    while i < 5 {
        SetAdd(seen, i * 2);
        SetAdd(seen, i * 2);
        i = i + 1;
    }
    SetRemove(seen, 4);
    Log(SetSize(seen));
    if SetHas(seen, 6) {
        Log("six");
    }
    if !SetHas(seen, 4) {
        Log("no four");
    }
}
PGY

cat >"$WORK_DIR/set_string.pgy" <<'PGY'
func Main() -> Void {
    var names: Set<String> = SetNew();
    SetAdd(names, "a");
    SetAdd(names, Concat("b", "c"));
    SetAdd(names, Concat("b", "c"));
    SetAdd(names, ToString(42));
    SetRemove(names, Concat("4", "2"));
    Log(SetSize(names));
    if SetHas(names, Concat("b", "c")) {
        Log("bc");
    }
    if !SetHas(names, "42") {
        Log("no 42");
    }
}
PGY

cat >"$WORK_DIR/set_param.pgy" <<'PGY'
func Count(values: Set<Int>, key: Int) -> Int {
    if SetHas(values, key) {
        return SetSize(values);
    }
    return 0;
}

func AddAll(inout names: Set<String>, n: Int) -> Void {
    var i: Int = 0;
    while i < n {
        SetAdd(names, ToString(i));
        i = i + 1;
    }
    SetRemove(names, "0");
}

func Main() -> Void {
    var values: Set<Int> = SetNew();
    SetAdd(values, 7);
    SetAdd(values, 9);
    Log(Count(values, 9));
    var other: Set<Int> = SetNew();
    SetAdd(other, 1);
    Log(Count(other, 8));
    var names: Set<String> = SetNew();
    AddAll(names, 3);
    Log(SetSize(names));
    if SetHas(names, "2") {
        Log("two");
    }
}
PGY

cat >"$WORK_DIR/set_result.pgy" <<'PGY'
func Evens(n: Int) -> Set<Int> {
    var values: Set<Int> = SetNew();
    var i: Int = 0;
    while i < n {
        SetAdd(values, i * 2);
        i = i + 1;
    }
    return values;
}

func Main() -> Void {
    var values: Set<Int> = Evens(4);
    SetAdd(values, 3);
    Log(SetSize(values));
    if SetHas(values, 6) {
        Log("six");
    }
}
PGY

cat >"$WORK_DIR/set_double.pgy" <<'PGY'
func Main() -> Void {
    var values: Set<Double> = SetNew();
    SetAdd(values, 1.5);
    Log(SetSize(values));
}
PGY

cat >"$WORK_DIR/set_inout_double.pgy" <<'PGY'
func Widen(inout values: Set<Double>) -> Void {
    SetAdd(values, 2.5);
}

func Main() -> Void {
    var values: Set<Double> = SetNew();
    SetAdd(values, 1.0);
    Widen(values);
    Log(SetSize(values));
}
PGY

cat >"$WORK_DIR/queue_int.pgy" <<'PGY'
func Main() -> Void {
    var q: Queue<Int> = QueueNew();
    if QueueEmpty(q) {
        Log("empty");
    }
    var i: Int = 0;
    while i < 10 {
        QueuePush(q, i);
        i = i + 1;
    }
    var total: Int = 0;
    i = 0;
    while i < 4 {
        total = total + QueuePop(q);
        i = i + 1;
    }
    while i < 24 {
        QueuePush(q, i * 10);
        i = i + 1;
    }
    Log(QueueSize(q));
    while !QueueEmpty(q) {
        let value: Int = QueuePop(q);
        if value == 40 {
            QueuePush(q, 1);
        }
        total = total + value;
    }
    Log(total);
    Log(QueueSize(q));
}
PGY

cat >"$WORK_DIR/queue_string.pgy" <<'PGY'
func Main() -> Void {
    var q: Queue<String> = QueueNew();
    QueuePush(q, "a");
    QueuePush(q, Concat("b", "c"));
    QueuePush(q, ToString(42));
    let first: String = QueuePop(q);
    Log(first);
    QueuePush(q, first);
    Log(QueuePop(q));
    Log(Concat(QueuePop(q), "!"));
    Log(QueueSize(q));
    let last: String = QueuePop(q);
    Log(last);
    if QueueEmpty(q) {
        Log("drained");
    }
}
PGY

cat >"$WORK_DIR/queue_param.pgy" <<'PGY'
func Count(values: Queue<Int>) -> Int {
    return QueueSize(values);
}

func Rotate(inout jobs: Queue<String>) -> String {
    let head: String = QueuePop(jobs);
    QueuePush(jobs, Concat(head, "+"));
    return head;
}

func Main() -> Void {
    var values: Queue<Int> = QueueNew();
    QueuePush(values, 3);
    QueuePush(values, 4);
    Log(Count(values));
    var jobs: Queue<String> = QueueNew();
    QueuePush(jobs, "x");
    QueuePush(jobs, "y");
    let taken: String = Rotate(jobs);
    Log(taken);
    Log(QueueSize(jobs));
    Log(QueuePop(jobs));
    Log(QueuePop(jobs));
}
PGY

cat >"$WORK_DIR/queue_result.pgy" <<'PGY'
func Countdown(n: Int) -> Queue<Int> {
    var values: Queue<Int> = QueueNew();
    var i: Int = n;
    while i > 0 {
        QueuePush(values, i);
        i = i - 1;
    }
    return values;
}

func Main() -> Void {
    var values: Queue<Int> = Countdown(3);
    QueuePush(values, 9);
    Log(QueueSize(values));
    let head: Int = QueuePop(values);
    Log(head);
}
PGY

cat >"$WORK_DIR/queue_double.pgy" <<'PGY'
func Main() -> Void {
    var values: Queue<Double> = QueueNew();
    QueuePush(values, 1.5);
    Log(QueueSize(values));
}
PGY

cat >"$WORK_DIR/queue_inout_double.pgy" <<'PGY'
func Widen(inout values: Queue<Double>) -> Void {
    QueuePush(values, 2.5);
}

func Main() -> Void {
    var values: Queue<Double> = QueueNew();
    QueuePush(values, 1.0);
    Widen(values);
    Log(QueueSize(values));
}
PGY

cat >"$WORK_DIR/literal_list.pgy" <<'PGY'
func Count(items: List<Int>) -> Int {
    return ListSize(items) * 100 + ListGet(items, ListSize(items) - 1);
}

func Main() -> Void {
    var nums: List<Int> = [3, 4, 5];
    Log(ListSize(nums) * 10 + ListGet(nums, 2));
    var more: List<Int> = [9];
    ListPush(more, 8);
    Log(ListGet(more, 0) * 10 + ListGet(more, 1));
    let counted: List<Int> = [1, 2, 7];
    Log(Count(counted));
    nums = [];
    Log(ListSize(nums));
    let label: String = "c";
    var names: List<String> = ["a" + "b", label, ToString(42) + "!"];
    Log(ListGet(names, 0));
    Log(ListGet(names, 2));
    let empty: List<String> = [];
    Log(ListSize(empty) + ListSize(names));
}
PGY

cat >"$WORK_DIR/literal_set.pgy" <<'PGY'
func Has(tags: Set<String>, key: String) -> Bool {
    return SetHas(tags, key);
}

func Main() -> Void {
    let seen: Set<Int> = {1, 2, 2, 3};
    Log(SetSize(seen));
    let x: String = "x";
    var tags: Set<String> = {x + "y", x + "y", "z"};
    Log(SetSize(tags));
    if Has(tags, "xy") {
        Log("xy");
    }
    let single: Set<String> = {"q"};
    if Has(single, "q") {
        Log("q");
    }
    var none: Set<Int> = {};
    SetAdd(none, 4);
    Log(SetSize(none));
    tags = {};
    Log(SetSize(tags));
}
PGY

cat >"$WORK_DIR/literal_queue.pgy" <<'PGY'
func Main() -> Void {
    var q: Queue<Int> = [7, 8];
    Log(QueueSize(q));
    let first: Int = QueuePop(q);
    Log(first * 10 + QueuePop(q));
    let s: String = "a";
    var words: Queue<String> = [s, s + "b", "c"];
    Log(QueuePop(words));
    Log(QueuePop(words));
    let empty: Queue<String> = [];
    Log(QueueSize(empty) + QueueSize(words));
}
PGY

cat >"$WORK_DIR/literal_result.pgy" <<'PGY'
func Pair(n: Int) -> List<Int> {
    let pair: List<Int> = [n, n + 1];
    return pair;
}

func Words(w: String) -> Queue<String> {
    var words: Queue<String> = [w, w + "!"];
    return words;
}

func Main() -> Void {
    let pair: List<Int> = Pair(20);
    Log(ListGet(pair, 0) + ListGet(pair, 1));
    var words: Queue<String> = Words("hi");
    Log(QueuePop(words));
    Log(QueuePop(words));
}
PGY

# A HashMap born in a loop body: the next round's birth releases the last
# round's map, and the early return and the end release the live one. A
# Clone of a map after a loop and one inside a loop are released the same
# way. The general route refused a map born outside the entry block, other
# than a MapNew that no loop runs again, before 2026-12-17.
cat >"$WORK_DIR/map_loop_birth.pgy" <<'PGY'
func Count(ref counts: HashMap<String, Int>, key: String) -> Int {
    if MapHas(counts, key) { return MapGet(counts, key); }
    return 0;
}

func RunRound(seed: Int, stop: Int) -> Int {
    var total: Int = 0;
    var r: Int = 0;
    while r < 5 {
        var counts: HashMap<String, Int> = MapNew();
        MapSet(counts, Concat("k", ToString(seed + r)), r + 1);
        MapSet(counts, "fixed", 7);
        r = r + 1;
        if r == stop { return total + MapSize(counts); }
        if r % 2 == 0 { continue; }
        total = total + Count(counts, "fixed") + MapSize(counts);
    }
    return total;
}

func Main() -> Int {
    var sum: Int = 0;
    var i: Int = 0;
    while i < 6 {
        sum = sum + RunRound(i, i);
        i = i + 1;
    }
    Log(sum);
    var words: HashMap<String, String> = MapNew();
    MapSet(words, "k", Concat("o", "ne"));
    var copied: HashMap<String, String> = Clone(words);
    MapSet(copied, "k", "two");
    Log(MapGet(words, "k"));
    Log(MapGet(copied, "k"));
    var n: Int = 0;
    while n < 3 {
        var twin: HashMap<String, String> = Clone(words);
        MapSet(twin, Concat("n", ToString(n)), "x");
        Log(MapSize(twin));
        n = n + 1;
    }
    return 0;
}
PGY

# 61 String constants: past the 60th, an element that is not fresh takes no
# retirement bit, and a fresh one is refused by name.
wide_words=""
for ((word = 0; word < 61; word++)); do wide_words+="\"w$word\", "; done
printf 'func Main() -> Void {\n    let words: List<String> = ["a" + "b", %s"z"];\n    Log(ListSize(words));\n    Log(ListGet(words, 0));\n    Log(ListGet(words, 61));\n}\n' \
    "$wide_words" >"$WORK_DIR/literal_wide.pgy"
printf 'func Main() -> Void {\n    let words: List<String> = [%s"a" + "b"];\n    Log(ListSize(words));\n}\n' \
    "$wide_words" >"$WORK_DIR/literal_wide_fresh.pgy"

leg_flags() {
    case "$1" in
        native-c) echo "--native-pipeline --backend=c" ;;
        native-llvm) echo "--native-pipeline --backend=llvm" ;;
        default-c) echo "--backend=c" ;;
        default-llvm) echo "--backend=llvm" ;;
        *) fail "unknown leg $1" ;;
    esac
}

# compile NAME LEG: builds WORK_DIR/NAME-LEG.exe, returns the compiler status.
# The direct-c leg is the general emitter's C backend: the self-host MIR of
# NAME projected with --mir-json-backend=c and built with the C compiler.
compile() {
    local name="$1" leg="$2" status=0
    if [[ "$leg" == direct-c ]]; then
        (cd "$ROOT_DIR" && "$DRIVER" --emit-mir-json-verified "$WORK_REL/$name.pgy" \
                -o "$WORK_REL/$name.mir.json" &&
            "$DRIVER" --mir-json-backend=c "$WORK_REL/$name.mir.json" \
                -o "$WORK_REL/$name-direct.c" &&
            ! grep -Fq 'CODEGEN ERROR' "$WORK_REL/$name-direct.c" &&
            "$CC" -std=c11 -D_POSIX_C_SOURCE=200809L -Isrc -Isrc/runtime -pthread \
                "$WORK_REL/$name-direct.c" -o "$WORK_REL/$name-$leg.exe" -lm) \
            >"$WORK_DIR/$name-$leg.compile.log" 2>&1 || status=$?
        return "$status"
    fi
    # shellcheck disable=SC2046
    (cd "$ROOT_DIR" && PGY_SELF_DRIVER_BIN="$DRIVER" \
        "$PGY" "$WORK_REL/$name.pgy" $(leg_flags "$leg") \
        -o "$WORK_REL/$name-$leg.exe") \
        >"$WORK_DIR/$name-$leg.compile.log" 2>&1 || status=$?
    return "$status"
}

# expect_run NAME STDOUT [LEG...]: every leg (default: all five) prints
# STDOUT and exits 0, and the general emitter's C and LLVM print it under
# ASan with leak detection.
expect_run() {
    local name="$1" expected_out="$2" leg status
    shift 2
    local legs=("${LEGS[@]}")
    [[ "$#" -eq 0 ]] || legs=("$@")
    printf '%s\n' "$expected_out" >"$WORK_DIR/$name.expected"
    for leg in "${legs[@]}"; do
        compile "$name" "$leg" ||
            { cat "$WORK_DIR/$name-$leg.compile.log" >&2; fail "$leg did not compile $name"; }
        status=0
        "$WORK_DIR/$name-$leg.exe" >"$WORK_DIR/$name-$leg.out" \
            2>"$WORK_DIR/$name-$leg.err" </dev/null || status=$?
        [[ "$status" == 0 ]] || fail "$leg $name exited $status"
        tr -d '\r' <"$WORK_DIR/$name-$leg.out" >"$WORK_DIR/$name-$leg.out.lf"
        cmp -s "$WORK_DIR/$name.expected" "$WORK_DIR/$name-$leg.out.lf" ||
            { diff -u "$WORK_DIR/$name.expected" "$WORK_DIR/$name-$leg.out.lf" >&2 || true
              fail "$leg $name printed other output"; }
    done
    status=0
    (cd "$ROOT_DIR" && "$CC" -x c -std=c11 -O0 -g -fsanitize=address -fno-omit-frame-pointer \
        -D_POSIX_C_SOURCE=200809L -Isrc -Isrc/runtime -pthread "$WORK_REL/$name-direct.c" \
        -o "$WORK_REL/$name-asan.exe" -lm) >"$WORK_DIR/$name-asan.compile.log" 2>&1 ||
        { cat "$WORK_DIR/$name-asan.compile.log" >&2; fail "$name did not compile with ASan"; }
    (cd "$ROOT_DIR" && "$DRIVER" --mir-json-backend=llvm "$WORK_REL/$name.mir.json" -o "$WORK_REL/$name-direct.ll" &&
        ! grep -Fq 'CODEGEN ERROR' "$WORK_REL/$name-direct.ll") >"$WORK_DIR/$name-llvm.project.log" 2>&1 ||
        { cat "$WORK_DIR/$name-llvm.project.log" >&2; fail "$name: general LLVM projection refused"; }
    sed -E 's/^(define [^{]*\))([^{]*)\{[[:space:]]*$/\1\2 sanitize_address {/' \
        "$WORK_DIR/$name-direct.ll" >"$WORK_DIR/$name-llvm-asan.ll"
    "$CLANG" -g -O0 -fsanitize=address -x ir "$WORK_DIR/$name-llvm-asan.ll" -x none "$runtime_object" -pthread -lm \
        -o "$WORK_DIR/$name-llvm-asan.exe" >"$WORK_DIR/$name-llvm-asan.compile.log" 2>&1 ||
        { cat "$WORK_DIR/$name-llvm-asan.compile.log" >&2; fail "$name: general LLVM did not compile with ASan"; }
    local run leak listed
    for run in asan llvm-asan; do
        status=0
        ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 LSAN_OPTIONS=use_stacks=0:use_registers=0:exitcode=0 \
            "$WORK_DIR/$name-$run.exe" </dev/null \
            2>"$WORK_DIR/$name-$run.err" | tr -d '\r' >"$WORK_DIR/$name-$run.out" || status=$?
        [[ "$status" == 0 ]] && ! grep -q 'ERROR: AddressSanitizer' "$WORK_DIR/$name-$run.err" ||
            { cat "$WORK_DIR/$name-$run.err" >&2; fail "$name failed under $run"; }
        cmp -s "$WORK_DIR/$name.expected" "$WORK_DIR/$name-$run.out" || fail "$name printed other output under $run"
        leak="$(pgy_lsan_exact_summary "$WORK_DIR/$name-$run.err")" ||
            { cat "$WORK_DIR/$name-$run.err" >&2; fail "invalid sanitizer report"; }
        listed="$(known_leak "$name:$run")"
        [[ "$leak" == "$listed" ]] || { cat "$WORK_DIR/$name-$run.err" >&2
            fail "$name: $run leak '$leak' differs from the listed '$listed'"; }
    done
}

# A local bound to a lent String keeps its List alive in these two programs;
# any other leak, or a change in one of these, fails.
known_leak() {
    case "$1" in
        loan_returned:asan | loan_returned:llvm-asan) printf '%s' '133 byte(s) leaked in 2 allocation(s).' ;;
        loan_loop:asan | loan_loop:llvm-asan) printf '%s' '391 byte(s) leaked in 6 allocation(s).' ;;
    esac
}

# expect_named_refusal NAME NATIVE_STDOUT REASON: native LLVM runs NAME, and
# the default LLVM route refuses it with a CODEGEN ERROR naming REASON and
# writes no program.
expect_named_refusal() {
    local name="$1" native_out="$2" reason="$3"
    compile "$name" native-llvm ||
        { cat "$WORK_DIR/$name-native-llvm.compile.log" >&2; fail "native LLVM refused $name"; }
    "$WORK_DIR/$name-native-llvm.exe" </dev/null | tr -d '\r' >"$WORK_DIR/$name-native-llvm.out" ||
        fail "native LLVM $name failed"
    printf '%s\n' "$native_out" | cmp -s - "$WORK_DIR/$name-native-llvm.out" ||
        fail "native LLVM $name printed other output"
    if compile "$name" default-llvm; then
        fail "default LLVM admitted $name"
    fi
    [[ ! -e "$WORK_DIR/$name-default-llvm.exe" ]] ||
        fail "default LLVM wrote a program for refused $name"
    grep -F "CODEGEN ERROR" "$WORK_DIR/$name-default-llvm.compile.log" | grep -Fq "$reason" ||
        { cat "$WORK_DIR/$name-default-llvm.compile.log" >&2
          fail "default LLVM refused $name without naming $reason"; }
}

expect_run list_int $'124\n4\n100'
expect_run list_string $'de\nbc\n2\nde\n42'
expect_run list_param '5'
expect_run loop_body '12'
expect_run early_return $'2\n11'
expect_run loan_loop_variable '3'
expect_run loan_returned 'pick'
expect_run loan_loop '14'
expect_run list_inout $'5\n99\ntail\n3'
expect_run list_result $'20\n4\n2\n2w\n2' native-c native-llvm default-llvm direct-c
expect_run list_element_pushed_copy $'5\n77\n1'

expect_run set_int $'4\nsix\nno four'
expect_run set_string $'2\nbc\nno 42'
expect_run set_param $'2\n0\n2\ntwo'
expect_run set_result $'5\nsix' native-c native-llvm default-llvm direct-c

expect_run queue_int $'empty\n26\n2746\n0'
expect_run queue_string $'a\nbc\n42!\n1\na\ndrained'
expect_run queue_param $'2\nx\n2\ny\nx+'
expect_run queue_result $'4\n3' native-c native-llvm default-llvm direct-c

expect_run literal_list $'35\n98\n307\n0\nab\n42!\n3'
expect_run literal_set $'3\n2\nxy\nq\n1\n0'
expect_run literal_queue $'2\n78\na\nab\n1'
expect_run literal_result $'41\nhi\nhi!' native-c native-llvm default-llvm direct-c
expect_run literal_wide $'63\nab\nw60'
expect_run map_loop_birth $'91\none\ntwo\n2\n2\n2'

expect_named_refusal list_double '1' 'type=List<Double>'
expect_named_refusal list_inout_double '1' 'parameter=0 type=List<Double> carriage=value-result'
expect_named_refusal set_double '1' 'type=Set<Double>'
expect_named_refusal set_inout_double '2' 'parameter=0 type=Set<Double> carriage=value-result'
expect_named_refusal queue_double '1' 'type=Queue<Double>'
expect_named_refusal queue_inout_double '2' 'parameter=0 type=Queue<Double> carriage=value-result'
expect_named_refusal literal_wide_fresh '62' 'stage=collection-literal-element'

echo "[$LABEL] 6 List, 4 Set, 4 Queue, 5 literal, 5 release and 1 HashMap loop birth programs equal on their legs and under ASan with leak detection; 7 neighbours refused by name: PASS"
