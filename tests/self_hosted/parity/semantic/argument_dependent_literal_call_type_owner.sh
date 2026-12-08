#!/usr/bin/env bash
# A builtin whose result follows its arguments takes the type of an array
# literal argument: Clone(["one"]) is an Array<String>. The self-hosted front
# end typed such a call through the scalar type owner, which cannot see an
# array literal, so a let, a call argument or a constructor argument holding
# one was refused as initializer_type_unresolved or ast_artifact_invalid.
# The field value type owner now types the arguments
# (ast_expression_graph_field_type_owner.pgy):
#   - Clone of an array literal in a let (declared or not), a call argument
#     and a constructor argument compiles and prints the same output on
#     native C/LLVM and default C/LLVM; default C emits the literal at the
#     type its context expects (expr_semantic_composite_literal_emit_owner);
#   - a Clone whose literal contradicts the parameter or field it fills is
#     refused naming the literal's type, as native refuses it;
#   - an empty literal stays untyped and an in-place sort of a literal stays
#     refused, as native refuses both.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
pgy_prepend_windows_runtime_paths

LABEL="argument-dependent-literal-call-type"
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
WORK_REL=".tmp/self_hosted/argument_dependent_literal_call_type"
WORK_DIR="$ROOT_DIR/$WORK_REL"

fail() { echo "[$LABEL] $*" >&2; exit 1; }
pgy_require_runnable_binary_here "$LABEL" "$PGY" || exit 1
pgy_require_runnable_binary_here "$LABEL" "$DRIVER" || exit 1

rm -rf "$WORK_DIR"
mkdir -p "$WORK_DIR"

cat > "$WORK_DIR/clone_literal_lets.pgy" <<'PGY'
func Main() -> Void {
    let first: Array<String> = Clone(["one"]);
    Log(first[0]);
    let pair = Clone(["one", "two"]);
    Log(pair[1]);
    let values: Array<Int> = Clone([4, 5, 6]);
    Log(values[2]);
}
PGY
cat > "$WORK_DIR/clone_literal_arguments.pgy" <<'PGY'
struct Rows {
    first: Array<String>;
    count: Int;
}

struct Cells {
    values: Array<Int>;
}

func Count(rows: Array<String>) -> Int {
    return ArrayLength(rows);
}

func First(values: Array<Int>) -> Int {
    return values[0];
}

func Main() -> Void {
    Log(Count(Clone(["one", "two"])));
    Log(First(Clone([7, 8])));
    let rows: Rows = Rows(Clone(["two"]), 1);
    Log(rows.first[0]);
    let cells: Cells = Cells(Clone([4, 5]));
    Log(cells.values[1]);
}
PGY
cat > "$WORK_DIR/contradicting_argument.pgy" <<'PGY'
func Head(rows: Array<Int>) -> Int {
    return rows[0];
}

func Main() -> Void {
    Log(Head(Clone(["one"])));
}
PGY
cat > "$WORK_DIR/contradicting_field.pgy" <<'PGY'
struct Rows {
    first: Array<Int>;
    count: Int;
}

func Main() -> Void {
    let rows: Rows = Rows(Clone(["one"]), 1);
    Log(rows.count);
}
PGY
cat > "$WORK_DIR/empty_literal.pgy" <<'PGY'
func Main() -> Void {
    let first: Array<String> = Clone([]);
    Log(ArrayLength(first));
}
PGY
cat > "$WORK_DIR/sorted_literal.pgy" <<'PGY'
func Main() -> Void {
    let sorted: Array<Int> = ArraySort([3, 1, 2]);
    Log(sorted[0]);
}
PGY

LEGS=(native-c native-llvm default-c default-llvm)
flags_for() {
    case "$1" in
        native-c) flags=(--native-pipeline --backend=c) ;;
        native-llvm) flags=(--native-pipeline --backend=llvm) ;;
        default-c) flags=(--backend=c) ;;
        default-llvm) flags=(--backend=llvm) ;;
    esac
}

# refused NAME CODE [FACT]: refused on native C and on default C and LLVM,
# the default legs with CODE (and FACT) unless CODE is empty, and no artifact
# on any leg.
refused() {
    local name="$1" code="$2" fact="${3:-}" leg log out_rel
    for leg in native-c default-c default-llvm; do
        flags_for "$leg"
        out_rel="$WORK_REL/$name-$leg.exe"
        log="$WORK_DIR/$name-$leg.log"
        if (cd "$ROOT_DIR" && env -u PGY_NATIVE_PIPELINE PGY_SELF_DRIVER_BIN="$DRIVER" \
            "$PGY" "$WORK_REL/$name.pgy" "${flags[@]}" -o "$out_rel") >"$log" 2>&1; then
            fail "$leg accepted $name"
        fi
        [[ ! -e "$ROOT_DIR/$out_rel" ]] || fail "$leg published an artifact for $name"
        [[ "$leg" != native-c && -n "$code" ]] || continue
        tr -d '\r' <"$log" | grep -Fxq "Code: $code" ||
            { cat "$log" >&2; fail "$leg refused $name without code $code"; }
        [[ -z "$fact" ]] || tr -d '\r' <"$log" | grep -Fxq -- "$fact" ||
            { cat "$log" >&2; fail "$leg refused $name without fact $fact"; }
    done
}

# admitted NAME EXPECTED_OUTPUT: compiles and prints EXPECTED_OUTPUT on all
# four legs.
admitted() {
    local name="$1" expected="$2" leg out_rel
    printf '%s\n' "$expected" >"$WORK_DIR/$name.expected"
    for leg in "${LEGS[@]}"; do
        flags_for "$leg"
        out_rel="$WORK_REL/$name-$leg.exe"
        (cd "$ROOT_DIR" && env -u PGY_NATIVE_PIPELINE PGY_SELF_DRIVER_BIN="$DRIVER" \
            "$PGY" "$WORK_REL/$name.pgy" "${flags[@]}" -o "$out_rel") \
            >"$WORK_DIR/$name-$leg.log" 2>&1 ||
            { cat "$WORK_DIR/$name-$leg.log" >&2; fail "$leg refused $name"; }
        "$ROOT_DIR/$out_rel" </dev/null 2>&1 | tr -d '\r' >"$WORK_DIR/$name-$leg.out" ||
            fail "$leg $name exited non-zero"
        cmp -s "$WORK_DIR/$name.expected" "$WORK_DIR/$name-$leg.out" ||
            fail "$leg $name printed $(tr '\n' ' ' <"$WORK_DIR/$name-$leg.out")"
    done
}

admitted clone_literal_lets $'one\ntwo\n6'
admitted clone_literal_arguments $'2\n7\ntwo\n5'
refused contradicting_argument call_arg_type_mismatch "- actual: Array<String>"
refused contradicting_field call_arg_type_mismatch "- actual: Array<String>"
refused empty_literal initializer_type_unresolved
# Native refuses an in-place sort of a temporary with a public code; the
# self-host refuses it as ast_artifact_invalid at value_write_permission, so
# only the refusal itself is checked here.
refused sorted_literal ""

echo "[$LABEL] 2 programs admitted on native C/LLVM and default C/LLVM, 4 contradicting, empty or in-place literal programs refused on native C and default C/LLVM: PASS"
