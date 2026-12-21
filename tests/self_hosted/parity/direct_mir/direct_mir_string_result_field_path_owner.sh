#!/usr/bin/env bash
# A String result read from an Option<String> payload or from a String field
# of an Option<record> result. The self-host producer plans these paths
# (ast_collection_fresh_string_path_plan_owner.pgy): a path is owned when its
# every leaf is owned text or a literal and every path it reads is owned, and
# then each literal leaf is copied where it is built
# (ast_owned_string_result_return_domain_owner.pgy). The MIR verifier proves
# the same field paths (direct_mir_scalar_program_string_result_field_path_owner.pgy).
# Each owned program pushes these results into an Array<String> that owns
# them, and the general route's C and LLVM print the expected stdout under
# ASan with no leak. Native is no oracle here: it frees the static "" of the
# record field as owned and crashes on the first program
# (docs/truth/evidence/2026-12-17_string_result_field_paths.md). Each
# neighbour would free text another holder still reads if its path were
# owned: a payload or field lent from a formal, an Option local assigned a
# lent record, and a field read twice, once into the caller's record.
# Collect drops its Array before the lender or the record is read, so a wrong
# promotion is a use after free under ASan (the twice-read field was one on
# 2026-12-17 with the read count dropped); each prints its stdout. A field
# lent from a local record its routine releases is refused at readiness 26.
# A field of a record local that only member reads and read-only calls see
# is lent from a kept record the routine never releases
# (direct_mir_scalar_program_kept_record_local_owner.pgy), so a static and a
# Concat exit may join there; once the record is handed to a callee that
# returns it, the joined field must have a static origin and is refused.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
pgy_prepend_windows_runtime_paths

LABEL="direct-mir-string-result-field-path"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
WORK_REL=".tmp/self_hosted/direct_mir_string_result_field_path"
WORK_DIR="$ROOT_DIR/$WORK_REL"
CC="${PGY_SELFHOST_CC:-gcc}"; CLANG="${PGY_SELFHOST_CLANG:-clang}"

fail() { echo "[$LABEL] $*" >&2; exit 1; }
pgy_require_runnable_binary_here "$LABEL" "$DRIVER" || exit 1

rm -rf "$WORK_DIR"
mkdir -p "$WORK_DIR"

token_read='struct TokenRead {
    let value: String;
    let end: Int;
}

func ReadTokenAt(text: String, i: Int) -> Option<TokenRead> {
    if i < 0 { return None; }
    if i == 0 { return Some(TokenRead("", 1)); }
    return Some(TokenRead(Substring(text, 0, i), i));
}'

# A literal and a Substring field reach the Array through a payload function
# that also returns a literal payload (copied inside Some), and a String
# function that also returns a literal.
cat >"$WORK_DIR/payload_chain.pgy" <<PGY
$token_read

func TokenFieldOpt(text: String, i: Int) -> Option<String> {
    if i == 3 { return Some("x"); }
    let read: Option<TokenRead> = ReadTokenAt(text, i);
    if !IsSome(read) { return None; }
    return Some(UnwrapOption(read).value);
}

func TokenFactAt(text: String, i: Int) -> String {
    let value: Option<String> = TokenFieldOpt(text, i);
    if !IsSome(value) { return ""; }
    return UnwrapOption(value);
}

func Main() -> Int {
    var tokens: Array<String> = [];
    var i: Int = -1;
    while i < 4 {
        ArrayPush(tokens, TokenFactAt("hello", i));
        i = i + 1;
    }
    Print(StringJoin(tokens, ","));
    return 0;
}
PGY

# The field is read straight from the record result beside a Substring.
cat >"$WORK_DIR/field_token.pgy" <<PGY
$token_read

func ScalarToken(text: String, i: Int) -> String {
    if i > 3 { return ""; }
    if i >= 0 {
        let read: Option<TokenRead> = ReadTokenAt(text, i);
        if !IsSome(read) { return ""; }
        return UnwrapOption(read).value;
    }
    return Substring(text, 1, 2);
}

func Main() -> Int {
    var tokens: Array<String> = [];
    var i: Int = -1;
    while i < 5 {
        ArrayPush(tokens, ScalarToken("hello", i));
        i = i + 1;
    }
    Print(StringJoin(tokens, ","));
    return 0;
}
PGY

# Resolve forwarding declarations by identity, not source order. The two
# forwarding-only helpers still lend static text; only the mixed routine's
# static branch clones. A runtime call result controls the copied branch.
cat >"$WORK_DIR/static_forward_chain.pgy" <<'PGY'
func Mixed(flag: Bool, text: String) -> String {
    if flag { return ForwardTwo(); }
    return Fresh(text);
}

func ForwardTwo() -> String { return ForwardOne(); }
func Fresh(text: String) -> String { return Concat(text, "!"); }
func ForwardOne() -> String { return Seed(); }
func Seed() -> String { return "still"; }

func Main() -> Int {
    var results: Array<String> = [];
    ArrayPush(results, Mixed(true, "hello"));
    ArrayPush(results, Mixed(false, "hello"));
    Print(StringJoin(results, ","));
    return 0;
}
PGY

# neighbour NAME DECLARATIONS FACT: FACT(text, i) is pushed into an Array that
# Collect drops; Main prints the count and then the lender.
neighbour() {
    cat >"$WORK_DIR/$1.pgy" <<PGY
$2

func Collect(text: String) -> Int {
    var tokens: Array<String> = [];
    var i: Int = -1;
    while i < 4 {
        ArrayPush(tokens, $3(text, i));
        i = i + 1;
    }
    return ArrayLength(tokens);
}

func Main() -> Int {
    let source: String = Concat("he", "llo");
    Print(ToString(Collect(source)));
    Print(source);
    return 0;
}
PGY
}

neighbour lent_payload 'func LendOpt(text: String, i: Int) -> Option<String> {
    if i < 0 { return None; }
    return Some(text);
}

func LentFactAt(text: String, i: Int) -> String {
    let value: Option<String> = LendOpt(text, i);
    if !IsSome(value) { return ""; }
    return UnwrapOption(value);
}' LentFactAt

neighbour lent_field 'struct TagRead {
    let value: String;
    let tag: String;
}

func ReadTagAt(text: String, i: Int) -> Option<TagRead> {
    if i < 0 { return None; }
    if i == 0 { return Some(TagRead("", text)); }
    return Some(TagRead(Substring(text, 0, i), text));
}

func TagFactAt(text: String, i: Int) -> String {
    let read: Option<TagRead> = ReadTagAt(text, i);
    if !IsSome(read) { return ""; }
    return UnwrapOption(read).tag;
}' TagFactAt

neighbour rebound_option "$token_read

func LendTokenAt(text: String, i: Int) -> Option<TokenRead> {
    if i < 0 { return None; }
    return Some(TokenRead(text, i));
}

func TokenFactAt(text: String, i: Int) -> String {
    var read: Option<TokenRead> = ReadTokenAt(text, i);
    if i > 1 { read = LendTokenAt(text, i); }
    if !IsSome(read) { return \"\"; }
    return UnwrapOption(read).value;
}" TokenFactAt

# The field is stored in the caller's Holder and returned, so the Holder and
# the Array hold one String once the field is read twice.
cat >"$WORK_DIR/field_read_twice.pgy" <<PGY
$token_read

struct Holder {
    name: String;
}

func TokenFactAt(text: String, i: Int, inout holder: Holder) -> String {
    let read: Option<TokenRead> = ReadTokenAt(text, i);
    if !IsSome(read) { return ""; }
    holder.name = UnwrapOption(read).value;
    return UnwrapOption(read).value;
}

func Collect(text: String, inout holder: Holder) -> Int {
    var tokens: Array<String> = [];
    var i: Int = -1;
    while i < 4 {
        ArrayPush(tokens, TokenFactAt(text, i, holder));
        i = i + 1;
    }
    return ArrayLength(tokens);
}

func Main() -> Int {
    var holder: Holder = Holder("");
    Print(ToString(Collect("hello", holder)));
    Print(holder.name);
    return 0;
}
PGY

# Make returns a field lent from a record local it releases.
cat >"$WORK_DIR/field_of_local.pgy" <<'PGY'
struct Table {
    names: Array<String>;
    title: String;
}

struct Entry {
    let name: String;
    let at: Int;
}

func EntryOpt(ref table: Table, i: Int) -> Option<Entry> {
    if i < 0 || i >= ArrayLength(table.names) { return None; }
    return Some(Entry(table.names[i], i));
}

func Make(n: Int) -> String {
    var names: Array<String> = [];
    ArrayPush(names, Concat("x", ToString(n)));
    let table: Table = Table(names, "T");
    return UnwrapOption(EntryOpt(table, 0)).name;
}

func Main() -> Int {
    var total: Int = 0;
    var round: Int = 0;
    while round < 10 {
        var out: Array<String> = [];
        ArrayPush(out, Make(round));
        total = total + StringLength(out[0]);
        round = round + 1;
    }
    Print(ToString(total));
    return 0;
}
PGY

"$CLANG" -DPGY_LLVM_ENABLED -I"$ROOT_DIR/src" -I"$ROOT_DIR/src/runtime" \
    -c "$ROOT_DIR/src/runtime/pgy_runtime_lib.c" -o "$WORK_DIR/runtime.o" 2>/dev/null ||
    fail "runtime object did not compile"

# expect_same NAME LEAKS STDOUT: both general legs print STDOUT under ASan;
# with LEAKS "none" they also leak nothing.
expect_same() {
    local name="$1" leaks="$2" run status detect=0
    [[ "$leaks" == none ]] && detect=1
    printf '%s' "$3" >"$WORK_DIR/$name.expected"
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
        ASAN_OPTIONS=detect_leaks=$detect:halt_on_error=1 "$WORK_DIR/$name-$run.exe" </dev/null \
            2>"$WORK_DIR/$name-$run.err" | tr -d '\r' >"$WORK_DIR/$name-$run.out" || status=$?
        [[ "$status" == 0 ]] && ! grep -q 'ERROR: \(AddressSanitizer\|LeakSanitizer\)' "$WORK_DIR/$name-$run.err" ||
            { cat "$WORK_DIR/$name-$run.err" >&2; fail "$name failed under $run"; }
        cmp -s "$WORK_DIR/$name.expected" "$WORK_DIR/$name-$run.out" ||
            { diff -u "$WORK_DIR/$name.expected" "$WORK_DIR/$name-$run.out" >&2 || true
              fail "$run $name printed other output"; }
    done
}

# expect_refused NAME: both general legs refuse the push of the lent result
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

# A uniquely defined local record with literal fields may lend its String.
cat >"$WORK_DIR/static_local_record.pgy" <<'PGY'
struct CallableShape {
    ok: Bool;
    return_type: String;
}

func GetShape(seed: String) -> CallableShape {
    return CallableShape { ok: true, return_type: "static" };
}

func OptionalResult(seed: String, enabled: Bool) -> Option<String> {
    if !enabled { return None; }
    let callable: CallableShape = GetShape(seed);
    if callable.ok { return Some(callable.return_type); }
    return None;
}

func Classify(seed: String, enabled: Bool) -> String {
    let out: Option<String> = OptionalResult(seed, enabled);
    if IsSome(out) { return UnwrapOption(out); }
    return "none";
}

func Main() -> Int {
    var results: Array<String> = [];
    ArrayPush(results, Classify("x", true));
    ArrayPush(results, Classify("x", false));
    Print(StringJoin(results, ","));
    return 0;
}
PGY

# A write through that field invalidates the literal witness.
cat >"$WORK_DIR/mutated_local_record.pgy" <<'PGY'
struct CallableShape {
    ok: Bool;
    return_type: String;
}

func GetShape(seed: String) -> CallableShape {
    return CallableShape { ok: true, return_type: "static" };
}

func OptionalResult(seed: String, enabled: Bool) -> Option<String> {
    if !enabled { return None; }
    var callable: CallableShape = GetShape(seed);
    callable.return_type = Concat(seed, "?");
    if callable.ok { return Some(callable.return_type); }
    return None;
}

func Classify(seed: String, enabled: Bool) -> String {
    let out: Option<String> = OptionalResult(seed, enabled);
    if IsSome(out) { return UnwrapOption(out); }
    return "none";
}

func Main() -> Int {
    var results: Array<String> = [];
    ArrayPush(results, Classify("x", true));
    ArrayPush(results, Classify("x", false));
    Print(StringJoin(results, ","));
    return 0;
}
PGY

expect_same static_local_record none 'static,none'
# Every producer exit must be checked, including a forwarded exit. The two
# static strings differ to ensure provenance never replaces the actual value.
python3 - "$WORK_DIR" <<'PY'
from pathlib import Path
import sys

work = Path(sys.argv[1])
base = (work / "static_local_record.pgy").read_text(encoding="utf-8")
original = '''func GetShape(seed: String) -> CallableShape {
    return CallableShape { ok: true, return_type: "static" };
}'''
replacement = '''func ForwardShape() -> CallableShape {
    return CallableShape { ok: true, return_type: "forwarded" };
}

func GetShape(seed: String) -> CallableShape {
    if seed == "x" { return CallableShape { ok: true, return_type: "static" }; }
    return ForwardShape();
}'''
assert base.count(original) == 1
assert base.count('Classify("x", false)') == 1
positive = base.replace(original, replacement).replace(
    'Classify("x", false)', 'Classify("y", true)')
(work / "static_record_forwarded_join.pgy").write_text(positive, encoding="utf-8")
mixed = positive.replace('return_type: "forwarded"', 'return_type: Concat("for", "warded")')
(work / "mixed_record_forwarded_join.pgy").write_text(mixed, encoding="utf-8")
read = '''    let callable: CallableShape = GetShape(seed);
    if callable.ok { return Some(callable.return_type); }'''
handed = '''    let callable: CallableShape = GetShape(seed);
    let echoed: CallableShape = Echo(callable);
    if echoed.ok && callable.ok { return Some(callable.return_type); }'''
echo = '''func Echo(shape: CallableShape) -> CallableShape {
    return shape;
}

func OptionalResult'''
assert mixed.count(read) == 1 and mixed.count('func OptionalResult') == 1
handed_on = mixed.replace(read, handed).replace('func OptionalResult', echo)
(work / "mixed_record_handed_on.pgy").write_text(handed_on, encoding="utf-8")
PY
expect_same static_record_forwarded_join none 'static,forwarded'
expect_same mixed_record_forwarded_join leaks 'static,forwarded'
expect_refused mixed_record_handed_on
expect_refused mutated_local_record
expect_same payload_chain none ',,h,he,x'
expect_same field_token none 'el,,h,he,hel,'
expect_same static_forward_chain none 'still,hello!'
# Runtime parity alone cannot distinguish an unnecessary copy of the fresh
# branch or copies added to the forwarding functions.
python3 - "$WORK_DIR/static_forward_chain.mir.json" <<'PY'
import json
import sys

with open(sys.argv[1], encoding="utf-8") as handle:
    routines = json.load(handle)["routines"]
routines = {row["name"]: row for row in routines}
clones = []
for name, routine in routines.items():
    for block in routine["blocks"]:
        for instruction in block["instructions"]:
            if instruction["kind"] != "return":
                continue
            graph = instruction["expr0_graph"]
            if graph is None:
                continue
            nodes = graph["nodes"]
            clone_nodes = [n for n, node in enumerate(nodes) if node["call_target_name"] == "Clone"]
            for clone in clone_nodes:
                root = nodes[graph["root"]]
                if root["kind"] != "call_argument" or root["left"] != clone:
                    sys.exit(f"{name}: expected Clone as the outer one-argument call")
                operand = nodes[root["right"]]
                if operand["kind"] != "call" or operand["call_target_name"] != "ForwardTwo":
                    sys.exit(f"{name}: unexpected Clone operand {operand!r}")
                clones.append((name, [operand["call_target_syntax_id"]]))
expected = [("Mixed", [routines["ForwardTwo"]["source_syntax_id"]])]
if clones != expected:
    sys.exit(f"exact static return copy mismatch: got {clones!r}, expected {expected!r}")
PY
expect_same lent_payload leaks '5hello'
expect_same lent_field leaks '5hello'
expect_same rebound_option leaks '5hello'
expect_same field_read_twice leaks '5hel'
expect_refused field_of_local
echo "[$LABEL] owned payload, field, and forwarded static results move into owning Arrays with no leak; 5 lent, rebound, twice-read or kept-record paths run under ASan; 3 unsafe local field paths are refused at readiness 26: PASS"

# A successful projection is static; on rejection neither owned field escapes.
cat >"$WORK_DIR/selected_static_with_owned_failure.pgy" <<'PGY'
struct Signature {
    ok: Bool;
    error: String;
    value: String;
}
func MakeSignature(seed: String, good: Bool) -> Signature {
    if good { return Signature(true, "", "static"); }
    return Signature(false, Concat("error ", seed), Concat("discard ", seed));
}
func Selected(seed: String, good: Bool) -> Option<String> {
    let sig: Signature = MakeSignature(seed, good);
    if sig.ok { return Some(sig.value); }
    return None;
}
func Classify(seed: String, good: Bool) -> String {
    let answer: Option<String> = Selected(seed, good);
    if IsSome(answer) { return UnwrapOption(answer); }
    return "none";
}
func Main() -> Int {
    var values: Array<String> = [];
    ArrayPush(values, Classify("a", true));
    ArrayPush(values, Classify("b", false));
    Print(StringJoin(values, ","));
    return 0;
}
PGY
# Without the guard, or with a dynamic success value, the selection is not
# static. The record is then kept (never released) and its field lent, so
# each prints its stdout under ASan; a selection that released the record
# would free the field the unguarded rejection path returns.
cat >"$WORK_DIR/selected_static_with_owned_failure_missing_guard.pgy" <<'PGY'
struct Signature {
    ok: Bool;
    error: String;
    value: String;
}
func MakeSignature(seed: String, good: Bool) -> Signature {
    if good { return Signature(true, "", "static"); }
    return Signature(false, Concat("error ", seed), Concat("discard ", seed));
}
func Selected(seed: String, good: Bool) -> Option<String> {
    let sig: Signature = MakeSignature(seed, good);
    return Some(sig.value);
}
func Classify(seed: String, good: Bool) -> String {
    let answer: Option<String> = Selected(seed, good);
    if IsSome(answer) { return UnwrapOption(answer); }
    return "none";
}
func Main() -> Int {
    var values: Array<String> = [];
    ArrayPush(values, Classify("a", true));
    ArrayPush(values, Classify("b", false));
    Print(StringJoin(values, ","));
    return 0;
}
PGY
cat >"$WORK_DIR/selected_static_with_owned_failure_mixed.pgy" <<'PGY'
struct Signature {
    ok: Bool;
    error: String;
    value: String;
}
func MakeSignature(seed: String, good: Bool) -> Signature {
    if good && seed == "mixed" { return Signature(true, "", Concat("dynamic ", seed)); }
    if good { return Signature(true, "", "static"); }
    return Signature(false, Concat("error ", seed), Concat("discard ", seed));
}
func Selected(seed: String, good: Bool) -> Option<String> {
    let sig: Signature = MakeSignature(seed, good);
    if sig.ok { return Some(sig.value); }
    return None;
}
func Classify(seed: String, good: Bool) -> String {
    let answer: Option<String> = Selected(seed, good);
    if IsSome(answer) { return UnwrapOption(answer); }
    return "none";
}
func Main() -> Int {
    var values: Array<String> = [];
    ArrayPush(values, Classify("a", true));
    ArrayPush(values, Classify("b", false));
    ArrayPush(values, Classify("mixed", true));
    Print(StringJoin(values, ","));
    return 0;
}
PGY
expect_same selected_static_with_owned_failure none 'static,none'
expect_same selected_static_with_owned_failure_missing_guard leaks 'static,discard b'
expect_same selected_static_with_owned_failure_mixed leaks 'static,none,dynamic mixed'
echo "[$LABEL] guarded static selection retires rejected String siblings; the unguarded and dynamic neighbours keep their record: PASS"

# Return handoff is per exact constructor slot and distinct local lifetime.
cat >"$WORK_DIR/selected_static_array_handoff.pgy" <<'PGY'
struct Signature {
    ok: Bool;
    error: String;
    siblings: Array<String>;
    value: String;
}
func MakeSignature(seed: String, good: Bool) -> Signature {
    if good {
        let empty: Array<String> = [];
        return Signature(true, "", empty, "static");
    }
    var siblings: Array<String> = [];
    ArrayPushOwnedString(siblings, Concat("owned ", seed));
    return Signature(false, Concat("error ", seed), siblings, Concat("discard ", seed));
}
func Selected(seed: String, good: Bool) -> Option<String> {
    let sig: Signature = MakeSignature(seed, good);
    if sig.ok { return Some(sig.value); }
    return None;
}
func Classify(seed: String, good: Bool) -> String {
    let answer: Option<String> = Selected(seed, good);
    if IsSome(answer) { return UnwrapOption(answer); }
    return "none";
}
func Main() -> Int {
    var values: Array<String> = [];
    ArrayPush(values, Classify("a", true));
    ArrayPush(values, Classify("b", false));
    Print(StringJoin(values, ","));
    return 0;
}
PGY
# A borrowed or shared sibling Array is withheld from the selection. The
# record is kept, so neither neighbour frees the borrowed element or the
# shared storage (a released record would, under ASan).
cat >"$WORK_DIR/selected_static_array_borrowed.pgy" <<'PGY'
struct Signature {
    ok: Bool;
    error: String;
    siblings: Array<String>;
    value: String;
}
func MakeSignature(seed: String, good: Bool) -> Signature {
    if good {
        let empty: Array<String> = [];
        return Signature(true, "", empty, "static");
    }
    var siblings: Array<String> = [];
    ArrayPush(siblings, seed);
    return Signature(false, Concat("error ", seed), siblings, Concat("discard ", seed));
}
func Selected(seed: String, good: Bool) -> Option<String> {
    let sig: Signature = MakeSignature(seed, good);
    if sig.ok { return Some(sig.value); }
    return None;
}
func Classify(seed: String, good: Bool) -> String {
    let answer: Option<String> = Selected(seed, good);
    if IsSome(answer) { return UnwrapOption(answer); }
    return "none";
}
func Main() -> Int {
    var values: Array<String> = [];
    ArrayPush(values, Classify("a", true));
    ArrayPush(values, Classify("b", false));
    Print(StringJoin(values, ","));
    return 0;
}
PGY
cat >"$WORK_DIR/selected_static_array_shared_definition.pgy" <<'PGY'
struct Signature {
    ok: Bool;
    error: String;
    siblings: Array<String>;
    value: String;
}
func MakeSignature(seed: String, good: Bool) -> Signature {
    var siblings: Array<String> = [];
    if good { return Signature(true, "", siblings, "static"); }
    ArrayPushOwnedString(siblings, Concat("owned ", seed));
    return Signature(false, Concat("error ", seed), siblings, Concat("discard ", seed));
}
func Selected(seed: String, good: Bool) -> Option<String> {
    let sig: Signature = MakeSignature(seed, good);
    if sig.ok { return Some(sig.value); }
    return None;
}
func Classify(seed: String, good: Bool) -> String {
    let answer: Option<String> = Selected(seed, good);
    if IsSome(answer) { return UnwrapOption(answer); }
    return "none";
}
func Main() -> Int {
    var values: Array<String> = [];
    ArrayPush(values, Classify("a", true));
    ArrayPush(values, Classify("b", false));
    Print(StringJoin(values, ","));
    return 0;
}
PGY
expect_same selected_static_array_handoff none 'static,none'
expect_same selected_static_array_borrowed leaks 'static,none'
expect_same selected_static_array_shared_definition leaks 'static,none'
echo "[$LABEL] guarded empty/owned Array field retirements; withheld handoffs keep their record: PASS"

# A literal call argument restricts one producer partition, not a routine-wide promise.
cat >"$WORK_DIR/selected_static_literal_context.pgy" <<'PGY'
struct Signature {
    ok: Bool;
    error: String;
    value: String;
}
func MakeSignature(kind: String, seed: String, good: Bool) -> Signature {
    if kind != "constructor" { return Signature(true, "", Concat("dynamic ", seed)); }
    if good { return Signature(true, "", "static"); }
    return Signature(false, Concat("error ", seed), Concat("discard ", seed));
}
func Selected(seed: String, good: Bool) -> Option<String> {
    let sig: Signature = MakeSignature("constructor", seed, good);
    if sig.ok { return Some(sig.value); }
    return None;
}
func Classify(seed: String, good: Bool) -> String {
    let answer: Option<String> = Selected(seed, good);
    if IsSome(answer) { return UnwrapOption(answer); }
    return "none";
}
func Main() -> Int {
    var values: Array<String> = [];
    ArrayPush(values, Classify("a", true));
    ArrayPush(values, Classify("b", false));
    Print(StringJoin(values, ","));
    return 0;
}
PGY
# An unknown or wrong context reaches the dynamic exit; the record is kept
# and the dynamic field lent.
cat >"$WORK_DIR/selected_static_unknown_context.pgy" <<'PGY'
struct Signature {
    ok: Bool;
    error: String;
    value: String;
}
func MakeSignature(kind: String, seed: String, good: Bool) -> Signature {
    if kind != "constructor" { return Signature(true, "", Concat("dynamic ", seed)); }
    if good { return Signature(true, "", "static"); }
    return Signature(false, Concat("error ", seed), Concat("discard ", seed));
}
func Selected(seed: String, good: Bool) -> Option<String> {
    let sig: Signature = MakeSignature(seed, seed, good);
    if sig.ok { return Some(sig.value); }
    return None;
}
func Classify(seed: String, good: Bool) -> String {
    let answer: Option<String> = Selected(seed, good);
    if IsSome(answer) { return UnwrapOption(answer); }
    return "none";
}
func Main() -> Int {
    var values: Array<String> = [];
    ArrayPush(values, Classify("a", true));
    ArrayPush(values, Classify("b", false));
    Print(StringJoin(values, ","));
    return 0;
}
PGY
cat >"$WORK_DIR/selected_static_wrong_context.pgy" <<'PGY'
struct Signature {
    ok: Bool;
    error: String;
    value: String;
}
func MakeSignature(kind: String, seed: String, good: Bool) -> Signature {
    if kind != "constructor" { return Signature(true, "", Concat("dynamic ", seed)); }
    if good { return Signature(true, "", "static"); }
    return Signature(false, Concat("error ", seed), Concat("discard ", seed));
}
func Selected(seed: String, good: Bool) -> Option<String> {
    let sig: Signature = MakeSignature("lookup", seed, good);
    if sig.ok { return Some(sig.value); }
    return None;
}
func Classify(seed: String, good: Bool) -> String {
    let answer: Option<String> = Selected(seed, good);
    if IsSome(answer) { return UnwrapOption(answer); }
    return "none";
}
func Main() -> Int {
    var values: Array<String> = [];
    ArrayPush(values, Classify("a", true));
    ArrayPush(values, Classify("b", false));
    Print(StringJoin(values, ","));
    return 0;
}
PGY
expect_same selected_static_literal_context none 'static,none'
expect_same selected_static_unknown_context leaks 'dynamic a,dynamic b'
expect_same selected_static_wrong_context leaks 'dynamic a,dynamic b'
echo "[$LABEL] exact literal context; unknown/wrong calls keep their record: PASS"
