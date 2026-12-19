#!/usr/bin/env bash
# Native owned String results: a routine may give its caller ownership of
# the String it returns only when that String is an allocation nobody else
# keeps. Until 2026-12-19 the native owner took source zero (no Array<String>
# loan, no input backing) for an allocation. A literal kept in a record
# field, a lent formal, a literal or a String handed back by a callee then
# reached an owned Array<String> uncopied, and its release at exit freed
# static storage or the caller's String a second time on C and LLVM
# (docs/truth/evidence/2026-12-19_native_owned_string_result_payload.md).
# Each program pushes the results into an Array<String> that owns its
# elements; it must compile, print the expected line and run clean under
# ASan. The owned controls must keep their transfer: a copy of an
# allocation that was already owned leaks it, and LSan reports the leak.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
pgy_prepend_windows_runtime_paths
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
LABEL=owned-string-result-borrowed-payload
pgy_require_runnable_binary_here "$LABEL" "$PGY"
for tool in gcc clang timeout cmp; do
    command -v "$tool" >/dev/null 2>&1 || { echo "[$LABEL] missing tool: $tool" >&2; exit 1; }
done
cd "$ROOT_DIR"
mkdir -p .tmp
WORK="$(mktemp -d .tmp/owned-string-result-borrowed-payload.XXXXXX)"

# A record field read out of an Option payload; one constructor stores "".
cat >"$WORK/static_field.pgy" <<'EOF'
struct TokenRead { let value: String; let end: Int; }
func ReadTokenAt(text: String, i: Int) -> Option<TokenRead> {
    if i < 0 { return None; }
    if i == 0 { return Some(TokenRead("", 1)); }
    return Some(TokenRead(Substring(text, 0, i), i));
}
func TokenFieldOpt(text: String, i: Int) -> Option<String> {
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
    while i < 4 { ArrayPush(tokens, TokenFactAt("hello", i)); i = i + 1; }
    Print(StringJoin(tokens, ","));
    return 0;
}
EOF

# The caller's String lent back through Some(formal).
cat >"$WORK/lent_payload.pgy" <<'EOF'
func LendOpt(text: String, i: Int) -> Option<String> { if i < 0 { return None; } return Some(text); }
func LentFactAt(text: String, i: Int) -> String {
    let value: Option<String> = LendOpt(text, i);
    if !IsSome(value) { return ""; }
    return UnwrapOption(value);
}
func Main() -> Int {
    var tokens: Array<String> = [];
    let source: String = Concat("he", "llo");
    var i: Int = -1;
    while i < 3 { ArrayPush(tokens, LentFactAt(source, i)); i = i + 1; }
    Print(StringJoin(tokens, ","));
    return 0;
}
EOF

# The same lent String through an immutable local.
cat >"$WORK/lent_local_payload.pgy" <<'EOF'
func LendOpt(text: String, i: Int) -> Option<String> {
    if i < 0 { return None; }
    let kept: String = text;
    return Some(kept);
}
func LentFactAt(text: String, i: Int) -> String {
    let value: Option<String> = LendOpt(text, i);
    if !IsSome(value) { return ""; }
    return UnwrapOption(value);
}
func Main() -> Int {
    var tokens: Array<String> = [];
    let source: String = Concat("he", "llo");
    var i: Int = -1;
    while i < 3 { ArrayPush(tokens, LentFactAt(source, i)); i = i + 1; }
    Print(StringJoin(tokens, ","));
    return 0;
}
EOF

# A lent String handed back by a callee before it is wrapped.
cat >"$WORK/handed_back_payload.pgy" <<'EOF'
func Id(text: String) -> String { return text; }
func LendOpt(text: String, i: Int) -> Option<String> { if i < 0 { return None; } return Some(Id(text)); }
func LentFactAt(text: String, i: Int) -> String {
    let value: Option<String> = LendOpt(text, i);
    if !IsSome(value) { return ""; }
    return UnwrapOption(value);
}
func Main() -> Int {
    var tokens: Array<String> = [];
    let source: String = Concat("he", "llo");
    var i: Int = -1;
    while i < 3 { ArrayPush(tokens, LentFactAt(source, i)); i = i + 1; }
    Print(StringJoin(tokens, ","));
    return 0;
}
EOF

# A lent String kept in a record field read out of an Option payload.
cat >"$WORK/lent_field.pgy" <<'EOF'
struct TokenRead { let value: String; let end: Int; }
func ReadOpt(text: String, i: Int) -> Option<TokenRead> {
    if i < 0 { return None; }
    return Some(TokenRead(text, 1));
}
func FieldOpt(text: String, i: Int) -> Option<String> {
    let read: Option<TokenRead> = ReadOpt(text, i);
    if !IsSome(read) { return None; }
    return Some(UnwrapOption(read).value);
}
func FactAt(text: String, i: Int) -> String {
    let value: Option<String> = FieldOpt(text, i);
    if !IsSome(value) { return ""; }
    return UnwrapOption(value);
}
func Main() -> Int {
    var tokens: Array<String> = [];
    let source: String = Concat("he", "llo");
    var i: Int = -1;
    while i < 3 { ArrayPush(tokens, FactAt(source, i)); i = i + 1; }
    Print(StringJoin(tokens, ","));
    return 0;
}
EOF

# A literal payload, directly and from a callee that returns only literals.
cat >"$WORK/literal_payload.pgy" <<'EOF'
func Word() -> String { return "word"; }
func LitOpt(i: Int) -> Option<String> { if i < 0 { return None; } return Some("lit"); }
func WordOpt(i: Int) -> Option<String> { if i < 0 { return None; } return Some(Word()); }
func LitFactAt(i: Int) -> String {
    let value: Option<String> = LitOpt(i);
    if !IsSome(value) { return ""; }
    return UnwrapOption(value);
}
func WordFactAt(i: Int) -> String {
    let value: Option<String> = WordOpt(i);
    if !IsSome(value) { return ""; }
    return UnwrapOption(value);
}
func Main() -> Int {
    var tokens: Array<String> = [];
    var i: Int = -1;
    while i < 2 {
        ArrayPush(tokens, LitFactAt(i));
        ArrayPush(tokens, WordFactAt(i));
        i = i + 1;
    }
    Print(StringJoin(tokens, ","));
    return 0;
}
EOF

# No Option: a callee hands back its argument, a literal, or either one.
cat >"$WORK/handed_back_result.pgy" <<'EOF'
func Id(text: String) -> String { return text; }
func Pick(text: String, first: Bool) -> String {
    if first { return text; }
    return "x";
}
func Lent(text: String, i: Int) -> String {
    if i < 0 { return ""; }
    return Id(text);
}
func Literal(i: Int) -> String {
    if i < 0 { return ""; }
    return Id("lit");
}
func Mixed(i: Int) -> String {
    if i < 0 { return ""; }
    return Pick(Concat("he", "llo"), i == 0);
}
func Main() -> Int {
    var tokens: Array<String> = [];
    let source: String = Concat("so", "urce");
    var i: Int = -1;
    while i < 2 {
        ArrayPush(tokens, Lent(source, i));
        ArrayPush(tokens, Literal(i));
        ArrayPush(tokens, Mixed(i));
        i = i + 1;
    }
    Print(StringJoin(tokens, ","));
    return 0;
}
EOF

# Owned controls: a callee whose own receipt proves a fresh Substring, and
# every Some payload a fresh Substring. They print element by element: the
# joined String of Print(StringJoin(...)) is never released.
cat >"$WORK/owned_result.pgy" <<'EOF'
func Fresh(text: String, i: Int) -> String { return Substring(text, 0, i); }
func FreshFactAt(text: String, i: Int) -> String {
    if i < 0 { return ""; }
    return Fresh(text, i);
}
func Main() -> Int {
    var tokens: Array<String> = [];
    var i: Int = -1;
    while i < 4 { ArrayPush(tokens, FreshFactAt("hello", i)); i = i + 1; }
    var k: Int = 0;
    while k < ArrayLength(tokens) { Print(tokens[k]); Print(","); k = k + 1; }
    return 0;
}
EOF

cat >"$WORK/owned_payload.pgy" <<'EOF'
func OwnedOpt(text: String, i: Int) -> Option<String> { if i < 0 { return None; } return Some(Substring(text, 0, i)); }
func OwnedFactAt(text: String, i: Int) -> String {
    let value: Option<String> = OwnedOpt(text, i);
    if !IsSome(value) { return ""; }
    return UnwrapOption(value);
}
func Main() -> Int {
    var tokens: Array<String> = [];
    var i: Int = -1;
    while i < 4 { ArrayPush(tokens, OwnedFactAt("hello", i)); i = i + 1; }
    var k: Int = 0;
    while k < ArrayLength(tokens) { Print(tokens[k]); Print(","); k = k + 1; }
    return 0;
}
EOF

# case|expected stdout|leak check (1: an owned transfer must not leak)
CASES=(
    "static_field|,,h,he,hel|0"
    "lent_payload|,hello,hello,hello|0"
    "lent_local_payload|,hello,hello,hello|0"
    "handed_back_payload|,hello,hello,hello|0"
    "lent_field|,hello,hello,hello|0"
    "literal_payload|,,lit,word,lit,word|0"
    "handed_back_result|,,,source,lit,hello,source,lit,x|0"
    "owned_result|,,h,he,hel,|1"
    "owned_payload|,,h,he,hel,|1"
)

timeout 60s clang -O0 -g -fsanitize=address -DPGY_LLVM_ENABLED -Isrc -Isrc/runtime \
    -c src/runtime/pgy_runtime_lib.c -o "$WORK/runtime.o" \
    >"$WORK/runtime.out" 2>"$WORK/runtime.err" ||
    { cat "$WORK/runtime.err" >&2; echo "[$LABEL] runtime build failed; evidence=$WORK" >&2; exit 1; }

failures=0
fail_case() { echo "[$LABEL] $*" >&2; failures=$((failures + 1)); }
for entry in "${CASES[@]}"; do
    IFS='|' read -r name expected leaks <<<"$entry"
    printf '%s' "$expected" >"$WORK/$name.expected"
    for backend in c llvm; do
        ext=c; [[ "$backend" == c ]] || ext=ll
        stem="$WORK/$name.$backend"
        if ! timeout 60s "$PGY" --native-pipeline "$WORK/$name.pgy" "--emit-$backend" \
            -o "$stem.$ext" >"$stem.emit.out" 2>"$stem.emit.err"; then
            cat "$stem.emit.out" "$stem.emit.err" >&2
            fail_case "$name ($backend): safe program refused"
            continue
        fi
        if [[ "$backend" == c ]]; then
            built=0
            timeout 60s gcc -O0 -g -fsanitize=address -Isrc -Isrc/runtime -pthread \
                "$stem.$ext" -lm -o "$stem.exe" >"$stem.cc.out" 2>&1 || built=$?
        else
            built=0
            timeout 60s clang -O0 -g -fsanitize=address -pthread "$stem.$ext" \
                "$WORK/runtime.o" -lm -o "$stem.exe" >"$stem.cc.out" 2>&1 || built=$?
        fi
        if [[ "$built" != 0 ]]; then
            cat "$stem.cc.out" >&2
            fail_case "$name ($backend): emitted program did not build"
            continue
        fi
        status=0
        ASAN_OPTIONS="detect_leaks=$leaks:halt_on_error=1" LSAN_OPTIONS=exitcode=23 \
            timeout 20s "$stem.exe" >"$stem.run.out" 2>"$stem.run.err" || status=$?
        if [[ "$status" != 0 ]]; then
            head -20 "$stem.run.err" >&2
            fail_case "$name ($backend): exit $status under ASan (leak check $leaks)"
            continue
        fi
        tr -d '\r' <"$stem.run.out" >"$stem.run.normalized"
        cmp -s "$WORK/$name.expected" "$stem.run.normalized" ||
            fail_case "$name ($backend): printed '$(cat "$stem.run.normalized")', expected '$expected'"
    done
done
if [[ "$failures" != 0 ]]; then
    echo "[$LABEL] FAIL: $failures checks; evidence=$WORK" >&2
    exit 1
fi
echo "[$LABEL] PASS: ${#CASES[@]} programs on C and LLVM run clean under ASan; evidence=$WORK"
