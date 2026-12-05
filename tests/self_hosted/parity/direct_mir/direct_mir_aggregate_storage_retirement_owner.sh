#!/usr/bin/env bash
# Registered private retirement through an owned aggregate formal on the
# direct MIR route. The caller rule needs a fresh aggregate whose every Array
# the callee retires, and no registered aggregate routine retires all of its
# record's Arrays, so no program can run that release. Both backends refuse,
# at storage release lifetime admission and without publishing an artifact,
# a program that carries the registered AST-arena owners, a caller that hands
# over a produced aggregate, and a caller that hands over a fresh aggregate
# the callee only partly retires.
set -euo pipefail
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
pgy_prepend_windows_runtime_paths

LABEL="direct-mir-aggregate-storage-retirement"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
WORK_REL=".tmp/self_hosted/direct_mir_aggregate_storage_retirement"
WORK_DIR="$ROOT_DIR/$WORK_REL"
CALLEE=SelfMirAstArenaTraversalStorageRetireAfterRoutineFacts
REASON="program_readiness=28"

fail() { echo "[$LABEL] $*" >&2; exit 1; }
pgy_require_runnable_binary_here "$LABEL" "$DRIVER" || exit 1
mkdir -p "$WORK_DIR"
rm -rf "${WORK_DIR:?}"/*

OWNER_IMPORT='import "../../../src/self_hosted/mir/ast_arena_storage_lifetime_owner.pgy";'
cat >"$WORK_DIR/carried.pgy" <<PGY
$OWNER_IMPORT

func Main() -> Int {
    let kept: Array<Int> = [4, 5];
    Log(ArrayLength(kept) + 21);
    return 0;
}
PGY
cat >"$WORK_DIR/produced_caller.pgy" <<PGY
$OWNER_IMPORT

func Main() -> Int {
    let artifact: AstTreeArtifact = AstTreeArtifactFromText("");
    Log(ArrayLength(artifact.arena.kinds));
    $CALLEE(artifact);
    return 0;
}
PGY
cat >"$WORK_DIR/partial_fresh_caller.pgy" <<PGY
$OWNER_IMPORT

func Main() -> Int {
    let artifact: AstTreeArtifact = AstTreeArtifact(
        "",
        AstArena([1, 2], [], [], [], [], [], [], [], [], [], [3], [4], [5], [6], [], [], [7], []),
        0,
        AstExpressionGraphRows(true, [], [], [], AstExpressionArena([], [], [], [])),
        AstSourceModuleFacts(true, false, [8], ["m"], AstSourceLocationFacts(true, false, "", [], [], [])),
        0);
    $CALLEE(artifact);
    Log(23);
    return 0;
}
PGY

for name in carried produced_caller partial_fresh_caller; do
    (cd "$ROOT_DIR" && "$DRIVER" --emit-mir-json-verified "$WORK_REL/$name.pgy" -o "$WORK_REL/$name.mir.json") \
        >"$WORK_DIR/$name.producer.log" 2>&1 ||
        { tail -3 "$WORK_DIR/$name.producer.log" >&2; fail "$name: MIR production failed"; }
    for backend in c llvm; do
        output="$WORK_REL/$name.$backend.artifact"
        printf 'preserved:%s:%s\n' "$name" "$backend" >"$ROOT_DIR/$output"
        if (cd "$ROOT_DIR" && "$DRIVER" "--mir-json-backend=$backend" "$WORK_REL/$name.mir.json" -o "$output") \
            >"$WORK_DIR/$name.$backend.log" 2>&1; then
            fail "$backend admitted $name"
        fi
        [[ "$(tr -d '\r\n' <"$ROOT_DIR/$output")" == "preserved:$name:$backend" ]] ||
            fail "$backend replaced the artifact of refused $name"
        grep -Fq "$REASON" "$WORK_DIR/$name.$backend.log" ||
            { tail -3 "$WORK_DIR/$name.$backend.log" >&2; fail "$backend refused $name before storage release lifetime admission"; }
    done
done

echo "[$LABEL] PASS: carried owners, a produced-aggregate caller and a partial fresh caller refused at storage release lifetime admission on C and LLVM"
