#!/usr/bin/env bash
# A match payload binding read in a routine whose LocalRef wire is required
# (a collection mutation, a same-spelled local, more than one iteration)
# carries its LocalRef `match:<case InstructionId>:<payload ordinal>`. The
# producer gives each binding of an arm that identity as a local of the arm
# alone, and the general route admits the leaf only by it, inside the arm the
# case instruction opens. Before 2026-12-09 a binding had no LocalRef: the
# route refused every such read once the routine needed LocalRefs (the fixed
# DRV-2 input stopped at `DriverSourceCRequestIdentitySnapshot`). The
# subject the producer binds for a match on a call carries
# `match-synthetic:<match>:0`, and the route admits that let as it admits a
# declaration.
# - Each program runs on native C/LLVM, the default LLVM route and the
#   general emitter's C backend with the same stdout and exit status.
# - A forged MIR that drops a binding leaf's LocalRef, points it at the
#   same-spelled binding of another arm, or names no case instruction is
#   refused at that leaf.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
pgy_prepend_windows_runtime_paths

LABEL="direct-mir-general-route-match-binding-local-ref"
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
WORK_REL=".tmp/self_hosted/direct_mir_general_route_match_binding_local_ref"
WORK_DIR="$ROOT_DIR/$WORK_REL"
CC="${PGY_SELFHOST_CC:-gcc}"
LEGS=(native-c native-llvm default-llvm direct-c)

fail() { echo "[$LABEL] $*" >&2; exit 1; }
pgy_require_runnable_binary_here "$LABEL" "$PGY" || exit 1
pgy_require_runnable_binary_here "$LABEL" "$DRIVER" || exit 1
command -v python3 >/dev/null || fail "python3 is unavailable"

rm -rf "$WORK_DIR"
mkdir -p "$WORK_DIR"

# Two arms bind the same spelling; each declares its own `mode`, so the
# routine's LocalRefs are required.
cat >"$WORK_DIR/same_name_arms.pgy" <<'PGY'
enum Request {
    Plain(Bool),
    Named(String, Bool)
}

func Mode(ref request: Request) -> String {
    match request {
        case Plain(flag):
            var mode: String = "plain";
            if flag { mode = "plain-json"; }
            return mode;
        case Named(name, flag):
            var mode: String = Concat("named-", name);
            if flag { mode = Concat(mode, "-json"); }
            return mode;
    }
}

func Main() -> Void {
    let a: Request = Plain(true);
    let b: Request = Named("x", false);
    let c: Request = Named("y", true);
    Log(Mode(a));
    Log(Mode(b));
    Log(Mode(c));
}
PGY

# Two bindings of one arm feed collection mutations.
cat >"$WORK_DIR/pair_push.pgy" <<'PGY'
enum Shape {
    Pair(Int, Int),
    Single(Int),
    Blank
}

func Collect(ref shape: Shape, base: Int) -> Int {
    var seen: Array<Int> = [base];
    match shape {
        case Pair(left, right):
            ArrayPush(seen, left * 10 + right);
            ArrayPush(seen, right - left);
        case Single(value):
            ArrayPush(seen, value);
        case Blank:
            ArrayPush(seen, 0);
    }
    var total: Int = 0;
    for v in seen { total = total + v; }
    return total * 100 + ArrayLength(seen);
}

func Main() -> Void {
    let p: Shape = Pair(3, 7);
    let s: Shape = Single(5);
    let b: Shape = Blank;
    Log(Collect(p, 1));
    Log(Collect(s, 2));
    Log(Collect(b, 3));
}
PGY

# A binding read in a branch condition inside its arm.
cat >"$WORK_DIR/nested_flat.pgy" <<'PGY'
enum Outer {
    Wrap(Int, Int),
    Bare
}

func Depth(ref outer: Outer) -> Int {
    var trail: Array<Int> = [];
    match outer {
        case Wrap(value, weight):
            ArrayPush(trail, weight);
            if value > 2 {
                ArrayPush(trail, value + weight);
            }
        case Bare:
            ArrayPush(trail, 0);
    }
    var total: Int = 0;
    for t in trail { total = total + t; }
    return total;
}

func Main() -> Void {
    let a: Outer = Wrap(4, 3);
    let b: Outer = Wrap(1, 5);
    let c: Outer = Bare;
    Log(Depth(a));
    Log(Depth(b));
    Log(Depth(c));
}
PGY

# An inner arm reads its own binding and the outer arm's; `extra` is bound
# by an inner arm under each outer arm.
cat >"$WORK_DIR/nested_two.pgy" <<'PGY'
enum Outer {
    Wrap(Int, Int),
    Bare
}

enum Pick {
    Take(Int),
    Skip
}

func Depth(ref outer: Outer, ref pick: Pick) -> Int {
    var trail: Array<Int> = [];
    match outer {
        case Wrap(value, weight):
            ArrayPush(trail, weight);
            match pick {
                case Take(extra):
                    ArrayPush(trail, value * 100 + weight * 10 + extra);
                case Skip:
                    ArrayPush(trail, value);
            }
        case Bare:
            match pick {
                case Take(extra):
                    ArrayPush(trail, extra);
                case Skip:
                    ArrayPush(trail, 0);
            }
    }
    var total: Int = 0;
    for t in trail { total = total + t; }
    return total;
}

func Main() -> Void {
    let a: Outer = Wrap(4, 3);
    let b: Outer = Bare;
    let take: Pick = Take(5);
    let skip: Pick = Skip;
    Log(Depth(a, take));
    Log(Depth(a, skip));
    Log(Depth(b, take));
    Log(Depth(b, skip));
}
PGY

# A match on a call result in a routine that pushes to an Array: the subject
# local is synthesized, and the push makes the routine's LocalRefs required.
cat >"$WORK_DIR/call_subject_push.pgy" <<'PGY'
struct Span {
    start: Int;
    width: Int;
}

func Find(rows: Array<Int>, wanted: Int) -> Option<Span> {
    var i: Int = 0;
    while i < ArrayLength(rows) {
        if rows[i] == wanted { return Some(Span(i, ArrayLength(rows) - i)); }
        i = i + 1;
    }
    return None();
}

func Score(seed: Int) -> Int {
    var rows: Array<Int> = [];
    var i: Int = 0;
    while i < 4 {
        ArrayPush(rows, seed + i);
        i = i + 1;
    }
    var score: Int = 0;
    match Find(rows, seed * 2) {
        case Some(span): score = span.start * 10 + span.width;
        case None: score = -1;
    }
    return score;
}

func Main() -> Int {
    Log(Score(1));
    Log(Score(5));
    return 0;
}
PGY

leg_flags() {
    case "$1" in
        native-c) echo "--native-pipeline --backend=c" ;;
        native-llvm) echo "--native-pipeline --backend=llvm" ;;
        default-llvm) echo "--backend=llvm" ;;
        *) fail "unknown leg $1" ;;
    esac
}

# compile NAME LEG: builds WORK_DIR/NAME-LEG.exe, returns the compiler status.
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

# expect_run NAME STDOUT: every leg prints STDOUT and exits 0.
expect_run() {
    local name="$1" expected_out="$2" leg status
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
}

expect_run same_name_arms $'plain-json\nnamed-x\nnamed-y-json'
expect_run pair_push $'4203\n702\n302'
expect_run nested_flat $'10\n5\n0'
expect_run nested_two $'438\n7\n5\n0'
expect_run call_subject_push $'13\n-1'

# forge MODE OUT: rewrites the LocalRef of the first `flag` leaf of Mode.
forge() {
    python3 - "$WORK_DIR/same_name_arms.mir.json" "$WORK_DIR/$2" "$1" <<'PY'
import json, sys
source, out, mode = sys.argv[1:4]
mir = json.load(open(source))
routine = next(r for r in mir["routines"] if r["name"] == "Mode")
rows = [i for b in routine["blocks"] for i in b["instructions"]]
cases = [i for i in rows if i.get("source_type") == "AST_MATCH_CASE"]
own = "match:%d:0" % cases[0]["id"]
other = "match:%d:1" % cases[1]["id"]
row = next(i for i in rows
           if any(e["ref"] == own for e in i.get("expr0_local_refs", [])))
entry = next(e for e in row["expr0_local_refs"] if e["ref"] == own)
if mode == "drop":
    row["expr0_local_refs"].remove(entry)
elif mode == "other-arm":
    entry["ref"] = other
else:
    entry["ref"] = "match:%d:0" % (max(i["id"] for i in rows) + 7)
json.dump(mir, open(out, "w"))
PY
}

# expect_refused MIR BACKEND: the driver prints the route refusal of the
# binding leaf (a CODEGEN ERROR artifact) instead of a program.
expect_refused() {
    local mir="$1" backend="$2"
    rm -f "$WORK_DIR/refused.out"
    (cd "$ROOT_DIR" && "$DRIVER" --mir-json-backend="$backend" "$WORK_REL/$mir" \
        -o "$WORK_REL/refused.out") >"$WORK_DIR/$mir.$backend.log" 2>&1 || true
    cat "$WORK_DIR/$mir.$backend.log" "$WORK_DIR/refused.out" \
        >"$WORK_DIR/$mir.$backend.all" 2>/dev/null || true
    grep -Fq 'CODEGEN ERROR' "$WORK_DIR/$mir.$backend.all" &&
        grep -Fq 'stage=leaf-operand' "$WORK_DIR/$mir.$backend.all" ||
        { cat "$WORK_DIR/$mir.$backend.all" >&2
          fail "$mir on $backend was not refused at its binding leaf"; }
}

forge drop forged_drop.mir.json
forge other-arm forged_other_arm.mir.json
forge unknown-case forged_unknown_case.mir.json
for backend in c llvm; do
    expect_refused forged_drop.mir.json "$backend"
    expect_refused forged_other_arm.mir.json "$backend"
    expect_refused forged_unknown_case.mir.json "$backend"
done

echo "[$LABEL] 5 programs equal on four legs; 6 forged MIR refused: PASS"
