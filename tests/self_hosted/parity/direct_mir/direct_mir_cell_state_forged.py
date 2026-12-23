#!/usr/bin/env python3
"""Every forged cell row is refused on C and LLVM, and no artifact is written.

The forged rows disagree with the declaration or the state they name: a store
through a member the cell does not have, a store that lists no version of the
local or formal it writes through (a method's own field is read from the cell
and needs none), a cell parameter carried by value, a field or slot of an
undeclared type, and a shared field whose default is missing or is no literal
of its type.
"""
import concurrent.futures
import copy
import json
import os
import subprocess
import sys

DRIVER, WORK = sys.argv[1:3]
NAMES = sys.argv[3:]
CELLS = {"subject", "zone", "world", "vessel"}
MODULUS = 268435456
NO_LITERAL = {"Int": '"text"', "Bool": "1", "String": "7"}


def hash_int(value, number):
    return (value * 131 + number + 2) % MODULUS


def hash_text(value, text):
    data = text.encode("utf-8")
    value = (value * 131 + len(data)) % MODULUS
    for byte in data:
        value = (value * 131 + byte) % MODULUS
    return value


def digest(graph):
    # The digest the MIR writer gives a graph. An edited graph carries its own,
    # so the refusal comes from the route and not from the reader.
    value = hash_int(hash_int(71, graph["root"]), len(graph["nodes"]))
    for node in graph["nodes"]:
        for key in ("kind", "text", "call_target_kind", "call_target_name"):
            value = hash_text(value, node[key])
        value = hash_int(value, node["runtime_call_abi_id"])
        for key in ("left", "right"):
            value = hash_int(value, -1 if node[key] is None else node[key])
    return 1073741824 + value


def member_leaves(graph):
    for node in (graph or {}).get("nodes", []):
        if node["kind"] == "member_access" and node["right"] is not None:
            yield node["right"]


def rename(graph, leaf):
    graph["nodes"][leaf]["text"] = "missing_member"
    graph["digest"] = digest(graph)


def forged(document):
    def variant(kind, path, change):
        other = copy.deepcopy(document)
        row = other
        for step in path:
            row = row[step]
        change(row)
        return kind, other
    cells = {}
    for at, declaration in enumerate(document["decls"]):
        if declaration.get("nominal_kind") not in CELLS:
            continue
        cells[declaration["name"]] = at
        for field, row in enumerate(declaration["fields"]):
            yield variant(f"{declaration['name']}-{row['name']}-type", ["decls", at, "fields", field],
                          lambda r: r.update({"type": "MissingType"}))
            if row["field_kind"] == "shared_field" and declaration["nominal_kind"] == "zone" and "default" in row:
                here = ["decls", at, "fields", field]
                label = f"{declaration['name']}-{row['name']}-default"
                yield variant(f"{label}-missing", here, lambda r: r.pop("default"))
                yield variant(f"{label}-empty", here, lambda r: r.update({"default": ""}))
                yield variant(f"{label}-type", here, lambda r: r.update({"default": NO_LITERAL[r["type"]]}))
                yield variant(f"{label}-call", here, lambda r: r.update({"default": "Missing()"}))
    for at, routine in enumerate(document["routines"]):
        name, here = routine["name"], ["routines", at]
        for ordinal, param in enumerate(routine["params"]):
            if param["type"] in cells and param["carriage"] == "mutable-identity":
                yield variant(f"{name}-{ordinal}-carriage", here + ["params", ordinal],
                              lambda p: p.update({"carriage": "value"}))
        for block, body in enumerate(routine["blocks"]):
            for row, step in enumerate(body["instructions"]):
                path = here + ["blocks", block, "instructions", row]
                label = f"{name}-{block}-{row}"
                for lane in ("expr0_graph", "expr1_graph"):
                    if step["source_type"] != "AST_ASSIGNMENT":
                        continue
                    if step.get(lane) and digest(step[lane]) != step[lane]["digest"]:
                        raise SystemExit("the digest here disagrees with the MIR writer")
                    for leaf in member_leaves(step.get(lane)):
                        yield variant(f"{label}-{lane[4]}-{leaf}-member", path + [lane],
                                      lambda g, leaf=leaf: rename(g, leaf))
                if step["source_type"] == "AST_ASSIGNMENT" and step["uses"] and step["arg1"] != "owner_field":
                    yield variant(f"{label}-uses", path, lambda s: s.update({"uses": []}))


def run(case):
    name, expected, text = case
    source = f"{WORK}/{name}.forged.json"
    with open(source, "w", encoding="utf-8", newline="\n") as stream:
        stream.write(text)
    for backend in ("c", "llvm"):
        output = f"{WORK}/{name}.forged.{backend}"
        done = subprocess.run([DRIVER, f"--mir-json-backend={backend}", source, "-o", output],
                              stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        if expected == "admitted":
            if done.returncode != 0 or not os.path.exists(output):
                return f"{backend} refused the unchanged {name}: {done.stdout.strip()[-200:]}"
        elif done.returncode == 0:
            return f"{backend} admitted {name}"
        elif os.path.exists(output):
            return f"{backend} refused {name} but wrote an artifact"
        elif "ERROR" not in done.stdout:
            return f"{backend} stopped on {name} without a diagnostic: {done.stdout.strip()[-200:]}"
    os.remove(source)
    return ""


def cases():
    for name in NAMES:
        with open(f"{WORK}/{name}.mir.json", encoding="utf-8") as stream:
            document = json.load(stream)
        yield name, "admitted", json.dumps(document, separators=(",", ":"))
        for kind, other in forged(document):
            yield f"{name}-{kind}", "refused", json.dumps(other, separators=(",", ":"))


with concurrent.futures.ThreadPoolExecutor(4) as pool:
    results = list(pool.map(run, cases()))
failures = [text for text in results if text]
for text in failures:
    print(text, file=sys.stderr)
print(f"{len(results) - len(NAMES)} forged cell rows refused on C and LLVM" if not failures else f"{len(failures)} forged rows failed")
sys.exit(1 if failures else 0)
