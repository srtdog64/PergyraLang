#!/usr/bin/env bash

# Sourced by domain_runtime_zone_sync_execution_owner.sh. The installed
# self-host MIR producer and the installed driver's MIR C/LLVM backends must
# consume the same default identity carriage for Zone and World parameters.

: "${ROOT_DIR:?zone identity direct-MIR gate requires ROOT_DIR}"
: "${BUILD_DIR:?zone identity direct-MIR gate requires BUILD_DIR}"
: "${PGY_BIN:?zone identity direct-MIR gate requires PGY_BIN}"
: "${SELF_DRIVER:?zone identity direct-MIR gate requires SELF_DRIVER}"
: "${CC_BIN:?zone identity direct-MIR gate requires CC_BIN}"

IDENTITY_MIR_DIR="$BUILD_DIR/zone-identity-direct-mir"
IDENTITY_MIR_CLANG="${CLANG_BIN:-clang}"
IDENTITY_MIR_PYTHON="${PYTHON_BIN:-python3}"
mkdir -p "$IDENTITY_MIR_DIR"

run_identity_artifact() {
    local backend="$1" artifact="$2" binary="$3" output="$4"
    if [[ "$backend" == c ]]; then
        "$CC_BIN" -x c -std=c11 -fwrapv -fno-strict-aliasing \
            "${POSIX_FEATURE_FLAGS[@]}" \
            -I "$ROOT_DIR/src" -I "$ROOT_DIR/src/runtime" -pthread \
            "$artifact" -o "$binary"
    else
        "$IDENTITY_MIR_CLANG" -x ir "$artifact" -o "$binary"
    fi
    "$binary" | tr -d '\r' >"$output"
}

run_identity_mir_case() {
    local label="$1"
    local source="$2"
    local type_name="$3"
    local expected="$4"
    local mir="$IDENTITY_MIR_DIR/$label.json"
    local c_file="$IDENTITY_MIR_DIR/$label.c"
    local llvm_file="$IDENTITY_MIR_DIR/$label.ll"
    local c_bin="$IDENTITY_MIR_DIR/$label-c.exe"
    local llvm_bin="$IDENTITY_MIR_DIR/$label-llvm.exe"
    local c_out="$IDENTITY_MIR_DIR/$label-c.out"
    local llvm_out="$IDENTITY_MIR_DIR/$label-llvm.out"
    local expected_out="$IDENTITY_MIR_DIR/$label.expected"
    local value_mutant="$IDENTITY_MIR_DIR/$label-value-carriage.json"
    local mutant_out="$IDENTITY_MIR_DIR/$label-value-carriage.out"
    local mutant_err="$IDENTITY_MIR_DIR/$label-value-carriage.err"

    "$SELF_DRIVER" --emit-mir-json-verified "${source#"$ROOT_DIR/"}" \
        >"$mir"
    grep -Fq "\"type\":\"$type_name\",\"carriage\":\"mutable-identity\",\"resource\":\"none\",\"pass\":\"indirect\"" \
        "$mir"

    "$SELF_DRIVER" --mir-json-backend=c "${mir#"$ROOT_DIR/"}" \
        -o "${c_file#"$ROOT_DIR/"}"
    if grep -Eq 'pgy_identity_cell_[0-9]+ \*[[:space:]]+\*pgy_param_0' "$c_file"; then
        echo "$label default identity regressed to pointer-to-pointer C ABI" >&2
        exit 1
    fi
    grep -Eq 'pgy_identity_cell_[0-9]+ \*[[:space:]]+pgy_param_0' "$c_file"
    run_identity_artifact c "$c_file" "$c_bin" "$c_out"

    "$SELF_DRIVER" --mir-json-backend=llvm "${mir#"$ROOT_DIR/"}" \
        -o "${llvm_file#"$ROOT_DIR/"}"
    grep -Eq 'define internal i64 @pgy\.scalar\.routine\.[0-9]+\(ptr %pgy\.param\.0\)' \
        "$llvm_file"
    run_identity_artifact llvm "$llvm_file" "$llvm_bin" "$llvm_out"

    printf '%s\n' "$expected" >"$expected_out"
    cmp -s "$expected_out" "$c_out"
    cmp -s "$expected_out" "$llvm_out"

    "$IDENTITY_MIR_PYTHON" - "$mir" "$value_mutant" "$type_name" <<'PY'
import json
import pathlib
import sys

source, target, type_name = pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2]), sys.argv[3]
document = json.loads(source.read_text(encoding="utf-8"))
matches = 0
for routine in document["routines"]:
    for parameter in routine["params"]:
        if parameter["type"] == type_name and parameter["carriage"] == "mutable-identity":
            parameter["carriage"] = "value"
            parameter["pass"] = "direct"
            matches += 1
if matches != 1:
    raise SystemExit("expected one default identity parameter")
target.write_text(json.dumps(document, separators=(",", ":")), encoding="utf-8")
PY
    local backend mutant_artifact
    for backend in c llvm; do
        mutant_artifact="$IDENTITY_MIR_DIR/$label-value-carriage.$backend"
        rm -f "$mutant_artifact"
        if "$SELF_DRIVER" --mir-json-backend="$backend" \
            "${value_mutant#"$ROOT_DIR/"}" -o "${mutant_artifact#"$ROOT_DIR/"}" \
            >"$mutant_out" 2>"$mutant_err"; then
            echo "$label value-carriage mutant escaped $backend MIR admission" >&2
            exit 1
        fi
        grep -Fq 'CODEGEN ERROR:' "$mutant_out" "$mutant_err"
        if [[ -e "$mutant_artifact" ]]; then
            echo "$label value-carriage rejection leaked a $backend artifact" >&2
            exit 1
        fi
    done
}

run_identity_mir_case zone \
    "$ROOT_DIR/tests/self_hosted/fixtures/domain_runtime_zone_parameter_identity.pgy" \
    CounterZone 7
run_identity_mir_case world \
    "$ROOT_DIR/tests/self_hosted/fixtures/domain_runtime_world_zone_identity_parameter.pgy" \
    CartWorld 1
PROJECTION_CONSTRUCTOR_SOURCE="$ROOT_DIR/tests/self_hosted/fixtures/domain_runtime_zone_projection_constructor.pgy"
PROJECTION_CONSTRUCTOR_EXPECTED=$'0\nfalse\n0\n10'
run_identity_mir_case zone-projections "$PROJECTION_CONSTRUCTOR_SOURCE" \
    Scope "$PROJECTION_CONSTRUCTOR_EXPECTED"

# Unused topology must not claim any storage in an unrelated general route.
unused_topology_source=tests/self_hosted/fixtures/domain_runtime_zone_unused_topology.pgy
unused_topology_mir="$IDENTITY_MIR_DIR/zone-unused-topology.json"
"$SELF_DRIVER" --emit-mir-json-verified \
    "$unused_topology_source" >"$unused_topology_mir"
printf '2\n' >"$IDENTITY_MIR_DIR/zone-unused-topology.expected"
for backend in c llvm; do
    artifact="$IDENTITY_MIR_DIR/zone-unused-topology.$backend"
    "$SELF_DRIVER" --mir-json-backend="$backend" "${unused_topology_mir#"$ROOT_DIR/"}" \
        -o "${artifact#"$ROOT_DIR/"}"
    run_identity_artifact "$backend" "$artifact" "$artifact.exe" "$artifact.out"
    cmp -s "$IDENTITY_MIR_DIR/zone-unused-topology.expected" "$artifact.out"
done

# Using a zone in that document still requires executable topology evidence.
used_topology_source="$IDENTITY_MIR_DIR/zone-used-topology.pgy"
used_topology_mir="$IDENTITY_MIR_DIR/zone-used-topology.json"
sed 's/    Log(Increment(1));/    let zone_value = PassiveZone(Player(1));\n    Log(Increment(zone_value.player.hp));/' \
    "$unused_topology_source" >"$used_topology_source"
"$SELF_DRIVER" --emit-mir-json-verified "${used_topology_source#"$ROOT_DIR/"}" >"$used_topology_mir"
for backend in c llvm; do
    artifact="$IDENTITY_MIR_DIR/zone-used-topology.$backend"
    rm -f "$artifact"
    if "$SELF_DRIVER" --mir-json-backend="$backend" "${used_topology_mir#"$ROOT_DIR/"}" -o "${artifact#"$ROOT_DIR/"}" \
        >"$artifact.log" 2>&1; then
        echo "$backend published a used zone without executable topology evidence" >&2
        exit 1
    fi
    grep -Fq 'stage=definition-projection' "$artifact.log"
    [[ ! -e "$artifact" ]]
done

# Projection fields belong to the zone topology, so positional arguments
# cannot replace them even when their nominal type matches the slot.
projection_explicit_source="$IDENTITY_MIR_DIR/zone-projection-explicit.pgy"
projection_explicit_mir="$IDENTITY_MIR_DIR/zone-projection-explicit.json"
sed 's/Scope(Worker(10))/Scope(Settings(5, true), Worker(10))/' \
    "$PROJECTION_CONSTRUCTOR_SOURCE" >"$projection_explicit_source"
rm -f "$projection_explicit_mir"
if "$SELF_DRIVER" --emit-mir-json-verified "${projection_explicit_source#"$ROOT_DIR/"}" \
    -o "${projection_explicit_mir#"$ROOT_DIR/"}" \
    >"$IDENTITY_MIR_DIR/projection-explicit.log" 2>&1; then
    echo "zone constructor accepted an explicit projection argument" >&2
    exit 1
fi
grep -Fq 'Code: call_arity_mismatch' "$IDENTITY_MIR_DIR/projection-explicit.log"
[[ ! -e "$projection_explicit_mir" ]]

# The inactive projection reserves space for a String, but cannot supply a
# String value before the owning topology initializes it.
projection_read_source="$IDENTITY_MIR_DIR/zone-projection-read.pgy"
projection_read_mir="$IDENTITY_MIR_DIR/zone-projection-read.json"
sed '/Log(scope.configuration.level);/a\    Log(StringLength(scope.text.title));' \
    "$PROJECTION_CONSTRUCTOR_SOURCE" >"$projection_read_source"
"$SELF_DRIVER" --emit-mir-json-verified "${projection_read_source#"$ROOT_DIR/"}" \
    >"$projection_read_mir"
for backend in c llvm; do
    projection_read_out="$IDENTITY_MIR_DIR/zone-projection-read.$backend"
    rm -f "$projection_read_out"
    if "$SELF_DRIVER" --mir-json-backend="$backend" "${projection_read_mir#"$ROOT_DIR/"}" \
        -o "${projection_read_out#"$ROOT_DIR/"}" \
        >"$IDENTITY_MIR_DIR/projection-read.$backend.log" 2>&1; then
        echo "$backend published a read from an inactive String projection" >&2
        exit 1
    fi
    grep -Fq 'stage=logical-record-member' "$IDENTITY_MIR_DIR/projection-read.$backend.log"
    [[ ! -e "$projection_read_out" ]]
done

run_public_identity_case() {
    local label="$1"
    local source="$2"
    local expected="$3"
    local backend
    for backend in c llvm; do
        local binary="$IDENTITY_MIR_DIR/public-$label-$backend.exe"
        local output="$IDENTITY_MIR_DIR/public-$label-$backend.out"
        (cd "$ROOT_DIR" && "$PGY_BIN" "${source#"$ROOT_DIR/"}" \
            --backend="$backend" -o "${binary#"$ROOT_DIR/"}")
        "$binary" | tr -d '\r' >"$output"
        printf '%s\n' "$expected" >"$IDENTITY_MIR_DIR/public-$label.expected"
        cmp -s "$IDENTITY_MIR_DIR/public-$label.expected" "$output"
    done
}

run_public_identity_case zone \
    "$ROOT_DIR/tests/self_hosted/fixtures/domain_runtime_zone_parameter_identity.pgy" 7
run_public_identity_case world \
    "$ROOT_DIR/tests/self_hosted/fixtures/domain_runtime_world_zone_identity_parameter.pgy" 1
run_public_identity_case zone-projections "$PROJECTION_CONSTRUCTOR_SOURCE" "$PROJECTION_CONSTRUCTOR_EXPECTED"

PGY_SELF_DRIVER_BIN="$SELF_DRIVER" "$IDENTITY_MIR_PYTHON" "$ROOT_DIR/tests/self_hosted/parity/domain/zone_factory_result.py"

echo "[domain-runtime-zone-identity-direct-mir] self MIR + installed C/LLVM MIR backends + public C/LLVM default Zone/World identity and value-carriage refusal: PASS"
