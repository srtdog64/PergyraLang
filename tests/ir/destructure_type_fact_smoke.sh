#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
source "$ROOT_DIR/tests/pgy_binary_path_helpers.sh"
pgy_prepend_windows_runtime_paths
PGY="${PGY_BIN:-$ROOT_DIR/bin/pgy}"
SOURCE="$ROOT_DIR/tests/air_erasure/fixtures/03_secure_slot.pgy"
OUT="$ROOT_DIR/.tmp/destructure-type-facts.json"
FIELD_SOURCE="$ROOT_DIR/tests/cases/backend_compare/secure_field_slot/main.pgy"
FIELD_OUT="$ROOT_DIR/.tmp/destructure-type-field-facts.json"
PYTHON_BIN="${PYTHON_BIN:-}"

if [[ -z "$PYTHON_BIN" ]]; then
    if command -v python3 >/dev/null 2>&1; then
        PYTHON_BIN="$(command -v python3)"
    elif command -v python >/dev/null 2>&1; then
        PYTHON_BIN="$(command -v python)"
    else
        echo "[destructure-type-fact] Python is required" >&2
        exit 1
    fi
fi

mkdir -p "$(dirname "$OUT")"
# Preserve explicit policy requests as rejection witnesses, not downgraded
# noarg safety claims. Analyze only; malformed programs are never emitted/run.
"$PYTHON_BIN" - "$ROOT_DIR" "$PGY" <<'PY'
import hashlib, pathlib, subprocess, sys
root, native = map(pathlib.Path, sys.argv[1:])
fixtures = [root / 'tests/concept_semantics/secure_slot' / name for name in (
    'claim_hardware_local_invalid.pgy', 'claim_hardware_method_invalid.pgy',
    'claim_encrypted_field_invalid.pgy')]
paths = [native, root / 'tests/ir/destructure_type_fact_smoke.sh', *fixtures]
before = {p: hashlib.sha256(p.read_bytes()).hexdigest() for p in paths}
for source in fixtures:
    result = subprocess.run([str(native), '--native-pipeline', '--mir-json',
        '--error-format=json', str(source)], capture_output=True, timeout=30)
    output = (result.stdout + result.stderr).decode(errors='replace')
    if (result.returncode != 1 or '"pgy.mir.v1"' in output
        or 'PGY_SEM_BUILTIN_ARGS_INVALID' not in output
        or 'semantic:builtin:signature_mismatch' not in output):
        raise SystemExit(f'unsupported Claim policy was not exactly rejected: {source}, rc={result.returncode}, {output}')
if any(hashlib.sha256(p.read_bytes()).hexdigest() != digest for p, digest in before.items()):
    raise SystemExit('Claim policy input/binary guard drift')
print('[destructure-type-fact] original hardware/encrypted requests rejected; no physical policy support claim')
PY
"$PGY" --test-native-mir-json-oracle \
    "$(pgy_path_for_compiler "$PGY" "$SOURCE")" >"$OUT"
"$PGY" --test-native-mir-json-oracle \
    "$(pgy_path_for_compiler "$PGY" "$FIELD_SOURCE")" >"$FIELD_OUT"

"$PYTHON_BIN" - "$ROOT_DIR" "$OUT" "$FIELD_OUT" <<'PY'
import json
import pathlib
import sys

root = pathlib.Path(sys.argv[1])
with open(sys.argv[2], encoding="utf-8") as stream:
    document = json.load(stream)

main = next(
    (routine for routine in document.get("routines", [])
     if routine.get("name") == "Main"),
    None,
)
expected = [
    (0, 2, "SecureSlot<Int>"),
    (1, 2, "Token<Int>"),
]
actual = [] if main is None else [
    (row.get("binding_index"), row.get("binding_count"),
     row.get("binding_type"))
    for row in main.get("destructure_type_facts", [])
]
if main is None or main.get("destructure_type_fact_count") != 2 \
        or actual != expected:
    raise SystemExit(
        f"secure destructure type facts drifted: count="
        f"{None if main is None else main.get('destructure_type_fact_count')} "
        f"rows={actual!r}"
    )

binding_ids = [row.get("binding_syntax_id")
               for row in main["destructure_type_facts"]]
if not all(type(i) is int and i > 0 for i in binding_ids) \
        or len(set(binding_ids)) != len(binding_ids):
    raise SystemExit(f"secure destructure declaration identities drifted: {binding_ids!r}")

with open(sys.argv[3], encoding="utf-8") as stream:
    field_document = json.load(stream)
field_rows = [
    row
    for routine in field_document.get("routines", [])
    for row in routine.get("destructure_type_facts", [])
]
if field_rows:
    raise SystemExit(
        "class-field destructure leaked into routine type facts: "
        f"{field_rows!r}"
    )

PY

# The missing-fact refusal is executed by the test_mir battery
# ("MIR destructure local typing fails when semantic fact is missing").
echo "[destructure-type-fact] semantic owner and MIR consumer facts ok"
