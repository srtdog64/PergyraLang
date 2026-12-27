#!/usr/bin/env bash
# The general direct-MIR route releases a record that a callee builds around
# the by-value record formal it received. MIR proves the move: the formal
# occurs once in its routine, inside the record its one value return builds
# (or as the argument of a callee that moves it the same way). A caller whose
# argument for that formal is a fresh value owns the whole result.
# Each positive runs on native C/LLVM, the default C/LLVM routes and the
# general emitter's C backend with the same stdout, and the general emitter's
# C and LLVM and the default LLVM route run under ASan with no memory error
# and no leak.
# Each falsifier keeps the argument reachable from somewhere else: the callee
# also stores it in a holder, returns it in two fields or returns a part of
# it the caller still reads, or the caller reads its own local after the
# call. Its caller must not release the result, so each one runs under ASan
# with no memory error and lists the leak it keeps.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
source "$ROOT_DIR/tests/self_hosted/parity/linked_runtime_compile_profile_owner.sh"
pgy_selfhost_select_linked_runtime_compile_profile
pgy_prepend_windows_runtime_paths

LABEL="direct-mir-general-route-moved-record-formal-release"
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
WORK_REL=".tmp/self_hosted/direct_mir_general_route_moved_record_formal_release"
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

runtime_object="$WORK_DIR/pgy-runtime-lib.o"
"$CLANG" "${PGY_SELFHOST_RUNTIME_C_COMPILE_FLAGS[@]}" -I"$ROOT_DIR/src" -I"$ROOT_DIR/src/runtime" \
    -c "$ROOT_DIR/src/runtime/pgy_runtime_lib.c" -o "$runtime_object" >"$WORK_DIR/runtime.log" 2>&1 ||
    { cat "$WORK_DIR/runtime.log" >&2; fail "LLVM runtime object did not compile"; }

# The leaf and pair records every program below shares.
leaf_records() {
    cat <<'PGY'
struct Leaf {
    rows: Array<Int>;
}

struct Pair {
    left: Leaf;
    right: Leaf;
}

func MakeLeaf(seed: Int) -> Leaf {
    var rows: Array<Int> = [seed];
    ArrayPush(rows, seed + 1);
    return Leaf(rows);
}

PGY
}

# A fresh record passed to a callee that wraps it is released with the result.
{ leaf_records; cat <<'PGY'
func Wrap(leaf: Leaf, seed: Int) -> Pair {
    return Pair(leaf, MakeLeaf(seed));
}

func Main() -> Int {
    let pair: Pair = Wrap(MakeLeaf(1), 50);
    Log(pair.left.rows[1] + pair.right.rows[0]);
    return 0;
}
PGY
} >"$WORK_DIR/int_wrap.pgy"

# The same with owned Strings in the leaf; the Strings leave with the result.
cat >"$WORK_DIR/string_wrap.pgy" <<'PGY'
struct Leaf {
    rows: Array<Int>;
    names: Array<String>;
}

struct Pair {
    left: Leaf;
    right: Leaf;
}

func MakeLeaf(seed: Int, size: Int) -> Leaf {
    var rows: Array<Int> = [];
    var names: Array<String> = [];
    var i: Int = 0;
    while i < size {
        ArrayPush(rows, seed + i);
        ArrayPushOwnedString(names, Concat("n", ToString(seed + i)));
        i = i + 1;
    }
    return Leaf(rows, names);
}

func Wrap(leaf: Leaf, seed: Int) -> Pair {
    return Pair(leaf, MakeLeaf(seed, 2));
}

func Main() -> Int {
    let pair: Pair = Wrap(MakeLeaf(1, 3), 50);
    Log(pair.left.rows[2] + pair.right.rows[1]);
    Log(pair.left.names[2]);
    return 0;
}
PGY

# Three wrapping callees nest on every pass of a loop.
cat >"$WORK_DIR/layered_wraps.pgy" <<'PGY'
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

struct Root {
    first: Branch;
    second: Branch;
    flag: Bool;
}

func MakeLeaf(seed: Int, size: Int) -> Leaf {
    var rows: Array<Int> = [];
    var names: Array<String> = [];
    var i: Int = 0;
    while i < size {
        ArrayPush(rows, seed + i);
        ArrayPushOwnedString(names, Concat("n", ToString(seed + i)));
        i = i + 1;
    }
    return Leaf(rows, names);
}

func MakeBranch(seed: Int, size: Int) -> Branch {
    var extra: Array<Int> = [seed];
    ArrayPush(extra, seed * 2);
    return Branch(Pair(MakeLeaf(seed, size), MakeLeaf(seed + 100, size)), extra);
}

func Wrap1(leaf: Leaf, seed: Int) -> Pair {
    return Pair(leaf, MakeLeaf(seed, 2));
}

func Wrap2(pair: Pair, seed: Int) -> Branch {
    return Branch(pair, [seed, seed + 1]);
}

func Wrap3(branch: Branch, seed: Int) -> Root {
    return Root(branch, MakeBranch(seed, 2), false);
}

func Main() -> Int {
    var sum: Int = 0;
    var i: Int = 0;
    while i < 40 {
        let root: Root = Wrap3(Wrap2(Wrap1(MakeLeaf(i, 3), i + 50), i), i + 9);
        sum = sum + root.first.pair.left.rows[2] + root.first.extra[1] + root.second.pair.right.rows[0];
        i = i + 1;
    }
    Log(sum);
    return 0;
}
PGY

# A callee hands its own moved formal to another moving callee after a
# statement, and a third routine returns that result: the caller owns it all.
{ leaf_records; cat <<'PGY'
struct Branch {
    pair: Pair;
    extra: Array<Int>;
}

func Wrap(leaf: Leaf, seed: Int) -> Pair {
    return Pair(leaf, MakeLeaf(seed));
}

func Grow(leaf: Leaf, seed: Int) -> Branch {
    let next: Int = seed + 1;
    return Branch(Wrap(leaf, next), [seed, next + 1]);
}

func Build(seed: Int) -> Branch {
    return Grow(MakeLeaf(seed), seed * 10);
}

func Main() -> Int {
    var total: Int = 0;
    var round: Int = 0;
    while round < 40 {
        let branch: Branch = Build(round);
        total = total + branch.pair.left.rows[1] + branch.pair.right.rows[0] + branch.extra[1];
        round = round + 1;
    }
    Log(total);
    let once: Branch = Grow(MakeLeaf(7), 3);
    Log(once.pair.left.rows[0] + once.extra[0]);
    return 0;
}
PGY
} >"$WORK_DIR/forwarded_chain.pgy"

# Falsifier: the callee also stores the record in a holder the caller keeps.
{ leaf_records; cat <<'PGY'
struct Holder {
    kept: Leaf;
}

func Wrap(leaf: Leaf, inout holder: Holder, seed: Int) -> Pair {
    holder.kept = leaf;
    return Pair(leaf, MakeLeaf(seed));
}

func Main() -> Int {
    var holder: Holder = Holder(MakeLeaf(7));
    let pair: Pair = Wrap(MakeLeaf(1), holder, 50);
    Log(pair.left.rows[1] + pair.right.rows[0] + holder.kept.rows[0]);
    return 0;
}
PGY
} >"$WORK_DIR/kept_in_holder.pgy"

# Falsifier: the callee returns the record in both fields.
{ leaf_records; cat <<'PGY'
func Twice(leaf: Leaf) -> Pair {
    return Pair(leaf, leaf);
}

func Main() -> Int {
    let pair: Pair = Twice(MakeLeaf(1));
    Log(pair.left.rows[1] + pair.right.rows[0]);
    return 0;
}
PGY
} >"$WORK_DIR/returned_twice.pgy"

# Falsifier: the callee returns a part of the record and the caller reads the record.
{ leaf_records; cat <<'PGY'
func Rewrap(pair: Pair, seed: Int) -> Pair {
    return Pair(pair.left, MakeLeaf(seed));
}

func Main() -> Int {
    let pair: Pair = Pair(MakeLeaf(1), MakeLeaf(11));
    let other: Pair = Rewrap(pair, 50);
    Log(other.left.rows[1] + other.right.rows[0] + pair.left.rows[0] + pair.right.rows[1]);
    return 0;
}
PGY
} >"$WORK_DIR/part_still_read.pgy"

# Falsifier: the caller reads its own local after moving it into the callee.
{ leaf_records; cat <<'PGY'
func Wrap(leaf: Leaf, seed: Int) -> Pair {
    return Pair(leaf, MakeLeaf(seed));
}

func Main() -> Int {
    let leaf: Leaf = MakeLeaf(1);
    let pair: Pair = Wrap(leaf, 50);
    Log(pair.left.rows[1] + pair.right.rows[0] + leaf.rows[0]);
    return 0;
}
PGY
} >"$WORK_DIR/local_read_after.pgy"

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

# sanitized_llvm NAME RUN LL: builds WORK_DIR/NAME-RUN.exe from LL with ASan
# on every defined function.
sanitized_llvm() {
    local name="$1" run="$2" ll="$3"
    sed -E 's/^(define [^{]*\))([^{]*)\{[[:space:]]*$/\1\2 sanitize_address {/' "$ll" >"$WORK_DIR/$name-$run.ll"
    "$CLANG" -g -O0 -fsanitize=address -x ir "$WORK_DIR/$name-$run.ll" -x none "$runtime_object" -pthread -lm \
        -o "$WORK_DIR/$name-$run.exe" >"$WORK_DIR/$name-$run.compile.log" 2>&1 ||
        { cat "$WORK_DIR/$name-$run.compile.log" >&2; fail "$name: $run did not compile with ASan"; }
}

# The leak each falsifier keeps because its caller does not release the
# result. Every other program leaks nothing.
known_leak() {
    case "$1" in
        kept_in_holder:*) printf '%s' '24 byte(s) leaked in 3 allocation(s).' ;;
        returned_twice:*) printf '%s' '16 byte(s) leaked in 2 allocation(s).' ;;
        part_still_read:*) printf '%s' '24 byte(s) leaked in 3 allocation(s).' ;;
        local_read_after:*) printf '%s' '16 byte(s) leaked in 2 allocation(s).' ;;
    esac
}

# expect_run NAME STDOUT: every leg prints STDOUT and exits 0, and the general
# emitter's C and LLVM and the default LLVM route print it under ASan with
# leak detection and leak exactly what known_leak lists.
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
    sanitized_llvm "$name" llvm-asan "$WORK_DIR/$name-direct.ll"
    (cd "$ROOT_DIR" && PGY_SELF_DRIVER_BIN="$DRIVER" "$PGY" "$WORK_REL/$name.pgy" --backend=llvm --emit-llvm \
        -o "$WORK_REL/$name-default.ll") >"$WORK_DIR/$name-default.project.log" 2>&1 ||
        { cat "$WORK_DIR/$name-default.project.log" >&2; fail "$name: default LLVM emission refused"; }
    sanitized_llvm "$name" default-llvm-asan "$WORK_DIR/$name-default.ll"
    for run in asan llvm-asan default-llvm-asan; do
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

expect_run int_wrap '52'
expect_run string_wrap $'54\nn3'
expect_run layered_wraps '6820'
expect_run forwarded_chain $'16540\n10'
expect_run kept_in_holder '53'
expect_run returned_twice '3'
expect_run part_still_read '65'
expect_run local_read_after '53'

echo "[$LABEL] PASS: 4 programs release a moved record formal with no leak; 4 falsifiers keep their result alive"
