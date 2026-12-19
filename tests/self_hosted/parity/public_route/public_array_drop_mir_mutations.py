#!/usr/bin/env python3
"""Falsify release admission without running any rejected artifact.

The lifetime mutations reuse complete producer-issued expression graphs: an
outer digest failure alone is not the release proof being tested.
"""
from __future__ import annotations

import argparse
import copy
import json
from pathlib import Path


def graph_digest(graph: dict) -> int:
    """Wire-digest counterpart; re-sealing must reach lifetime admission."""
    def number(value: int, field: int) -> int:
        return (value * 131 + field + 2) % 268435456

    def string(value: int, field: str) -> int:
        data = field.encode("utf-8")
        value = (value * 131 + len(data)) % 268435456
        for byte in data:
            value = (value * 131 + byte) % 268435456
        return value

    value = number(number(71, graph["root"]), len(graph["nodes"]))
    for node in graph["nodes"]:
        for key in ("kind", "text", "call_target_kind", "call_target_name"):
            value = string(value, node[key])
        for key in ("runtime_call_abi_id", "left", "right"):
            value = number(value, -1 if node[key] is None else node[key])
    return 1073741824 + value


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("scalar", type=Path)
    parser.add_argument("own", type=Path)
    parser.add_argument("pair", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--paths", type=Path, help="release-paths MIR for the reachability refusals")
    args = parser.parse_args()
    scalar = json.loads(args.scalar.read_text(encoding="utf-8-sig"))
    owned = json.loads(args.own.read_text(encoding="utf-8-sig"))
    pair = json.loads(args.pair.read_text(encoding="utf-8-sig"))
    paths = json.loads(args.paths.read_text(encoding="utf-8-sig")) if args.paths else None

    def emit(name: str, document: dict) -> None:
        (args.output / f"{name}.mir.json").write_text(
            json.dumps(document, separators=(",", ":")), encoding="utf-8")

    def first_instructions(document: dict) -> list[dict]:
        return next(row for row in document["routines"] if row["name"] == "Main")["blocks"][0]["instructions"]

    def routine_instructions(document: dict, name: str) -> list[dict]:
        routine = next(row for row in document["routines"] if row["name"] == name)
        return [row for block in routine["blocks"] for row in block["instructions"]]

    double = copy.deepcopy(scalar)
    rows = first_instructions(double)
    drop = next(row for row in rows if row.get("expr0") == "ArrayDrop(values)")
    replacement = next(row for row in rows if row.get("arg0") == "Log" and row.get("expr0") != "Log(values[0])")
    identity = replacement["id"]
    replacement.clear()
    replacement.update(copy.deepcopy(drop))
    replacement["id"] = identity
    emit("mir-double-drop", double)

    after = copy.deepcopy(scalar)
    rows = first_instructions(after)
    read = next(i for i, row in enumerate(rows) if row.get("expr0") == "Log(values[0])")
    release = next(i for i, row in enumerate(rows) if row.get("expr0") == "ArrayDrop(values)")
    before_id, after_id = rows[read]["id"], rows[release]["id"]
    rows[read], rows[release] = rows[release], rows[read]
    rows[read]["id"], rows[release]["id"] = before_id, after_id
    emit("mir-use-after-drop", after)

    borrow = copy.deepcopy(owned)
    forward = next(row for row in borrow["routines"] if row["name"] == "Forward")
    forward["params"][0]["carriage"] = "value"
    emit("mir-borrowed-forward", borrow)

    own_after = copy.deepcopy(owned)
    rows = first_instructions(own_after)
    read = next(i for i, row in enumerate(rows) if row.get("expr0") == "Log(values[0])")
    transfer = next(i for i, row in enumerate(rows) if row.get("expr0") == "Forward(values)")
    before_id, after_id = rows[read]["id"], rows[transfer]["id"]
    rows[read], rows[transfer] = rows[transfer], rows[read]
    rows[read]["id"], rows[transfer]["id"] = before_id, after_id
    emit("mir-use-after-transfer", own_after)

    duplicate = copy.deepcopy(pair)
    call = next(row for row in first_instructions(duplicate)
                if row.get("expr0", "").startswith("RetirePair("))
    graph = call["expr0_graph"]
    assert graph_digest(graph) == graph["digest"], "wire digest counterpart drifted"
    assert sum(node["kind"] == "leaf" and node["text"] == "second"
               for node in graph["nodes"]) == 1
    call["expr0"] = call["expr0"].replace("second", "first")
    for node in graph["nodes"]:
        node["text"] = node["text"].replace("second", "first")
    call["uses"] = [value for value in call["uses"]
                    if not value.startswith("second.")]
    graph["digest"] = graph_digest(graph)
    emit("mir-duplicate-own-argument", duplicate)
    if paths is None:
        return

    # The escape into the returned record is admitted only because its path
    # never reaches the early-return release; a release after it must refuse.
    escape = copy.deepcopy(paths)
    rows = routine_instructions(escape, "MakeBox")
    drop = next(row for row in rows if row.get("expr0") == "ArrayDrop(values)")
    replacement = next(row for row in rows if row.get("expr0") == "Log(box.values[0])")
    identity = replacement["id"]
    replacement.clear()
    replacement.update(copy.deepcopy(drop))
    replacement["id"] = identity
    emit("mir-escape-reaches-drop", escape)

    # A release that is the whole return expression still refuses an escape
    # of the released formal earlier on its path.
    tail = copy.deepcopy(paths)
    rows = routine_instructions(tail, "Hold")
    held = next(row for row in rows if row.get("expr0") == "DropBox(spare)")
    formal = next(node for row in rows if row.get("expr0") == "Retire(values)"
                  for node in row["expr0_graph"]["nodes"] if node["text"] == "values")
    graph = held["expr0_graph"]
    assert graph_digest(graph) == graph["digest"], "wire digest counterpart drifted"
    held["expr0"] = "DropBox(values)"
    for node in graph["nodes"]:
        if node["text"] == "spare":
            for key in ("binding_syntax_id", "binding_kind", "binding_ordinal"):
                node[key] = formal[key]
        node["text"] = node["text"].replace("spare", "values")
    held["uses"] = [value for value in held["uses"] if not value.startswith("spare.")]
    graph["digest"] = graph_digest(graph)
    emit("mir-escape-reaches-return-release", tail)

    # The releasing call's Array result is admitted only when the released
    # binding is its single use; a second read in the same call refuses.
    alias = copy.deepcopy(paths)
    rows = routine_instructions(alias, "Main")
    call = next(row for row in rows if row.get("expr0") == "Tail(head, ArrayLength(other))")
    graph = call["expr0_graph"]
    assert graph_digest(graph) == graph["digest"], "wire digest counterpart drifted"
    head = next(node for node in graph["nodes"] if node["text"] == "head")
    for node in graph["nodes"]:
        if node["text"] == "other":
            for key in ("binding_syntax_id", "binding_kind", "binding_ordinal"):
                node[key] = head[key]
        node["text"] = node["text"].replace("other", "head")
    call["expr0"] = "Tail(head, ArrayLength(head))"
    call["uses"] = [value for value in call["uses"] if not value.startswith("other.")]
    graph["digest"] = graph_digest(graph)
    emit("mir-release-result-alias", alias)


if __name__ == "__main__":
    main()
