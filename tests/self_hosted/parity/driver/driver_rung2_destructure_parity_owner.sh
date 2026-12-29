#!/usr/bin/env bash
# Owns DRV-2 destructure type/binding carriage and missing-fact rejection.
# Closure claim: missing semantic destructure type must fail self-host MIR production.

pgy_selfhost_verify_driver_rung2_destructure() {
    local backend="$1"
    local base="$2"
    local self_mir_json="$3"
    local driver_bin="$4"
    local missing_type missing_source

    [[ "$base" == "array_destructure" ]] || return 0
    local python_bin prefix mutation input
    python_bin="$(command -v python3 || command -v python)" || return 1
    prefix="$BUILD_DIR/${base}_${backend}.binding"
    "$python_bin" - "$self_mir_json" "$BUILD_DIR/${base}.mir.json" "$prefix" <<'PY' || return 1
import json, sys
from pathlib import Path

def require(ok):
    if not ok:
        raise ValueError("destructure positional binding identity drift")

def inspect(doc, hosted):
    routine, = [r for r in doc["routines"] if r["name"] == "Main"]
    inst, = [i for b in routine["blocks"] for i in b["instructions"] if i["kind"] == "destructure"]
    require(inst["uses"] == ["csv.1"] and inst["destructure_element_type"] == "String")
    require(inst["destructure_bindings"] == ["id_str", "name", "active_str"])
    fn, owner = routine["source_syntax_id"], inst["destructure_syntax_id"]
    facts = routine["destructure_type_facts"]
    locals_ = [v for v in routine["source_locals"] if v.get("destructure_syntax_id") == owner]
    require(fn > 0 and owner > 0 and routine["destructure_type_fact_count"] == len(facts) == len(locals_) == 3)
    signature = []
    for pos, name in enumerate(inst["destructure_bindings"]):
        local, = [v for v in locals_ if v["binding_index"] == pos]
        leaf = local["binding_syntax_id"]
        require(local["name"] == name and local["type"] == "String" and leaf > 0)
        if hosted:
            require(leaf == owner)
        fact, = [f for f in facts if f["binding_index"] == pos]
        require(fact == dict(function_syntax_id=fn, destructure_syntax_id=owner,
                             binding_syntax_id=leaf, binding_index=pos, binding_count=3, binding_type="String"))
        signature.append((pos, name, fact["binding_type"], fact["binding_count"]))
    if not hosted:
        require(len({v["binding_syntax_id"] for v in locals_}) == 3)
    return signature, inst, facts, locals_

doc = json.loads(Path(sys.argv[1]).read_bytes())
signature, inst, facts, locals_ = inspect(doc, True)
require(signature == inspect(json.loads(Path(sys.argv[2]).read_bytes()), False)[0])
def save(tag, row, key, value=None):
    old = row.pop(key)
    if value is not None:
        row[key] = value
    Path(sys.argv[3] + "." + tag + ".mir.json").write_bytes(json.dumps(doc, separators=(",", ":")).encode())
    row[key] = old

save("swap", inst, "destructure_bindings", ["name", "id_str", "active_str"])
save("missing", facts[0], "binding_syntax_id")
save("foreign", facts[0], "binding_syntax_id", inst["destructure_syntax_id"] + 1)
save("duplicate", facts[0], "binding_index", facts[1]["binding_index"])
save("local", locals_[0], "binding_index", locals_[1]["binding_index"])
PY
    for mutation in swap missing foreign duplicate local; do
        input="$prefix.$mutation.mir.json"
        if (cd "$ROOT_DIR" && "$driver_bin" --canonicalize-mir-json \
            "$(pgy_selfhost_path_relative_to_root "$input")" >"$input.out" 2>"$input.err"); then
            echo "[driver-rung2] $backend accepted destructure $mutation" >&2
            return 1
        fi
        grep -Fq "destructure positional binding identity" "$input.err" "$input.out" || {
            cat "$input.err" "$input.out" >&2
            return 1
        }
    done
    missing_type="$BUILD_DIR/${base}_${backend}.missing-destructure-type.mir.json"
    pgy_replace_first_literal \
        "$self_mir_json" "$missing_type" \
        '"destructure_element_type":"String"' \
        '"destructure_element_type":null'
    if (cd "$ROOT_DIR" && "$driver_bin" --mir-json \
        "$(pgy_selfhost_path_relative_to_root "$missing_type")" \
        >"$missing_type.out" 2>"$missing_type.err"); then
        echo "[self-host-parity:driver-rung2] $backend missing destructure type was accepted" >&2
        exit 1
    fi
    grep -Fq "destructure initializer element type is unknown" \
        "$missing_type.err" "$missing_type.out" || {
        echo "[self-host-parity:driver-rung2] $backend missing destructure type diagnostic drifted" >&2
        cat "$missing_type.out" "$missing_type.err" >&2
        exit 1
    }

    missing_source="$BUILD_DIR/${base}_${backend}.missing-semantic-destructure-type.pgy"
    pgy_replace_first_literal \
        "$ROOT_DIR/src/self_hosted/mir_lower/fixture/array_destructure.pgy" \
        "$missing_source" 'Split(csv, ",")' 'csv'
    if (cd "$ROOT_DIR" && "$driver_bin" --emit-mir-json-verified \
        "$(pgy_selfhost_path_relative_to_root "$missing_source")" \
        >"$missing_source.out" 2>"$missing_source.err"); then
        echo "[self-host-parity:driver-rung2] $backend missing semantic destructure type was accepted" >&2
        exit 1
    fi
    grep -Fqi "destructure" "$missing_source.err" "$missing_source.out" || {
        echo "[self-host-parity:driver-rung2] $backend missing semantic destructure diagnostic drifted" >&2
        cat "$missing_source.out" "$missing_source.err" >&2
        exit 1
    }
}
