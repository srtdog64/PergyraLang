#!/usr/bin/env bash
# The general direct-MIR route releases two values it used to leak: an
# Array<Int> made by Clone, and a record lent to a by-value formal that only
# reads it. MIR proves the read: each field read yields a value without
# storage, or an Array or record whose own uses only observe it or lend it to
# another such formal.
# Each positive runs on native C/LLVM, the default C/LLVM routes and the
# general emitter's C backend with the same stdout, and the general emitter's
# C and LLVM run under ASan with no memory error and no leak.
# Each falsifier hands the record to a callee that grows its array through a
# local, binds a field to a local, or stores the record in its result. The
# caller must keep that record alive, so the release stays withheld: each one
# runs under ASan with no memory error and lists the leak it keeps.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
source "$ROOT_DIR/tests/self_hosted/parity/linked_runtime_compile_profile_owner.sh"
pgy_selfhost_select_linked_runtime_compile_profile
pgy_prepend_windows_runtime_paths

LABEL="direct-mir-general-route-observed-record-release"
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
WORK_REL=".tmp/self_hosted/direct_mir_general_route_observed_record_release"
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
runtime_object="$WORK_DIR/pgy-runtime-lib.o"
"$CLANG" "${PGY_SELFHOST_RUNTIME_C_COMPILE_FLAGS[@]}" -I"$ROOT_DIR/src" -I"$ROOT_DIR/src/runtime" \
    -c "$ROOT_DIR/src/runtime/pgy_runtime_lib.c" -o "$runtime_object" >"$WORK_DIR/runtime.log" 2>&1 ||
    { cat "$WORK_DIR/runtime.log" >&2; fail "LLVM runtime object did not compile"; }

# A nested record lent to a reader is released by its owner.
cat >"$WORK_DIR/record_read_call.pgy" <<'PGY'
struct Inner {
    rows: Array<Int>;
    names: Array<String>;
}

struct Outer {
    ok: Bool;
    inner: Inner;
}

func FirstRow(outer: Outer) -> Int {
    return outer.inner.rows[0];
}

func Main() -> Int {
    let outer: Outer = Outer(true, Inner([1], ["a"]));
    Log(FirstRow(outer));
    return 0;
}
PGY

# A Clone of a nested field grows on its own and is released; the record is
# lent on to a second reader and the caller reads it after the call.
cat >"$WORK_DIR/clone_forwarded_record.pgy" <<'PGY'
struct Inner {
    rows: Array<Int>;
}

struct Outer {
    ok: Bool;
    inner: Inner;
}

func FirstRow(outer: Outer) -> Int {
    return outer.inner.rows[0];
}

func Grow(outer: Outer) -> Int {
    var rows: Array<Int> = Clone(outer.inner.rows);
    ArrayPush(rows, 2);
    ArrayPush(rows, 3);
    return FirstRow(outer) + rows[2];
}

func Main() -> Int {
    let outer: Outer = Outer(true, Inner([1]));
    Log(Grow(outer));
    Log(outer.inner.rows[0]);
    return 0;
}
PGY

# A Clone made on every pass is released on the loop edge and the early return.
cat >"$WORK_DIR/clone_loop_exit.pgy" <<'PGY'
func Scan(ref source: Array<Int>, limit: Int) -> Int {
    var total: Int = 0;
    var index: Int = 0;
    while index < limit {
        var rows: Array<Int> = Clone(source);
        ArrayPush(rows, index);
        if index == 5 { return total + rows[2]; }
        total = total + rows[2];
        index = index + 1;
    }
    return total;
}

func Main() -> Int {
    let base: Array<Int> = [1, 2];
    let other: Array<Int> = [3, 4];
    Log(Scan(base, 200));
    Log(Scan(other, 3));
    Log(base[1]);
    return 0;
}
PGY

# Two Clones of one source grow apart; the source is read after both.
cat >"$WORK_DIR/clone_pair.pgy" <<'PGY'
func Sum(ref rows: Array<Int>) -> Int {
    var total: Int = 0;
    var index: Int = 0;
    while index < ArrayLength(rows) {
        total = total + rows[index];
        index = index + 1;
    }
    return total;
}

func Main() -> Int {
    let base: Array<Int> = [1, 2, 3];
    var left: Array<Int> = Clone(base);
    var right: Array<Int> = Clone(base);
    ArrayPush(left, 10);
    ArrayPush(right, 20);
    ArrayPush(right, 30);
    Log(Sum(left));
    Log(Sum(right));
    Log(Sum(base));
    return 0;
}
PGY

# A grown Clone is the routine's result. The general route refused this
# program before; its caller now owns and releases the Clone.
cat >"$WORK_DIR/clone_returned.pgy" <<'PGY'
func Extend(ref source: Array<Int>, extra: Int) -> Array<Int> {
    var rows: Array<Int> = Clone(source);
    ArrayPush(rows, extra);
    return rows;
}

func Main() -> Int {
    let base: Array<Int> = [4, 5];
    let longer: Array<Int> = Extend(base, 6);
    Log(ArrayLength(longer));
    Log(longer[2]);
    Log(ArrayLength(base));
    return 0;
}
PGY

# A grown Clone leaves its routine inside the returned record, whose owner
# releases it once.
cat >"$WORK_DIR/clone_record_result.pgy" <<'PGY'
struct Box {
    rows: Array<Int>;
}

func Make(ref source: Array<Int>) -> Box {
    var rows: Array<Int> = Clone(source);
    ArrayPush(rows, 3);
    return Box(rows);
}

func Main() -> Int {
    let base: Array<Int> = [1];
    let box: Box = Make(base);
    Log(box.rows[1]);
    Log(ArrayLength(base));
    return 0;
}
PGY

# Three record levels: every layer Clones what it received, grows it and
# wraps it in a new record returned outward; the originals stay intact.
cat >"$WORK_DIR/layered_clone_chain.pgy" <<'PGY'
struct Leaf {
    rows: Array<Int>;
    names: Array<String>;
}

struct Pair {
    left: Leaf;
    right: Leaf;
}

struct Branch {
    pair: Pair;
    extra: Array<Int>;
}

func CloneLeaf(ref leaf: Leaf, add: Int) -> Leaf {
    var rows: Array<Int> = Clone(leaf.rows);
    ArrayPush(rows, add);
    return Leaf(rows, ["c"]);
}

func ClonePair(ref pair: Pair, add: Int) -> Pair {
    return Pair(CloneLeaf(pair.left, add), CloneLeaf(pair.right, add + 1));
}

func CloneBranch(ref branch: Branch, add: Int) -> Branch {
    var extra: Array<Int> = Clone(branch.extra);
    ArrayPush(extra, add);
    return Branch(ClonePair(branch.pair, add), extra);
}

func Main() -> Int {
    let base: Branch = Branch(Pair(Leaf([1, 2], ["a"]), Leaf([3], ["b"])), [9]);
    var total: Int = 0;
    var round: Int = 0;
    while round < 5 {
        let copy: Branch = CloneBranch(base, round);
        total = total + copy.pair.right.rows[1] + copy.extra[1] + ArrayLength(copy.pair.left.rows);
        round = round + 1;
    }
    Log(total);
    Log(ArrayLength(base.pair.left.rows));
    Log(ArrayLength(base.extra));
    return 0;
}
PGY

# Falsifier: the callee grows the record's array through a local.
cat >"$WORK_DIR/record_grown_by_callee.pgy" <<'PGY'
struct Inner {
    rows: Array<Int>;
    names: Array<String>;
}

struct Outer {
    ok: Bool;
    inner: Inner;
}

func Grow(outer: Outer) -> Int {
    var rows: Array<Int> = outer.inner.rows;
    ArrayPush(rows, 2);
    ArrayPush(rows, 3);
    return ArrayLength(rows);
}

func Main() -> Int {
    let outer: Outer = Outer(true, Inner([1], ["a"]));
    Log(Grow(outer));
    return 0;
}
PGY

# Falsifier: the callee binds the record's field to a local.
cat >"$WORK_DIR/record_field_bound_by_callee.pgy" <<'PGY'
struct Inner {
    rows: Array<Int>;
}

func Last(inner: Inner) -> Int {
    let rows: Array<Int> = inner.rows;
    return rows[ArrayLength(rows) - 1];
}

func Main() -> Int {
    let inner: Inner = Inner([4, 5, 6]);
    Log(Last(inner));
    Log(inner.rows[0]);
    return 0;
}
PGY

# Falsifier: the callee stores the record in its result.
cat >"$WORK_DIR/record_stored_by_callee.pgy" <<'PGY'
struct Inner {
    rows: Array<Int>;
}

struct Box {
    inner: Inner;
}

func Wrap(inner: Inner) -> Box {
    return Box(inner);
}

func Main() -> Int {
    let inner: Inner = Inner([4, 5]);
    let box: Box = Wrap(inner);
    Log(box.inner.rows[1]);
    return 0;
}
PGY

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

# The leak each falsifier keeps because its caller does not release the
# record. Every other program leaks nothing.
known_leak() {
    case "$1" in
        record_grown_by_callee:asan | record_grown_by_callee:llvm-asan) printf '%s' '48 byte(s) leaked in 2 allocation(s).' ;;
        record_field_bound_by_callee:asan | record_field_bound_by_callee:llvm-asan) printf '%s' '12 byte(s) leaked in 1 allocation(s).' ;;
        record_stored_by_callee:asan | record_stored_by_callee:llvm-asan) printf '%s' '8 byte(s) leaked in 1 allocation(s).' ;;
    esac
}

# expect_run NAME STDOUT: every leg prints STDOUT and exits 0, and the
# general emitter's C and LLVM print it under ASan with leak detection and
# leak exactly what known_leak lists.
expect_run() {
    local name="$1" expected_out="$2" leg status run leak listed
    printf '%s\n' "$expected_out" >"$WORK_DIR/$name.expected"
    for leg in "${LEGS[@]}"; do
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
    for run in asan llvm-asan; do
        status=0
        ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 LSAN_OPTIONS=use_stacks=0:use_registers=0:exitcode=0 \
            "$WORK_DIR/$name-$run.exe" </dev/null \
            2>"$WORK_DIR/$name-$run.err" | tr -d '\r' >"$WORK_DIR/$name-$run.out" || status=$?
        [[ "$status" == 0 ]] && ! grep -q 'ERROR: AddressSanitizer' "$WORK_DIR/$name-$run.err" ||
            { cat "$WORK_DIR/$name-$run.err" >&2; fail "$name failed under $run"; }
        cmp -s "$WORK_DIR/$name.expected" "$WORK_DIR/$name-$run.out" || fail "$name printed other output under $run"
        leak="$(grep -E '^SUMMARY: AddressSanitizer: [0-9]+ byte' "$WORK_DIR/$name-$run.err" |
            sed -E 's/^SUMMARY: AddressSanitizer: //' || true)"
        listed="$(known_leak "$name:$run")"
        [[ "$leak" == "$listed" ]] || { cat "$WORK_DIR/$name-$run.err" >&2
            fail "$name: $run leak '$leak' differs from the listed '$listed'"; }
    done
}

expect_run record_read_call '1'
expect_run clone_forwarded_record $'4\n1'
expect_run clone_loop_exit $'15\n3\n2'
expect_run clone_pair $'16\n56\n6'
expect_run clone_returned $'3\n6\n2'
expect_run clone_record_result $'3\n1'
expect_run layered_clone_chain $'40\n2\n1'
expect_run record_grown_by_callee '3'
expect_run record_field_bound_by_callee $'6\n4'
expect_run record_stored_by_callee '5'

echo "[$LABEL] PASS: 7 programs release on the general route with no leak; 3 falsifiers keep their record alive"
