#!/usr/bin/env bash
# Explicit type arguments of a contextual constructor (MapNew<String, Int>(),
# ListNew<Int>(), QueueNew<Int>(), SetNew<String>()) name the type the call
# builds. The self-hosted front end looked such a call up as a user generic
# function and refused it as undefined_function. It now holds the arguments
# to the declared type (ast_contextual_builtin_type_owner.pgy):
#   - a let whose declared type the arguments name compiles and prints the
#     same output on native C/LLVM and default C/LLVM (native refuses these
#     constructors in a return, an assignment or a struct field, with or
#     without arguments);
#   - a let or an argument whose declared type the arguments contradict is
#     refused on the default route with let_type_mismatch or
#     call_arg_type_mismatch naming the type the arguments build, and an
#     argument count that is not the type's is refused.
# Native drops explicit arguments of these builtins and takes the declared
# type, so it admits the contradicting programs; they run on the default legs
# only.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
pgy_prepend_windows_runtime_paths

LABEL="contextual-constructor-type-argument"
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
WORK_REL=".tmp/self_hosted/contextual_constructor_type_argument"
WORK_DIR="$ROOT_DIR/$WORK_REL"

fail() { echo "[$LABEL] $*" >&2; exit 1; }
pgy_require_runnable_binary_here "$LABEL" "$PGY" || exit 1
pgy_require_runnable_binary_here "$LABEL" "$DRIVER" || exit 1

rm -rf "$WORK_DIR"
mkdir -p "$WORK_DIR"

cat > "$WORK_DIR/map_lets.pgy" <<'PGY'
func Main() -> Void {
    var map: HashMap<String, Int> = MapNew<String, Int>();
    MapSet(map, "a", 3);
    Log(MapGet(map, "a"));
    var flags: HashMap<Int, Bool> = MapNew<Int, Bool>();
    MapSet(flags, 4, true);
    MapSet(flags, 5, false);
    Log(MapSize(flags));
}
PGY
cat > "$WORK_DIR/sequence_lets.pgy" <<'PGY'
func Main() -> Void {
    var rows: List<Int> = ListNew<Int>();
    ListPush(rows, 4);
    ListPush(rows, 5);
    Log(ListGet(rows, 1));
    var pending: Queue<Int> = QueueNew<Int>();
    QueuePush(pending, 6);
    Log(QueueSize(pending));
    var seen: Set<String> = SetNew<String>();
    SetAdd(seen, "x");
    SetAdd(seen, "x");
    Log(SetSize(seen));
}
PGY
cat > "$WORK_DIR/contradicting_let.pgy" <<'PGY'
func Main() -> Void {
    var map: HashMap<String, Int> = MapNew<Int, Bool>();
    MapSet(map, "key", 1);
    Log(MapSize(map));
}
PGY
cat > "$WORK_DIR/contradicting_argument.pgy" <<'PGY'
func Count(map: HashMap<String, Int>) -> Int { return MapSize(map); }
func Main() -> Void { Log(Count(MapNew<Int, Int>())); }
PGY
cat > "$WORK_DIR/contradicting_list.pgy" <<'PGY'
func Main() -> Void {
    var rows: List<Int> = ListNew<String>();
    ListPush(rows, 4);
    Log(ListGet(rows, 0));
}
PGY
cat > "$WORK_DIR/miscounted_let.pgy" <<'PGY'
func Main() -> Void {
    var map: HashMap<String, Int> = MapNew<String>();
    MapSet(map, "key", 7);
    Log(MapSize(map));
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

# refused NAME CODE [FACT]: refused on default C and LLVM with CODE (and
# FACT), with no artifact.
refused() {
    local name="$1" code="$2" fact="${3:-}" leg log out_rel
    for leg in default-c default-llvm; do
        flags_for "$leg"
        out_rel="$WORK_REL/$name-$leg.exe"
        log="$WORK_DIR/$name-$leg.log"
        if (cd "$ROOT_DIR" && env -u PGY_NATIVE_PIPELINE PGY_SELF_DRIVER_BIN="$DRIVER" \
            "$PGY" "$WORK_REL/$name.pgy" "${flags[@]}" -o "$out_rel") >"$log" 2>&1; then
            fail "$leg accepted $name"
        fi
        [[ ! -e "$ROOT_DIR/$out_rel" ]] || fail "$leg published an artifact for $name"
        tr -d '\r' <"$log" | grep -Fxq "Code: $code" ||
            { cat "$log" >&2; fail "$leg refused $name without code $code"; }
        [[ -z "$fact" ]] || tr -d '\r' <"$log" | grep -Fxq -- "$fact" ||
            { cat "$log" >&2; fail "$leg refused $name without fact $fact"; }
    done
}

# admitted NAME EXPECTED_OUTPUT [LEG...]: compiles and prints
# EXPECTED_OUTPUT on each LEG, all four by default.
admitted() {
    local name="$1" expected="$2" leg out_rel
    local legs=("${@:3}")
    [[ ${#legs[@]} -gt 0 ]] || legs=("${LEGS[@]}")
    printf '%s\n' "$expected" >"$WORK_DIR/$name.expected"
    for leg in "${legs[@]}"; do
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

admitted map_lets $'3\n2'
# The general LLVM emitter has no value type plan for a List or Queue local,
# with explicit type arguments or without them.
admitted sequence_lets $'5\n1\n1' native-c native-llvm default-c
refused contradicting_let let_type_mismatch "- actual: HashMap<Int, Bool>"
refused contradicting_argument call_arg_type_mismatch "- actual: HashMap<Int, Int>"
refused contradicting_list let_type_mismatch "- actual: List<String>"
refused miscounted_let initializer_type_unresolved

echo "[$LABEL] 2 programs admitted on native C/LLVM and default C (1 also on default LLVM), 4 contradicting or miscounted programs refused on default C/LLVM: PASS"
