#!/usr/bin/env bash
# Malformed admitted Intent program MIR must fail closed on both general MIR
# backends: exit 1, a CODEGEN/MIR-LOWER diagnostic, and no artifact.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
pgy_prepend_windows_runtime_paths
export PATH

LABEL="self-host-intent-program-mir-refusal"
PGY="$(pgy_select_optional_exe_binary "${PGY_BIN:-$ROOT_DIR/bin/pgy}")"
DRIVER="$(pgy_select_optional_exe_binary "${PGY_SELF_DRIVER_BIN:-$ROOT_DIR/bin/pgy-self-driver}")"
PYTHON_BIN="${PYTHON_BIN:-python3}"
MUTATIONS="$ROOT_DIR/tests/self_hosted/parity/intent/intent_program_mir_mutations.py"
WORK_BASE="$ROOT_DIR/.tmp/self_hosted/intent_program_mir_refusal"

fail() { echo "[$LABEL] $*" >&2; exit 1; }
pgy_require_runnable_binary_here "$LABEL" "$PGY" || exit 1
pgy_require_runnable_binary_here "$LABEL" "$DRIVER" || exit 1
command -v "$PYTHON_BIN" >/dev/null 2>&1 || fail "missing Python"
mkdir -p "$WORK_BASE"
WORK_DIR="$(mktemp -d "$WORK_BASE/run.XXXXXX")"
WORK_REL="${WORK_DIR#"$ROOT_DIR"/}"
echo "[$LABEL] evidence: $WORK_DIR"
suffix=""
[[ "$PGY" != *.exe ]] || suffix=".exe"

(cd "$ROOT_DIR" && "$PYTHON_BIN" tests/self_hosted/parity/intent/intent_step_participants.py "$PGY" "$DRIVER" "$WORK_REL")
LEGACY_SOURCE="tests/self_hosted/parity/fixture/direct_mir_legacy_intent_program_llvm.pgy"
for family in legacy composite nested guard schedule fresh; do
    case "$family" in
        fresh) source_rel="tests/self_hosted/parity/fixture/intent_fresh_participant.pgy" ;;
        schedule) source_rel="tests/self_hosted/parity/fixture/intent_step_schedule.pgy" ;;
        guard) source_rel="tests/self_hosted/parity/fixture/intent_guard_order.pgy" ;;
        legacy) source_rel="$LEGACY_SOURCE" ;;
        composite) source_rel="examples/composite_intent_orchestration/main.pgy" ;;
        nested) source_rel="tests/self_hosted/parity/fixture/intent_priority_nested_observability.pgy" ;;
    esac
    (cd "$ROOT_DIR" && "$DRIVER" --emit-mir-json-verified "$source_rel" \
        -o "$WORK_REL/$family.mir.json") >"$WORK_DIR/$family.mir.out" \
        2>"$WORK_DIR/$family.mir.err" || fail "$family self MIR production failed"
    # The unmutated MIR is admitted on both backends, so each refusal below
    # is caused by its mutation.
    for backend in c llvm; do
        (cd "$ROOT_DIR" && "$DRIVER" --mir-json-backend=$backend \
            "$WORK_REL/$family.mir.json" -o "$WORK_REL/$family.$backend") \
            >"$WORK_DIR/$family.$backend.out" 2>"$WORK_DIR/$family.$backend.err" ||
            fail "$family baseline was refused by $backend"
        [[ -s "$WORK_DIR/$family.$backend" ]] || fail "$family $backend baseline has no artifact"
    done
    mkdir -p "$WORK_DIR/self-$family"
    "$PYTHON_BIN" "$MUTATIONS" "$family" "$WORK_DIR/$family.mir.json" \
        "$WORK_DIR/self-$family" || fail "$family mutation anchors drifted"
done

checks=0
for mutation_file in "$WORK_DIR"/self-*/*.mir.json; do
    mutation_rel="${mutation_file#"$ROOT_DIR"/}"
    stem="${mutation_file%.mir.json}"
    for backend in c llvm; do
        output="$stem.$backend"
        [[ ! -e "$output" ]] || fail "negative artifact path already exists: $output"
        set +e
        (cd "$ROOT_DIR" && "$DRIVER" --mir-json-backend=$backend "$mutation_rel" \
            -o "${output#"$ROOT_DIR"/}") >"$output.out" 2>"$output.err"
        rc=$?
        set -e
        [[ "$rc" -eq 1 && ! -e "$output" ]] ||
            fail "${mutation_rel#"$WORK_REL"/} on $backend: exit $rc or published an artifact"
        grep -Eq '^(CODEGEN|MIR-LOWER) ERROR:' "$output.out" "$output.err" ||
            fail "${mutation_rel#"$WORK_REL"/} on $backend lost its diagnostic"
        checks=$((checks + 1))
    done
done

# The native producer's binder and block-role owners are checked by the
# native-compiled binder probe, not by code emission.
(cd "$ROOT_DIR" && "$PGY" --native-pipeline --mir-json "$LEGACY_SOURCE") \
    >"$WORK_DIR/native.mir.json" 2>"$WORK_DIR/native.mir.err" ||
    fail "native MIR production failed"
(cd "$ROOT_DIR" && "$PGY" --native-pipeline --backend=c \
    tests/self_hosted/parity/fixture/intent_binding_identity_probe.pgy \
    -o "$WORK_REL/binder-probe$suffix") \
    >"$WORK_DIR/binder-probe.compile.out" 2>"$WORK_DIR/binder-probe.compile.err" ||
    fail "binder owner probe compilation failed"
mkdir -p "$WORK_DIR/native-legacy"
"$PYTHON_BIN" "$MUTATIONS" legacy "$WORK_DIR/native.mir.json" \
    "$WORK_DIR/native-legacy" || fail "native binder wire assertions failed"
(cd "$ROOT_DIR" && "$WORK_DIR/binder-probe$suffix" "$WORK_REL/native.mir.json") \
    >"$WORK_DIR/binder-probe.out" 2>"$WORK_DIR/binder-probe.err" ||
    fail "native binder owner baseline failed"
grep -Fq 'Intent binder identity verified: 2' "$WORK_DIR/binder-probe.out" ||
    fail "native binder projection lost source identities"
for mutation in missing-binding-id zero-binding-id string-binding-id \
    duplicate-binding-id crossed-mirror-id missing-mirror-id \
    orphan-binding-mirror nonbinding-identity duplicate-binding-key \
    missing-block-role mistyped-block-role unknown-block-role \
    duplicate-root-block-role crossed-cleanup-block-role \
    cyclic-body-block-role nonintent-block-role duplicate-block-role-key; do
    stem="$WORK_DIR/native-legacy/$mutation"
    set +e
    (cd "$ROOT_DIR" && "$WORK_DIR/binder-probe$suffix" \
        "$WORK_REL/native-legacy/$mutation.mir.json") >"$stem.out" 2>"$stem.err"
    rc=$?
    set -e
    [[ "$rc" -eq 1 ]] || fail "native/$mutation: binder probe exit $rc"
    grep -Eq '^CODEGEN ERROR: (MIR (Intent |intent |nonbinding carrier)|binder probe routine index)' \
        "$stem.out" "$stem.err" || fail "native/$mutation lost its owned diagnostic"
    checks=$((checks + 1))
done

echo "[$LABEL] six admitted baselines on C and LLVM + $checks refusal checks: PASS"
