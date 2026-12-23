#!/usr/bin/env bash
# A record handed to a routine that frees some or all of its Arrays
# (direct_mir_storage_release_judgement_owner.pgy). The caller may do so
# whether it built the record or received it, as long as nothing on a later
# path names what was freed: not the record, a copy of it, an Array taken
# out of it, a result that aliases it, or an Array element. An inout record
# may lose a field only after the callee put an empty Array there, and the
# caller may go on using it.
# Each admitted program prints its stdout on the general C and LLVM routes
# under ASan. Those whose every Array is freed or empty also run under LSan.
# A record given to a releasing routine leaves its caller's scope-exit
# cleanup whole, so the Arrays that routine does not free leak, as does the
# record on a path that never reaches the call; the last three programs show
# that and run without LSan.
# Every unsafe program is refused at readiness 28 on both routes, and the
# refusal leaves the artifact that was there.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
pgy_prepend_windows_runtime_paths

LABEL="direct-mir-aggregate-storage-retirement"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
WORK_REL=".tmp/self_hosted/direct_mir_aggregate_storage_retirement"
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

INTS=SemanticAstIndexedStringBorrowSourceStorageRetire
BOOLS=SemanticAstIndexedStringBorrowInvalidationStorageRetire
PRELUDE="import \"../../../tests/self_hosted/semantic/fixture/retired_owner/src/self_hosted/semantic/ast_collection/ast_collection_indexed_string_borrow_storage_lifetime_owner.pgy\";

struct Arena { kinds: Array<Int>; marks: Array<Bool>; names: Array<String>; }
struct Artifact { text: String; arena: Arena; count: Int; }
struct State { ok: Bool; ids: Array<Int>; marks: Array<Bool>; more: Array<Int>; }

func Make(seed: Int) -> Artifact {
    return Artifact(\"made\", Arena([seed, 2], [true], []), 2);
}

func Named(seed: Int) -> Artifact {
    return Artifact(\"named\", Arena([seed, 2], [true], [\"one\", \"two\"]), 2);
}

func Retire(own artifact: Artifact) -> Void {
    let kinds: Array<Int> = artifact.arena.kinds;
    let marks: Array<Bool> = artifact.arena.marks;
    $INTS(kinds);
    $BOOLS(marks);
}

func NewState() -> State {
    return State(true, [1, 2], [true], [5, 6]);
}

func StateRetire(inout state: State) -> Void {
    let ids: Array<Int> = state.ids;
    let marks: Array<Bool> = state.marks;
    let more: Array<Int> = state.more;
    state.ids = [];
    state.marks = [];
    state.more = [];
    $INTS(ids);
    $BOOLS(marks);
    $INTS(more);
    state.ok = false;
}
"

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

# refused NAME: neither route publishes the program.
refused() {
    local name="$1" backend output
    produce "$name"
    for backend in c llvm; do
        output="$WORK_REL/$name.$backend.artifact"
        printf 'preserved:%s:%s\n' "$name" "$backend" >"$ROOT_DIR/$output"
        if (cd "$ROOT_DIR" && "$DRIVER" "--mir-json-backend=$backend" "$WORK_REL/$name.mir.json" -o "$output") \
            >"$WORK_DIR/$name.$backend.log" 2>&1; then
            fail "$backend admitted $name"
        fi
        [[ "$(tr -d '\r\n' <"$ROOT_DIR/$output")" == "preserved:$name:$backend" ]] ||
            fail "$backend replaced the artifact of refused $name"
        grep -Fq "program_readiness=28" "$WORK_DIR/$name.$backend.log" ||
            { tail -3 "$WORK_DIR/$name.$backend.log" >&2; fail "$backend refused $name for another reason"; }
    done
}

runs freed_by_callee 1 $'1\n23' <<PGY
func Main() -> Int {
    let artifact: Artifact = Make(1);
    Log(artifact.arena.kinds[0]);
    Retire(artifact);
    Log(23);
    return 0;
}
PGY

runs built_and_freed_each_pass 1 $'0\n1\n2' <<PGY
func Main() -> Int {
    var i: Int = 0;
    while i < 3 {
        let artifact: Artifact = Make(i);
        Log(artifact.arena.kinds[0]);
        Retire(artifact);
        i = i + 1;
    }
    return 0;
}
PGY

runs forwarded 1 '1' <<PGY
func Pass(own artifact: Artifact) -> Int {
    let first: Int = artifact.arena.kinds[0];
    Retire(artifact);
    return first;
}

func Main() -> Int {
    let artifact: Artifact = Make(1);
    Log(Pass(artifact));
    return 0;
}
PGY

runs freed_by_return_expression 1 '1' <<PGY
func First(own artifact: Artifact) -> Int {
    let first: Int = artifact.arena.kinds[0];
    Retire(artifact);
    return first;
}

func Pass(own artifact: Artifact) -> Int {
    return First(artifact);
}

func Main() -> Int {
    let artifact: Artifact = Make(1);
    Log(Pass(artifact));
    return 0;
}
PGY

runs array_copied_out_first 1 '2' <<PGY
func Main() -> Int {
    let artifact: Artifact = Make(1);
    let kept: Array<Int> = Clone(artifact.arena.kinds);
    Retire(artifact);
    Log(kept[1]);
    return 0;
}
PGY

runs empty_array_shared 1 '0' <<PGY
func Main() -> Int {
    let none: Array<Int> = [];
    let artifact: Artifact = Artifact("e", Arena(none, [], []), ArrayLength(none));
    Retire(artifact);
    Log(ArrayLength(none));
    return 0;
}
PGY

runs inout_field_moved_out 1 $'2\nfalse\n0' <<PGY
func Main() -> Int {
    var state: State = NewState();
    Log(state.ids[1]);
    StateRetire(state);
    Log(state.ok);
    Log(ArrayLength(state.ids));
    return 0;
}
PGY

runs inout_field_moved_out_twice 1 'false' <<PGY
func Main() -> Int {
    var state: State = NewState();
    StateRetire(state);
    StateRetire(state);
    Log(state.ok);
    return 0;
}
PGY

runs other_field_read_after 0 $'2\n2' <<PGY
func Main() -> Int {
    let artifact: Artifact = Named(1);
    Retire(artifact);
    Log(ArrayLength(artifact.arena.names));
    Log(artifact.count);
    return 0;
}
PGY

runs rebound_after 0 '9' <<PGY
func Main() -> Int {
    var artifact: Artifact = Make(1);
    Retire(artifact);
    artifact = Make(9);
    Log(artifact.arena.kinds[0]);
    return 0;
}
PGY

runs freed_on_one_path 0 $'1\n4' <<PGY
func Pick(flag: Bool) -> Int {
    let artifact: Artifact = Make(4);
    if flag {
        Retire(artifact);
        return 1;
    }
    return artifact.arena.kinds[0];
}

func Main() -> Int {
    Log(Pick(true));
    Log(Pick(false));
    return 0;
}
PGY

# The freed field is read again.
refused field_read_after <<PGY
func Main() -> Int {
    let artifact: Artifact = Make(1);
    Retire(artifact);
    Log(artifact.arena.kinds[0]);
    return 0;
}
PGY

# An Array taken out of the record is read after the release.
refused array_taken_out_first <<PGY
func Main() -> Int {
    let artifact: Artifact = Make(1);
    let kept: Array<Int> = artifact.arena.kinds;
    Retire(artifact);
    Log(kept[0]);
    return 0;
}
PGY

# A copy of the record is read after the release.
refused record_copy_read_after <<PGY
func Main() -> Int {
    let artifact: Artifact = Make(1);
    let copy: Artifact = artifact;
    Retire(artifact);
    Log(copy.arena.kinds[0]);
    return 0;
}
PGY

# A call result aliases the freed field.
refused result_alias_read_after <<PGY
func Head(artifact: Artifact) -> Array<Int> {
    return artifact.arena.kinds;
}

func Main() -> Int {
    let artifact: Artifact = Make(1);
    let kinds: Array<Int> = Head(artifact);
    Retire(artifact);
    Log(kinds[0]);
    return 0;
}
PGY

# Two releases on one path.
refused freed_twice <<PGY
func Main() -> Int {
    let artifact: Artifact = Make(1);
    Retire(artifact);
    Retire(artifact);
    return 0;
}
PGY

# One release that a loop repeats.
refused freed_each_pass <<PGY
func Main() -> Int {
    let artifact: Artifact = Make(1);
    var i: Int = 0;
    while i < 2 {
        Retire(artifact);
        i = i + 1;
    }
    return 0;
}
PGY

# The routine between caller and release hides nothing.
refused read_after_forwarding <<PGY
func Pass(own artifact: Artifact) -> Int {
    Retire(artifact);
    return 2;
}

func Main() -> Int {
    let artifact: Artifact = Make(1);
    Log(Pass(artifact));
    Log(artifact.arena.kinds[0]);
    return 0;
}
PGY

# A recursive routine may not free what it was given.
refused freed_below_recursion <<PGY
func Down(own artifact: Artifact, n: Int) -> Int {
    if n > 0 {
        return Down(artifact, n - 1);
    }
    Retire(artifact);
    return 1;
}

func Main() -> Int {
    let artifact: Artifact = Make(1);
    Log(Down(artifact, 2));
    return 0;
}
PGY

# The record still belongs to the Array it was read from.
refused taken_from_array <<PGY
func Main() -> Int {
    var rows: Array<Artifact> = [];
    ArrayPush(rows, Make(3));
    let artifact: Artifact = rows[0];
    Retire(artifact);
    Log(4);
    return 0;
}
PGY

# The callee frees one argument and then reads another that shares it.
refused other_argument_shares <<PGY
func Both(own artifact: Artifact, ref rows: Array<Int>) -> Int {
    Retire(artifact);
    return rows[0];
}

func Main() -> Int {
    let artifact: Artifact = Make(1);
    let kinds: Array<Int> = artifact.arena.kinds;
    Log(Both(artifact, kinds));
    return 0;
}
PGY

# An Array read out of the inout record outlives the move.
refused inout_field_kept <<PGY
func Main() -> Int {
    var state: State = NewState();
    let kept: Array<Int> = state.ids;
    StateRetire(state);
    Log(kept[1]);
    return 0;
}
PGY

# Two fields of the inout record hold one Array.
refused inout_fields_share <<PGY
func Main() -> Int {
    var state: State = NewState();
    state.more = state.ids;
    StateRetire(state);
    Log(state.ok);
    return 0;
}
PGY

# The inout record keeps the field its callee freed.
refused inout_field_not_replaced <<PGY
func BadRetire(inout state: State) -> Void {
    let ids: Array<Int> = state.ids;
    $INTS(ids);
    state.ok = false;
}

func Main() -> Int {
    var state: State = NewState();
    BadRetire(state);
    Log(state.ids[0]);
    return 0;
}
PGY

echo "[$LABEL] 11 programs run under ASan on C and LLVM, 8 of them without a leak; 13 unsafe programs are refused at readiness 28: PASS"
