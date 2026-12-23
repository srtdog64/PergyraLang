#!/usr/bin/env bash
# A String result read in place from a plain record local that is kept
# (direct_mir_scalar_program_kept_record_local_owner.pgy). The result stays
# in the record's storage, so the caller copies it and the routine never
# releases the record (owned_kept_record_storage_owner.pgy dies if a route
# would). The record may go to a call whose formal has its type: a String
# formal, or a record formal whose callee keeps, hands off, releases and
# changes none of the storage passed
# (direct_mir_array_storage_call_preservation_owner.pgy without text loans).
# The callee may store, wrap or render the text it is lent, because the kept
# record is never freed and no holder of a loan frees it. Each positive
# prints its stdout on the general C and LLVM routes under ASan. The kept
# record is not released, so LSan reports it; leaks are allowed here until
# the routine copies the result and releases the record. A routine that
# returns the field itself hands it over instead
# (direct_mir_moved_record_field_owner.sh). Four neighbours
# fall outside the rule and are refused at readiness 26 on both routes: a
# callee grows the record's Array and returns it, the text is stored in
# another record, the record comes from a call that forwards a local
# record, and a callee replaces an element of an Array it shares with the
# record, which frees the text the result reads.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
pgy_prepend_windows_runtime_paths

LABEL="direct-mir-string-result-kept-record"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
WORK_REL=".tmp/self_hosted/direct_mir_string_result_kept_record"
WORK_DIR="$ROOT_DIR/$WORK_REL"
CC="${PGY_SELFHOST_CC:-gcc}"; CLANG="${PGY_SELFHOST_CLANG:-clang}"

fail() { echo "[$LABEL] $*" >&2; exit 1; }
pgy_require_runnable_binary_here "$LABEL" "$DRIVER" || exit 1

rm -rf "$WORK_DIR"
mkdir -p "$WORK_DIR"

shape_fact='struct ShapeFact {
    ok: Bool;
    canonical: String;
    names: Array<String>;
}

func ShapeFrom(text: String) -> ShapeFact {
    var names: Array<String> = [];
    ArrayPush(names, Concat(text, "!"));
    ArrayPush(names, Concat(text, "?"));
    return ShapeFact(true, Concat("<", text), names);
}'

# The shape of the HashMap call signature in the compiler: the record goes
# to a read-only callee, and the result is a field, an element or a Concat
# of an element, selected by the method name.
cat >"$WORK_DIR/readonly_call_selection.pgy" <<PGY
$shape_fact

struct SignatureFact {
    applies: Bool;
    ok: Bool;
    message: String;
    parameters: Array<String>;
    result: String;
}

func ShapeError(name: String, shape: ShapeFact) -> String {
    if shape.ok { return ""; }
    return Concat(name, shape.canonical);
}

func SignatureFrom(name: String, text: String) -> SignatureFact {
    let empty: Array<String> = [];
    let shape: ShapeFact = ShapeFrom(text);
    let problem: String = ShapeError(name, shape);
    if problem != "" { return SignatureFact(true, false, problem, empty, ""); }
    var parameters: Array<String> = [];
    var expected: String = shape.canonical;
    if name == "get" { expected = shape.names[0]; }
    ArrayPush(parameters, expected);
    var result: String = name;
    if result == "get" { result = shape.names[1]; }
    if result == "keys" { result = Concat("Array<", Concat(shape.names[0], ">")); }
    return SignatureFact(true, true, "", parameters, result);
}

func ResultType(name: String, text: String) -> Option<String> {
    let signature: SignatureFact = SignatureFrom(name, text);
    if !signature.ok { return None; }
    return Some(signature.result);
}

func TypeName(name: String, text: String) -> String {
    let r: Option<String> = ResultType(name, text);
    if !IsSome(r) { return "Unknown"; }
    return UnwrapOption(r);
}

func Main() -> Int {
    var out: Array<String> = [];
    ArrayPush(out, TypeName("get", "x"));
    ArrayPush(out, TypeName("keys", "y"));
    ArrayPush(out, TypeName("len", "z"));
    Print(out[0]);
    Print(out[1]);
    Print(out[2]);
    return 0;
}
PGY

# A callee renders the lent text into its own String through interpolation,
# as the compiler's diagnostic facts do.
cat >"$WORK_DIR/text_rendered_by_callee.pgy" <<PGY
$shape_fact

func Fact1(key: String, value: String) -> String {
    return "- \${key}: \${value}";
}

func Fact2(k1: String, v1: String, k2: String, v2: String) -> String {
    return "\${Fact1(k1, v1)}|\${Fact1(k2, v2)}";
}

func ShapeError(name: String, shape: ShapeFact) -> String {
    if !shape.ok || ArrayLength(shape.names) != 2 {
        return Fact2("func", name, "actual", shape.canonical);
    }
    if shape.canonical == "<b" {
        return Fact2("func", name, "rejected", shape.canonical);
    }
    return "";
}

func Describe(name: String, text: String) -> String {
    let shape: ShapeFact = ShapeFrom(text);
    let error: String = ShapeError(name, shape);
    if error != "" { return error; }
    return shape.names[0];
}

func Main() -> Int {
    var out: Array<String> = [];
    ArrayPush(out, Describe("f", "a"));
    ArrayPush(out, Describe("g", "b"));
    Print(out[0]);
    Print(out[1]);
    return 0;
}
PGY

# A String formal callee stores the lent text in a record it returns.
cat >"$WORK_DIR/text_wrapped_by_callee.pgy" <<PGY
$shape_fact

struct Pair {
    left: String;
    right: String;
}

func Wrap(text: String) -> Pair {
    return Pair(text, "x");
}

func CanonicalName(text: String) -> String {
    let shape: ShapeFact = ShapeFrom(text);
    let pair: Pair = Wrap(shape.canonical);
    Print(pair.right);
    return shape.canonical;
}

func Main() -> Int {
    var out: Array<String> = [];
    ArrayPush(out, CanonicalName("a"));
    ArrayPush(out, CanonicalName("b"));
    Print(out[0]);
    Print(out[1]);
    return 0;
}
PGY

# A record formal callee pushes the lent text into an Array it releases.
cat >"$WORK_DIR/text_lent_to_released_holder.pgy" <<PGY
$shape_fact

func Collect(shape: ShapeFact) -> Int {
    var bag: Array<String> = [];
    ArrayPush(bag, shape.canonical);
    ArrayPush(bag, shape.names[0]);
    ArrayPush(bag, Concat("x", "y"));
    return ArrayLength(bag);
}

func SignatureFrom(text: String) -> String {
    let shape: ShapeFact = ShapeFrom(text);
    let count: Int = Collect(shape);
    if count > 5 { return "big"; }
    if text == "b" { return shape.names[0]; }
    return shape.canonical;
}

func Main() -> Int {
    var out: Array<String> = [];
    ArrayPush(out, SignatureFrom("a"));
    ArrayPush(out, SignatureFrom("b"));
    Print(out[0]);
    Print(out[1]);
    return 0;
}
PGY

# The record holds a temporary passed to the routine that built it.
cat >"$WORK_DIR/temporary_argument_lent.pgy" <<'PGY'
struct ShapeFact {
    ok: Bool;
    canonical: String;
    names: Array<String>;
}

func Wrap(text: String) -> ShapeFact {
    var names: Array<String> = [];
    return ShapeFact(true, text, names);
}

func WrappedName(base: String) -> String {
    let shape: ShapeFact = Wrap(Concat(base, "!"));
    return shape.canonical;
}

func Main() -> Int {
    var out: Array<String> = [];
    ArrayPush(out, WrappedName("x"));
    Print(out[0]);
    return 0;
}
PGY

cat >"$WORK_DIR/grown_through_copy.pgy" <<PGY
$shape_fact

func Grow(shape: ShapeFact) -> ShapeFact {
    var grown: ShapeFact = shape;
    ArrayPush(grown.names, "extra");
    return grown;
}

func ElementName(text: String) -> String {
    var shape: ShapeFact = ShapeFrom(text);
    shape = Grow(shape);
    return shape.names[0];
}

func Main() -> Int {
    var out: Array<String> = [];
    ArrayPush(out, ElementName("x"));
    Print(out[0]);
    return 0;
}
PGY

cat >"$WORK_DIR/stored_in_released_record.pgy" <<PGY
$shape_fact

struct Pair {
    left: String;
    right: String;
}

func PairedName(text: String) -> String {
    let shape: ShapeFact = ShapeFrom(text);
    let element: String = shape.names[0];
    let pair: Pair = Pair(element, shape.canonical);
    return pair.left;
}

func Main() -> Int {
    var out: Array<String> = [];
    ArrayPush(out, PairedName("x"));
    Print(out[0]);
    return 0;
}
PGY

cat >"$WORK_DIR/forwarded_record.pgy" <<PGY
$shape_fact

func Forwarded(text: String) -> ShapeFact {
    let shape: ShapeFact = ShapeFrom(text);
    return shape;
}

func CanonicalName(text: String) -> String {
    let shape: ShapeFact = Forwarded(text);
    return shape.canonical;
}

func Main() -> Int {
    var out: Array<String> = [];
    ArrayPush(out, CanonicalName("x"));
    Print(out[0]);
    return 0;
}
PGY

cat >"$WORK_DIR/element_replaced_by_callee.pgy" <<PGY
$shape_fact

func Rename(shape: ShapeFact) -> Int {
    var names: Array<String> = shape.names;
    ArraySet(names, 0, Concat("z", "z"));
    return ArrayLength(names);
}

func SignatureFrom(text: String) -> String {
    let shape: ShapeFact = ShapeFrom(text);
    let count: Int = Rename(shape);
    if count > 5 { return "big"; }
    return shape.names[0];
}

func Main() -> Int {
    var out: Array<String> = [];
    ArrayPush(out, SignatureFrom("a"));
    ArrayPush(out, SignatureFrom("b"));
    Print(out[0]);
    Print(out[1]);
    return 0;
}
PGY

"$CLANG" -DPGY_LLVM_ENABLED -I"$ROOT_DIR/src" -I"$ROOT_DIR/src/runtime" \
    -c "$ROOT_DIR/src/runtime/pgy_runtime_lib.c" -o "$WORK_DIR/runtime.o" 2>/dev/null ||
    fail "runtime object did not compile"

# expect_same NAME STDOUT: both general legs print STDOUT under ASan with
# leak detection off.
expect_same() {
    local name="$1" run status
    printf '%s' "$2" >"$WORK_DIR/$name.expected"
    (cd "$ROOT_DIR" && "$DRIVER" --emit-mir-json-verified "$WORK_REL/$name.pgy" -o "$WORK_REL/$name.mir.json" &&
        "$DRIVER" --mir-json-backend=c "$WORK_REL/$name.mir.json" -o "$WORK_REL/$name-direct.c" &&
        "$DRIVER" --mir-json-backend=llvm "$WORK_REL/$name.mir.json" -o "$WORK_REL/$name-direct.ll") \
        >"$WORK_DIR/$name-direct.log" 2>&1 || { cat "$WORK_DIR/$name-direct.log" >&2; fail "general route did not emit $name"; }
    ! grep -Fq 'CODEGEN ERROR' "$WORK_DIR/$name-direct.c" "$WORK_DIR/$name-direct.ll" || fail "general route refused $name"
    (cd "$ROOT_DIR" && "$CC" -x c -std=c11 -O0 -g -fsanitize=address -fno-omit-frame-pointer \
        -D_POSIX_C_SOURCE=200809L -Isrc -Isrc/runtime -pthread "$WORK_REL/$name-direct.c" \
        -o "$WORK_REL/$name-c-asan.exe" -lm) >"$WORK_DIR/$name-c-asan.compile.log" 2>&1 ||
        fail "general C of $name did not compile"
    sed -E 's/^(define [^{]*\))([^{]*)\{[[:space:]]*$/\1\2 sanitize_address {/' \
        "$WORK_DIR/$name-direct.ll" >"$WORK_DIR/$name-llvm-asan.ll"
    "$CLANG" -g -O0 -fsanitize=address -x ir "$WORK_DIR/$name-llvm-asan.ll" -x none "$WORK_DIR/runtime.o" -pthread -lm \
        -o "$WORK_DIR/$name-llvm-asan.exe" >"$WORK_DIR/$name-llvm-asan.compile.log" 2>&1 ||
        fail "general LLVM of $name did not compile with ASan"
    for run in c-asan llvm-asan; do
        status=0
        ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 "$WORK_DIR/$name-$run.exe" </dev/null \
            2>"$WORK_DIR/$name-$run.err" | tr -d '\r' >"$WORK_DIR/$name-$run.out" || status=$?
        [[ "$status" == 0 ]] && ! grep -q 'ERROR: AddressSanitizer' "$WORK_DIR/$name-$run.err" ||
            { cat "$WORK_DIR/$name-$run.err" >&2; fail "$name failed under $run"; }
        cmp -s "$WORK_DIR/$name.expected" "$WORK_DIR/$name-$run.out" ||
            { diff -u "$WORK_DIR/$name.expected" "$WORK_DIR/$name-$run.out" >&2 || true
              fail "$run $name printed other output"; }
    done
}

# expect_refused NAME: both general legs refuse the program at readiness 26
# and write no program.
expect_refused() {
    local name="$1" leg
    (cd "$ROOT_DIR" && "$DRIVER" --emit-mir-json-verified "$WORK_REL/$name.pgy" -o "$WORK_REL/$name.mir.json") \
        >"$WORK_DIR/$name-mir.log" 2>&1 || fail "self-host front end did not emit MIR for $name"
    for leg in c llvm; do
        rm -f "$WORK_DIR/$name-direct.$leg"
        if (cd "$ROOT_DIR" && "$DRIVER" --mir-json-backend=$leg "$WORK_REL/$name.mir.json" \
                -o "$WORK_REL/$name-direct.$leg") >"$WORK_DIR/$name-$leg.log" 2>&1; then
            fail "general $leg admitted $name"
        fi
        grep -Fq "program_readiness=26 failed=program-extension" "$WORK_DIR/$name-$leg.log" ||
            { cat "$WORK_DIR/$name-$leg.log" >&2; fail "general $leg refused $name for another reason"; }
        [[ ! -s "$WORK_DIR/$name-direct.$leg" ]] || fail "general $leg wrote a program for refused $name"
    done
}

expect_same readonly_call_selection 'x?Array<y!>len'
expect_same text_rendered_by_callee 'a!- func: g|- rejected: <b'
expect_same text_wrapped_by_callee 'xx<a<b'
expect_same text_lent_to_released_holder '<ab!'
expect_same temporary_argument_lent 'x!'
expect_refused grown_through_copy
expect_refused stored_in_released_record
expect_refused forwarded_record
expect_refused element_replaced_by_callee
echo "[$LABEL] 5 results read from kept record locals run under ASan on C and LLVM; 4 neighbours outside the rule are refused at readiness 26: PASS"
