#!/usr/bin/env bash
# A match case guard (`case PATTERN if COND:`) on the general direct-MIR
# route. Native MIR carries the guard as lane 1 of the case branch (expr1 and
# expr1_graph); the route joins it to the pattern test as a short-circuit And
# after the payload bindings. This gate checks that:
# - guarded matches over a payload enum, a payload-free enum, Int (also on an
#   or-pattern) and Option<Int> run as native prints them on
#   --mir-json-backend=c (ASan) and --mir-json-backend=llvm; a route that
#   ignored the guard ran the first arm whose pattern matched;
# - the default --mir-json C route, whose MIR-to-AST rendering has no guard,
#   refuses them or runs them as native prints them;
# - MIR whose guarded case has no guard graph, or whose guard is an Int, is
#   refused on both backends and publishes nothing.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
source "$ROOT_DIR/tests/self_hosted/parity/emitted_c_runtime_header_owner.sh"
source "$ROOT_DIR/tests/self_hosted/parity/linked_runtime_compile_profile_owner.sh"
pgy_selfhost_select_linked_runtime_compile_profile
pgy_prepend_windows_runtime_paths

LABEL="self-host-direct-mir-match-guard"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
CC="${PGY_SELFHOST_CC:-gcc}"
CLANG="${PGY_SELFHOST_CLANG:-clang}"
PYTHON_BIN="${PYTHON_BIN:-$(command -v python3 || command -v python || true)}"
WORK_REL=".tmp/self_hosted/direct_mir_match_guard"
WORK_DIR="$ROOT_DIR/$WORK_REL"

fail() { echo "[$LABEL] $*" >&2; exit 1; }
pgy_require_runnable_binary_here "$LABEL" "$DRIVER" || exit 1
pgy_require_runnable_binary_here "$LABEL" "$PGY" || exit 1
command -v "$CC" >/dev/null 2>&1 || fail "missing C compiler: $CC"
command -v "$CLANG" >/dev/null 2>&1 || fail "missing LLVM compiler: $CLANG"
[[ -n "$PYTHON_BIN" ]] || fail "python is required"

mkdir -p "$WORK_DIR"
rm -rf "${WORK_DIR:?}"/*
runtime_object="$WORK_DIR/pgy-runtime-lib.o"
"$CLANG" "${PGY_SELFHOST_RUNTIME_C_COMPILE_FLAGS[@]}" \
    -I"$ROOT_DIR/src" -I"$ROOT_DIR/src/runtime" \
    -c "$ROOT_DIR/src/runtime/pgy_runtime_lib.c" -o "$runtime_object" \
    >"$WORK_DIR/runtime.out" 2>"$WORK_DIR/runtime.err" || {
        cat "$WORK_DIR/runtime.err" >&2; fail "LLVM runtime object did not compile"; }

project() {
    local name="$1" backend="$2" mir_rel="$3" output_rel="$4"
    (cd "$ROOT_DIR" && "$DRIVER" "--mir-json-backend=$backend" "$mir_rel" -o "$output_rel") \
        >"$WORK_DIR/$name.$backend.out" 2>"$WORK_DIR/$name.$backend.err"
}

refused() {
    local name="$1" what="$2" stage="$3" backend
    for backend in c llvm; do
        if project "$name" "$backend" "$WORK_REL/$name.mir.json" "$WORK_REL/$name.$backend"; then
            fail "$backend admitted $what"
        fi
        [[ ! -e "$ROOT_DIR/$WORK_REL/$name.$backend" ]] || fail "$backend published $what"
        grep -aq "$stage" "$WORK_DIR/$name.$backend.out" "$WORK_DIR/$name.$backend.err" || {
            cat "$WORK_DIR/$name.$backend.out" "$WORK_DIR/$name.$backend.err" >&2
            fail "$backend refused $what without naming $stage"; }
    done
}

# name|source
PROGRAMS=(
    "enum_payload|tests/cases/backend_compare/match_guard_enum_payload/main.pgy"
    "or_pattern|tests/cases/backend_compare/match_guard_or_pattern/main.pgy"
    "option_binding|tests/cases/backend_compare/option_same_binding_guard/main.pgy"
)
for row in "${PROGRAMS[@]}"; do
    IFS='|' read -r name source <<<"$row"
    (cd "$ROOT_DIR" && "$PGY" --native-pipeline --mir-json "$source") \
        >"$WORK_DIR/$name.mir.json" 2>"$WORK_DIR/$name.mir.err" ||
        { cat "$WORK_DIR/$name.mir.err" >&2; fail "$name: native MIR failed"; }
    (cd "$ROOT_DIR" && "$PGY" "$source" --native-pipeline --backend=c -o "$WORK_REL/$name.native.exe") \
        >"$WORK_DIR/$name.native.out" 2>&1 ||
        { cat "$WORK_DIR/$name.native.out" >&2; fail "$name: native compile failed"; }
    "$WORK_DIR/$name.native.exe" | tr -d '\r' >"$WORK_DIR/$name.expected"
    [[ -s "$WORK_DIR/$name.expected" ]] || fail "$name: native printed nothing"
    if (cd "$ROOT_DIR" && "$DRIVER" --mir-json "$WORK_REL/$name.mir.json" -o "$WORK_REL/$name.default.c") \
            >"$WORK_DIR/$name.default.out" 2>&1; then
        "$CC" -x c -std=c11 -fsanitize=address -fno-omit-frame-pointer "-I$ROOT_DIR/src" \
            "-I$ROOT_DIR/src/runtime" -pthread "$ROOT_DIR/$WORK_REL/$name.default.c" -lm \
            -o "$WORK_DIR/$name-default.exe" 2>"$WORK_DIR/$name.default.compile.err" ||
            { cat "$WORK_DIR/$name.default.compile.err" >&2; fail "$name: default C artifact did not compile"; }
        ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 "$WORK_DIR/$name-default.exe" |
            tr -d '\r' >"$WORK_DIR/$name.default.run" || fail "$name: default C run failed"
        cmp -s "$WORK_DIR/$name.expected" "$WORK_DIR/$name.default.run" || {
            diff "$WORK_DIR/$name.expected" "$WORK_DIR/$name.default.run" >&2 || true
            fail "$name: default C output differs from native"; }
    else
        [[ ! -e "$ROOT_DIR/$WORK_REL/$name.default.c" ]] || fail "$name: default C refused but published"
    fi
    for backend in c llvm; do
        project "$name" "$backend" "$WORK_REL/$name.mir.json" "$WORK_REL/$name.$backend" || {
            cat "$WORK_DIR/$name.$backend.out" "$WORK_DIR/$name.$backend.err" >&2
            fail "$name: $backend projection refused"; }
        bin="$WORK_DIR/$name-$backend.exe"
        if [[ "$backend" == c ]]; then
            command=("$CC" -x c -std=c11 -fsanitize=address,undefined -fno-omit-frame-pointer "$ROOT_DIR/$WORK_REL/$name.c")
            if pgy_selfhost_emitted_c_uses_runtime_headers "$ROOT_DIR/$WORK_REL/$name.c"; then
                command+=("-I$ROOT_DIR/src" "-I$ROOT_DIR/src/runtime" -pthread)
            fi
            "${command[@]}" -lm -o "$bin" 2>"$WORK_DIR/$name.c.compile.err" ||
                { cat "$WORK_DIR/$name.c.compile.err" >&2; fail "$name: C artifact did not compile"; }
        else
            "$CLANG" -x ir "$ROOT_DIR/$WORK_REL/$name.llvm" -x none "$runtime_object" -pthread -lm \
                -o "$bin" 2>"$WORK_DIR/$name.llvm.compile.err" ||
                { cat "$WORK_DIR/$name.llvm.compile.err" >&2; fail "$name: LLVM artifact did not compile"; }
        fi
        ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 "$bin" 2>"$WORK_DIR/$name.$backend.run.err" |
            tr -d '\r' >"$WORK_DIR/$name.$backend.run" ||
            { cat "$WORK_DIR/$name.$backend.run.err" >&2; fail "$name: $backend run failed"; }
        cmp -s "$WORK_DIR/$name.expected" "$WORK_DIR/$name.$backend.run" || {
            diff "$WORK_DIR/$name.expected" "$WORK_DIR/$name.$backend.run" >&2 || true
            fail "$name: $backend output differs from native"; }
    done
done

# Forge the guard of `case 2 if strict` in Bucket: drop its graph, or replace
# it with the case's own Int subject graph `n`.
for mutation in guard-absent guard-int; do
    "$PYTHON_BIN" - "$WORK_DIR/enum_payload.mir.json" "$mutation" "$WORK_DIR/$mutation.mir.json" <<'PY'
import json, sys
document = json.load(open(sys.argv[1], encoding="utf-8"))
mutation = sys.argv[2]

def case(routine_name, ast):
    rows = [i for r in document["routines"] if r["name"] == routine_name
            for b in r["blocks"] for i in b["instructions"] if i.get("ast") == ast]
    if len(rows) != 1:
        raise SystemExit(f"{routine_name} has no single `{ast}`")
    return rows[0]

target = case("Bucket", "case 2 if strict")
if not target.get("expr1_graph"):
    raise SystemExit("native MIR carries no guard graph for `case 2 if strict`")
if mutation == "guard-absent":
    del target["expr1_graph"]
else:
    target["expr1_graph"] = target["expr0_graph"]
json.dump(document, open(sys.argv[3], "w", encoding="utf-8"), separators=(",", ":"))
PY
done
refused guard-absent "a guarded case without a guard graph" "stage=match-guard"
refused guard-int "an Int guard" "stage=match-guard"

echo "[$LABEL] PASS: ${#PROGRAMS[@]} guarded-match programs equal to native on C (ASan, UBSan) and LLVM; a missing and an Int guard refused on both backends"
