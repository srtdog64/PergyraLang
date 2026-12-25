#!/usr/bin/env python3
"""Re-seal exact two-node signed range start mutations, never execute them."""
from copy import deepcopy
import json
from pathlib import Path
import sys

from direct_mir_forged_rows import digest


def start(document):
    rows = [row for routine in document["routines"] for block in routine["blocks"]
            for row in block["instructions"]
            if row["kind"] == "loop-init" and row["expr0"] == "(-2)"]
    assert len(rows) == 1
    return rows[0]


def main():
    source, work = map(Path, sys.argv[1:])
    document = json.loads(source.read_text(encoding="utf-8-sig"))
    row = start(document)
    graph = row["expr0_graph"]
    assert graph["root"] == 1 and len(graph["nodes"]) == 2
    assert [(n["kind"], n["text"]) for n in graph["nodes"]] == [
        ("integer_literal", "2"), ("negate", "-2")]
    assert row["uses"] == [] and digest(graph) == graph["digest"]

    def write(name, changed):
        path = work / (name + ".json")
        assert not path.exists()
        path.write_text(json.dumps(changed, separators=(",", ":")) + "\n", encoding="utf-8")

    def contradictory(row, graph):
        row["expr0"] = "(-3)"
        graph["nodes"][1]["text"] = "-3"

    write("unchanged", document)
    for name, mutate in (
        ("contradictory-root-text", contradictory),
        ("invalid-child-edge", lambda r, g: g["nodes"][1].update(left=1)),
        ("foreign-leaf-binding", lambda r, g: g["nodes"][0].update(binding_syntax_id=999)),
        ("foreign-root-target-id", lambda r, g: g["nodes"][1].update(call_target_syntax_id=999)),
        ("forged-right-operand", lambda r, g: g["nodes"][1].update(right=0)),
        ("nonconstant-leaf", lambda r, g: g["nodes"][0].update(kind="leaf", text="x")),
        ("noncanonical-magnitude", lambda r, g: g["nodes"][0].update(text="02")),
    ):
        changed = deepcopy(document)
        row = start(changed)
        graph = row["expr0_graph"]
        mutate(row, graph)
        graph["digest"] = digest(graph)
        write(name, changed)


if __name__ == "__main__":
    main()
