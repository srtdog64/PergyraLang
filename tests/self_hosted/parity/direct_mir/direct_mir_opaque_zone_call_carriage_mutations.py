#!/usr/bin/env python3
"""Forged opaque Zone carriages for direct_mir_opaque_zone_call_carriage_owner.sh.

unrelated-zone: Pipeline passes its LayoutZone participant where EmitArtifact
  takes a BindingZone (the call graph is resealed).
participant-action: Emit takes its BindingZone as an Intent participant.
mutable-action: Emit takes its BindingZone as a mutable identity.
"""

import copy
import json
from pathlib import Path
import sys

MODULUS = 268435456


def hash_int(value, number):
    return (value * 131 + number + 2) % MODULUS


def hash_text(value, text):
    data = text.encode("utf-8")
    out = (value * 131 + len(data)) % MODULUS
    for byte in data:
        out = (out * 131 + byte) % MODULUS
    return out


def graph_digest(graph):
    value = hash_int(hash_int(71, graph["root"]), len(graph["nodes"]))
    for node in graph["nodes"]:
        for key in ("kind", "text", "call_target_kind", "call_target_name"):
            value = hash_text(value, node[key])
        value = hash_int(value, node["runtime_call_abi_id"])
        value = hash_int(value, -1 if node["left"] is None else node["left"])
        value = hash_int(value, -1 if node["right"] is None else node["right"])
    return 1073741824 + value


def routine(document, name):
    rows = [row for row in document["routines"] if row["name"] == name]
    if len(rows) != 1:
        raise SystemExit(f"expected one routine {name}, found {len(rows)}")
    return rows[0]


def unrelated_zone(document):
    calls = [
        instruction
        for block in routine(document, "Pipeline")["blocks"]
        for instruction in block["instructions"]
        if instruction["name"] == "IntentEval"
        and instruction["expr0"] == "EmitArtifact(emit_zone, bindings, layouts, emitter)"
    ]
    if len(calls) != 1:
        raise SystemExit("Pipeline lost its EmitArtifact step call")
    graph = calls[0]["expr0_graph"]
    if graph_digest(graph) != graph["digest"]:
        raise SystemExit("Pipeline step call digest is not reproducible")
    leaves = [node for node in graph["nodes"] if node["kind"] == "leaf" and node["text"] == "bindings"]
    if len(leaves) != 1:
        raise SystemExit("EmitArtifact call lost its bindings argument")
    leaves[0]["text"] = "layouts"
    for node in graph["nodes"]:
        if node["kind"] == "call_argument":
            node["text"] = node["text"].replace("emit_zone, bindings", "emit_zone, layouts")
    calls[0]["expr0"] = "EmitArtifact(emit_zone, layouts, layouts, emitter)"
    graph["digest"] = graph_digest(graph)


def action_carriage(carriage):
    def mutate(document):
        parameters = [
            parameter for parameter in routine(document, "Emit")["params"]
            if parameter["type"] == "BindingZone" and parameter["carriage"] == "readonly-ref"
        ]
        if len(parameters) != 1:
            raise SystemExit("Emit lost its read-only BindingZone parameter")
        parameters[0]["carriage"] = carriage
    return mutate


MUTATIONS = {
    "unrelated-zone": unrelated_zone,
    "participant-action": action_carriage("participant"),
    "mutable-action": action_carriage("mutable-identity"),
}


def main():
    source = json.loads(Path(sys.argv[1]).read_text(encoding="utf-8"))
    output = Path(sys.argv[2])
    for name, mutate in MUTATIONS.items():
        document = copy.deepcopy(source)
        mutate(document)
        if document == source:
            raise SystemExit(f"{name} changed nothing")
        (output / f"{name}.mir.json").write_text(
            json.dumps(document, separators=(",", ":")), encoding="utf-8")


if __name__ == "__main__":
    main()
