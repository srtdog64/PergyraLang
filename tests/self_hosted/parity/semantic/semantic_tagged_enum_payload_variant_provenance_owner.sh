#!/usr/bin/env bash
# Payload reads require source-semantic proof of the receiver's active enum
# variant.  The proof is consumed before MIR or backend artifact publication.

set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
pgy_prepend_windows_runtime_paths

LABEL="self-host-semantic-enum-payload-variant-provenance"
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
SELF_DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
WORK_REL=".tmp/self_hosted/semantic_enum_payload_variant_provenance"
WORK_DIR="$ROOT_DIR/$WORK_REL"
VARIANT_OWNER="$ROOT_DIR/src/self_hosted/semantic/ast_enum_payload_variant_provenance_verdict_owner.pgy"
IDENTITY_OWNER="$ROOT_DIR/src/self_hosted/semantic/ast_local_binding_identity_owner.pgy"

fail() { echo "[$LABEL] $*" >&2; exit 1; }
require_text() { grep -Fq -- "$2" "$1" || fail "missing ${1#"$ROOT_DIR/"}: $2"; }

pgy_require_runnable_binary_here "$LABEL:pgy" "$PGY" || exit 1
pgy_require_runnable_binary_here "$LABEL:self-driver" "$SELF_DRIVER" || exit 1
mkdir -p "$WORK_DIR"
rm -f "$WORK_DIR"/*

variant_lines="$(python3 "$ROOT_DIR/scripts/source_size_count.py" "$VARIANT_OWNER")" || fail "source-size measurement failed: $VARIANT_OWNER"
[[ "$variant_lines" -le 1450 ]] ||
    fail "variant provenance owner exceeded its cohesive flow cap"
identity_lines="$(python3 "$ROOT_DIR/scripts/source_size_count.py" "$IDENTITY_OWNER")" || fail "source-size measurement failed: $IDENTITY_OWNER"
[[ "$identity_lines" -le 160 ]] ||
    fail "local identity owner exceeded its component cap"

positives=(
    enum_payload_variant_same
    enum_payload_variant_reassignment_latest
    enum_payload_variant_branch_consensus
    enum_payload_variant_nested_branch_consensus
    enum_payload_variant_runtime_branch_consensus
    enum_payload_variant_match_refined
    enum_payload_variant_direct_constructor
)
negatives=(
    enum_payload_variant_wrong_same_payload
    enum_payload_variant_wrong_distinct_payload
    enum_payload_variant_reassignment_stale
    enum_payload_variant_branch_conflict
    enum_payload_variant_match_cross_arm
    enum_payload_variant_function_return_unproven
    enum_payload_variant_member_unproven
    enum_payload_variant_inout_stale
    enum_payload_variant_loop_continue_stale
    enum_payload_variant_nested_match_binding_unproven
    enum_payload_variant_loop_inout_stale
    enum_payload_variant_assignment_rhs_inout_stale
    enum_payload_variant_if_condition_inout_stale
    enum_payload_variant_if_header_inout_stale
    enum_payload_variant_member_inout_stale
    enum_payload_variant_forward_inout_stale
    enum_payload_variant_generic_receiver_unproven
    enum_payload_variant_match_binding_shadow_unproven
    enum_payload_variant_while_condition_backedge
    enum_payload_variant_same_surface_inout_stale
    enum_payload_variant_for_binding_unproven
)

expected_runtime() {
    case "$1" in
        enum_payload_variant_same) printf '%s\n' 11 ;;
        enum_payload_variant_reassignment_latest) printf '%s\n' 22 ;;
        enum_payload_variant_branch_consensus) printf '%s\n' 31 ;;
        enum_payload_variant_nested_branch_consensus) printf '%s\n' 63 ;;
        enum_payload_variant_runtime_branch_consensus) printf '%s\n' 1 31 1 32 ;;
        enum_payload_variant_match_refined) printf '%s\n' 41 ;;
        enum_payload_variant_direct_constructor) printf '%s\n' 58 ;;
        *) return 1 ;;
    esac
}

for stem in "${positives[@]}"; do
    source_rel="tests/self_hosted/parity/fixture/$stem.pgy"
    (cd "$ROOT_DIR" && "$SELF_DRIVER" --emit-mir-json-verified "$source_rel") \
        >"$WORK_DIR/$stem.mir.json" 2>"$WORK_DIR/$stem.direct.err" ||
        fail "$stem did not reach verified MIR"
    [[ -s "$WORK_DIR/$stem.mir.json" && ! -s "$WORK_DIR/$stem.direct.err" ]] ||
        fail "$stem changed the verified-MIR output channels"
    grep -Fq '"schema":"pgy.mir.v1"' "$WORK_DIR/$stem.mir.json" ||
        fail "$stem did not publish canonical MIR"

    suffix=""
    [[ "$PGY" == *.exe ]] && suffix=".exe"
    output_rel="$WORK_REL/$stem$suffix"
    (cd "$ROOT_DIR" && env -u PGY_NATIVE_PIPELINE \
        PGY_SELF_DRIVER_BIN="$SELF_DRIVER" PGY_DEBUG_PIPELINE_TIMING=1 \
        "$PGY" "$source_rel" --backend=c -o "$output_rel") \
        >"$WORK_DIR/$stem.compile.out" 2>"$WORK_DIR/$stem.compile.err" ||
        { head -c 8192 "$WORK_DIR/$stem.compile.out" >&2 || true;
          head -c 8192 "$WORK_DIR/$stem.compile.err" >&2 || true;
          fail "$stem public C compilation failed"; }
    ! grep -Fq '[pipeline timing]' "$WORK_DIR/$stem.compile.out" \
        "$WORK_DIR/$stem.compile.err" || fail "$stem retried native"
    "$WORK_DIR/$stem$suffix" | tr -d '\r' >"$WORK_DIR/$stem.run"
    expected_runtime "$stem" >"$WORK_DIR/$stem.expected"
    cmp -s "$WORK_DIR/$stem.expected" "$WORK_DIR/$stem.run" ||
        fail "$stem runtime output drifted"
    if [[ "$stem" == enum_payload_variant_branch_consensus ||
          "$stem" == enum_payload_variant_nested_branch_consensus ||
          "$stem" == enum_payload_variant_runtime_branch_consensus ]]; then
        llvm_rel="$WORK_REL/$stem-llvm$suffix"
        (cd "$ROOT_DIR" && env -u PGY_NATIVE_PIPELINE \
            PGY_SELF_DRIVER_BIN="$SELF_DRIVER" PGY_DEBUG_PIPELINE_TIMING=1 \
            "$PGY" "$source_rel" --backend=llvm -o "$llvm_rel") \
            >"$WORK_DIR/$stem.llvm.out" 2>"$WORK_DIR/$stem.llvm.err" || {
                head -c 8192 "$WORK_DIR/$stem.llvm.err" >&2 || true
                fail "$stem public LLVM compilation failed"
            }
        ! grep -Fq '[pipeline timing]' "$WORK_DIR/$stem.llvm.out" \
            "$WORK_DIR/$stem.llvm.err" || fail "$stem LLVM retried native"
        "$ROOT_DIR/$llvm_rel" | tr -d '\r' >"$WORK_DIR/$stem.llvm.run"
        cmp -s "$WORK_DIR/$stem.expected" "$WORK_DIR/$stem.llvm.run" ||
            fail "$stem LLVM runtime output drifted"
    fi
    if [[ "$stem" == enum_payload_variant_branch_consensus ]]; then
        python3 - "$WORK_DIR/$stem.mir.json" "$WORK_DIR/folded-wrong-member.mir.json" "$ROOT_DIR" <<'FOLDED_MUTATION'
import json
from pathlib import Path
import runpy
import sys
source, output, root = map(Path, sys.argv[1:])
graph_digest = runpy.run_path(str(root / "tests/self_hosted/parity/direct_mir/direct_mir_general_emitter_builtin_rows_mutations.py"))["graph_digest"]
data = json.loads(source.read_text(encoding="utf-8"))
rows = [r for routine in data["routines"] for block in routine["blocks"] for r in block["instructions"]]
assert not any(r.get("kind") == "phi" and r.get("name") == "value" for r in rows)
target = next(r for r in rows if r.get("expr0") == "Log(value.Aster._0)")
graph = target["expr0_graph"]
assert graph_digest(graph) == graph["digest"]
assert sum(n.get("text") == "Aster" for n in graph["nodes"]) == 1
for node in graph["nodes"]:
    node["text"] = node["text"].replace("Aster", "Brume")
target["expr0"] = "Log(value.Brume._0)"
graph["digest"] = graph_digest(graph)
output.write_text(json.dumps(data, separators=(",", ":")) + "\n", encoding="utf-8")
FOLDED_MUTATION
        for backend in c llvm; do
            artifact="$WORK_REL/rejected-folded-member.$backend"
            rm -f "$ROOT_DIR/$artifact"
            if (cd "$ROOT_DIR" && "$SELF_DRIVER" "--mir-json-backend=$backend" \
                "$WORK_REL/folded-wrong-member.mir.json" -o "$artifact") \
                >"$ROOT_DIR/$artifact.out" 2>"$ROOT_DIR/$artifact.err"; then
                fail "$backend accepted folded wrong variant"
            fi
            [[ ! -e "$ROOT_DIR/$artifact" ]] || fail "$backend published folded wrong variant"
            grep -Fq 'program_readiness=24 failed=program-extension' "$ROOT_DIR/$artifact.out" "$ROOT_DIR/$artifact.err" ||
                fail "$backend folded mutation did not reach payload variant plan readiness"
        done
    fi
    if [[ "$stem" == enum_payload_variant_runtime_branch_consensus ]]; then
        python3 - "$WORK_DIR/$stem.mir.json" "$WORK_DIR" "$ROOT_DIR" <<'BRANCH_MUTATIONS'
import copy
import json
from pathlib import Path
import runpy
import sys
source, work, root = map(Path, sys.argv[1:])
graph_digest = runpy.run_path(str(root / "tests/self_hosted/parity/direct_mir/direct_mir_general_emitter_builtin_rows_mutations.py"))["graph_digest"]
data = json.loads(source.read_text(encoding="utf-8"))
def rows(d):
    routines = [r for r in d["routines"] if r.get("name") == "InspectRuntimeBranch"]
    assert len(routines) == 1, "missing dynamic branch routine"
    return [r for block in routines[0]["blocks"] for r in block["instructions"]]

def target_nodes(row, names):
    return [(lane, row[lane + "_graph"], n)
            for lane in ("expr0", "expr1")
            if row.get(lane + "_graph")
            for n in row[lane + "_graph"]["nodes"]
            if n.get("call_target_name") in names
            and n.get("call_target_kind") in ("direct", "namespace")]

def constructor_nodes(row, enum, name):
    return target_nodes(row, (name, enum["name"] + "_" + name))

def initial_definition_row(row, enum):
    # Def names are opcodes; the declaration's local binding is arg0.
    # Only phi names carry the merge binding itself (routine_if_owner).
    return (row.get("kind") == "def" and row.get("source_type") == "AST_LET_DECL"
            and row.get("name") == "mutable-def" and row.get("arg0") == "value"
            and row.get("abi_type_name") == enum["name"])

def initial_failure_evidence(instructions, enum):
    # Only bounded numeric shape/identity comparisons from this tiny fixture.
    # Do not print source text, arbitrary names, values or raw graph rows.
    counts = dict(rows=len(instructions), scanned_rows=min(64, len(instructions)),
                  value_rows=0, value_defs=0, value_assigns=0, value_phis=0,
                  graph_nodes=0, graph_truncated=0, brume_targets=0,
                  value_def_brume_targets=0, target_kind_matches=0,
                  target_id_matches=0, exact_value_def_targets=0)
    for row in instructions[:64]:
        named = (row.get("arg0") == "value" or
                 (row.get("kind") == "phi" and row.get("name") == "value"))
        definition = initial_definition_row(row, enum)
        counts["value_rows"] += int(named)
        counts["value_defs"] += int(named and row.get("kind") == "def")
        counts["value_assigns"] += int(named and row.get("source_type") == "AST_ASSIGNMENT")
        counts["value_phis"] += int(named and row.get("kind") == "phi")
        for lane in ("expr0", "expr1"):
            graph = row.get(lane + "_graph")
            if not graph:
                continue
            nodes = graph["nodes"]
            counts["graph_nodes"] += min(128, len(nodes))
            counts["graph_truncated"] += int(len(nodes) > 128)
            for node in nodes[:128]:
                named_target = node.get("call_target_name") in ("Brume", enum["name"] + "_Brume")
                if not named_target:
                    continue
                kind_ok = node.get("call_target_kind") in ("direct", "namespace")
                id_ok = node.get("call_target_syntax_id") == enum["source_syntax_id"] > 0
                counts["brume_targets"] += 1
                counts["value_def_brume_targets"] += int(definition)
                counts["target_kind_matches"] += int(kind_ok)
                counts["target_id_matches"] += int(id_ok)
                counts["exact_value_def_targets"] += int(definition and kind_ok and id_ok)
    print("[enum-payload-variant] initial constructor evidence " +
          json.dumps(counts, separators=(",", ":")), file=sys.stderr)

def constructor(row, enum, name):
    found = constructor_nodes(row, enum, name)
    assert len(found) == 1, "missing unique constructor graph"
    lane, graph, call = found[0]
    assert graph_digest(graph) == graph["digest"]
    assert call["call_target_syntax_id"] == enum["source_syntax_id"] > 0
    return lane, graph, call

def observable_initial(mutant, instructions, phi):
    enums = [d for d in mutant["decls"] if d.get("name") == "VexaTag"]
    assert len(enums) == 1
    enum = enums[0]
    variants = {v["name"]: v for v in enum["variants"]}
    assert len(enum["variants"]) == 2 and set(variants) == {"Aster", "Brume"}
    assert variants["Aster"]["param_count"] == variants["Brume"]["param_count"] == 1
    assert variants["Aster"]["param_types"] == variants["Brume"]["param_types"] == ["Int"]
    initial = [r for r in instructions if initial_definition_row(r, enum)
               and constructor_nodes(r, enum, "Brume")]
    if len(initial) != 1:
        initial_failure_evidence(instructions, enum)
        raise AssertionError("missing unique observable initial Brume definition")
    initial = initial[0]
    lane, _, call = constructor(initial, enum, "Brume")
    assert lane == "expr0", "initial constructor is not the declaration initializer"
    assert initial["result"] and sum(r.get("result") == initial["result"]
                                    for r in instructions) == 1
    assert initial["result"] not in phi["uses"] and initial["result"] != phi["result"]
    if "local_ref" in initial or "local_ref" in phi:
        assert initial.get("local_ref") and initial["local_ref"] == phi.get("local_ref")
    observers = [r for r in mutant["routines"] if r.get("name") == "ObserveInitial"]
    assert len(observers) == 1 and observers[0]["source_syntax_id"] > 0
    observations = [(r, graph, node) for r in instructions
                    for _, graph, node in target_nodes(r, ("ObserveInitial",))]
    assert len(observations) == 1, "whole enum observation call is missing"
    observation, graph, node = observations[0]
    assert graph_digest(graph) == graph["digest"]
    assert node["call_target_syntax_id"] == observers[0]["source_syntax_id"]
    assert initial["result"] in observation["uses"]
    assert instructions.index(initial) < instructions.index(observation) < instructions.index(phi)
    return enum, initial, call
for mode in ("missing", "duplicate", "cycle", "stale", "wrong-member", "mixed-predecessor"):
    mutant = copy.deepcopy(data)
    instructions = rows(mutant)
    phis = [r for r in instructions if r.get("kind") == "phi" and r.get("name") == "value"]
    assert len(phis) == 1 and len(phis[0]["uses"]) == 2
    phi = phis[0]
    if mode == "missing":
        phi["uses"].pop()
    elif mode == "duplicate":
        phi["uses"][1] = phi["uses"][0]
    elif mode == "cycle":
        phi["uses"][0] = phi["result"]
    elif mode == "stale":
        _, initial, _ = observable_initial(mutant, instructions, phi)
        phi["uses"][0] = initial["result"]
    elif mode == "mixed-predecessor":
        enum, _, old_call = observable_initial(mutant, instructions, phi)
        target = [r for r in instructions if r.get("result") == phi["uses"][0]]
        assert len(target) == 1
        target = target[0]
        lane, graph, call = constructor(target, enum, "Aster")
        assert old_call["call_target_kind"] == call["call_target_kind"]
        assert old_call["runtime_call_abi_id"] == call["runtime_call_abi_id"]
        assert sum(n["kind"] == "leaf" and n["text"] == "Aster" for n in graph["nodes"]) == 1
        # Same declaration identity, same payload layout, same SSA result and
        # all predecessor/use edges retained. This alters only the variant.
        call["call_target_name"] = old_call["call_target_name"]
        for node in graph["nodes"]:
            node["text"] = node["text"].replace("Aster", "Brume")
        target[lane] = target[lane].replace("Aster", "Brume")
        graph["digest"] = graph_digest(graph)
    else:
        target = next(r for r in instructions if r.get("expr0") == "Log(value.Aster._0)")
        graph = target["expr0_graph"]
        assert graph_digest(graph) == graph["digest"]
        leaves = [n for n in graph["nodes"] if n.get("text") == "Aster"]
        assert len(leaves) == 1
        for node in graph["nodes"]:
            node["text"] = node["text"].replace("Aster", "Brume")
        target["expr0"] = "Log(value.Brume._0)"
        graph["digest"] = graph_digest(graph)
    assert mutant != data
    (work / ("branch-" + mode + ".mir.json")).write_text(
        json.dumps(mutant, separators=(",", ":")) + "\n", encoding="utf-8")
BRANCH_MUTATIONS
        for mutation in missing duplicate cycle stale wrong-member mixed-predecessor; do
            for backend in c llvm; do
                artifact="$WORK_REL/rejected-branch-$mutation.$backend"
                rm -f "$ROOT_DIR/$artifact"
                if (cd "$ROOT_DIR" && "$SELF_DRIVER" "--mir-json-backend=$backend" \
                    "$WORK_REL/branch-$mutation.mir.json" -o "$artifact") \
                    >"$ROOT_DIR/$artifact.out" 2>"$ROOT_DIR/$artifact.err"; then
                    fail "$backend accepted branch phi mutation $mutation"
                fi
                [[ ! -e "$ROOT_DIR/$artifact" ]] ||
                    fail "$backend published branch phi mutation $mutation"
                if [[ "$mutation" == mixed-predecessor || "$mutation" == wrong-member ]]; then
                    grep -Fq 'program_readiness=24 failed=program-extension'                         "$ROOT_DIR/$artifact.out" "$ROOT_DIR/$artifact.err" ||
                        fail "$backend $mutation did not reach payload variant plan readiness"
                fi
            done
        done
    fi
done

for stem in "${negatives[@]}"; do
    source_rel="tests/self_hosted/parity/fixture/$stem.pgy"
    set +e
    (cd "$ROOT_DIR" && "$SELF_DRIVER" --emit-mir-json-diagnostic-verified \
        "$source_rel") >"$WORK_DIR/$stem.direct.out" \
        2>"$WORK_DIR/$stem.direct.err"
    direct_rc=$?
    set -e
    [[ "$direct_rc" -ne 0 && ! -s "$WORK_DIR/$stem.direct.err" ]] ||
        fail "$stem direct diagnostic did not fail on stdout only"
    grep -Fxq 'pgy.selfhost.public-diagnostic.v1' "$WORK_DIR/$stem.direct.out" ||
        fail "$stem lost the public diagnostic marker"
    tail -n +2 "$WORK_DIR/$stem.direct.out" >"$WORK_DIR/$stem.expected.json"
    for fact in \
        '"severity":"error"' \
        '"stage":"semantic"' \
        '"layer":"type"' \
        '"code":"PGY_SEM_ENUM_VARIANT_UNPROVEN"' \
        '"cause_ir":"semantic:enum_payload:active_variant_unproven"' \
        '"fix_source":"narrow-enum-variant-before-projection"'; do
        require_text "$WORK_DIR/$stem.expected.json" "$fact"
    done

    for mode in mir c llvm; do
        artifact=""
        args=("$source_rel" --error-format=json)
        if [[ "$mode" == mir ]]; then
            args+=(--mir)
        else
            artifact="$WORK_REL/$stem-$mode.bin"
            args+=("--backend=$mode" -o "$artifact")
            rm -f "$ROOT_DIR/$artifact"
        fi
        set +e
        (cd "$ROOT_DIR" && env -u PGY_NATIVE_PIPELINE \
            PGY_SELF_DRIVER_BIN="$SELF_DRIVER" PGY_DEBUG_PIPELINE_TIMING=1 \
            "$PGY" "${args[@]}") >"$WORK_DIR/$stem.$mode.out" \
            2>"$WORK_DIR/$stem.$mode.err"
        rc=$?
        set -e
        [[ "$rc" -ne 0 && ! -s "$WORK_DIR/$stem.$mode.out" ]] ||
            fail "$stem $mode published output for an unproven variant"
        cmp -s "$WORK_DIR/$stem.expected.json" "$WORK_DIR/$stem.$mode.err" ||
            fail "$stem $mode did not relay the exact owned receipt"
        [[ -z "$artifact" || ! -e "$ROOT_DIR/$artifact" ]] ||
            fail "$stem $mode published an invalid artifact"
        ! grep -Fq '[pipeline timing]' "$WORK_DIR/$stem.$mode.err" ||
            fail "$stem $mode retried native"
    done
done

echo "[$LABEL] 6 valid flows and 21 counterexamples, exact MIR/C/LLVM failure: PASS"
