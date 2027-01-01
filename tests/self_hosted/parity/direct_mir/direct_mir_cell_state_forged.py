#!/usr/bin/env python3
"""Every forged cell row is refused on C and LLVM, and no artifact is written.

The forged rows disagree with the declaration or the state they name: a store
through a member the cell does not have, a store that lists no version of the
local or formal it writes through (a method's own field is read from the cell
and needs none), a cell parameter carried by value, a field or slot of an
undeclared type or of another one, and a shared field whose default is missing
or is no literal of its type.
"""
import sys

from direct_mir_forged_rows import digest, refuse_all, variant as forged_copy

CELLS = {"subject", "zone", "world", "vessel", "party"}
NO_LITERAL = {"Int": '"text"', "Bool": "1", "String": "7"}


def member_leaves(graph):
    for node in (graph or {}).get("nodes", []):
        if node["kind"] == "member_access" and node["right"] is not None:
            yield node["right"]


def writes_receiver(step):
    """The row writes a field of the method's own cell."""
    if step["arg1"] == "owner_field":
        return True
    nodes = (step.get("expr0_graph") or {}).get("nodes", []) if step["kind"] == "assign" else []
    return bool(nodes) and nodes[0]["kind"] == "leaf" and nodes[0]["text"] == "self"


def rename(graph, leaf):
    graph["nodes"][leaf]["text"] = "missing_member"
    graph["digest"] = digest(graph)


def party_slots(document):
    def variant(kind, path, change):
        return kind, forged_copy(document, path, change)

    for at, declaration in enumerate(document["decls"]):
        if declaration.get("nominal_kind") != "party":
            continue
        if declaration.get("role_slots"):
            path = ["decls", at, "role_slots", 0]
            yield variant("role-unknown", path + ["abilities", 0], lambda a: a.update(base="Missing"))
            yield variant("role-no-ability", path, lambda s: s.update(abilities=[]))
            yield variant("role-multiple", path, lambda s: s["abilities"].append(s["abilities"][0]))
            yield variant("role-actual", path + ["abilities", 0], lambda a: a.update(actuals=["Int"]))
            yield variant("role-dynamic-type", path, lambda s: s.update(dynamic="false"))
            yield variant("role-duplicate", path[:-1], lambda rows: rows.append(rows[0]))


def forged(document):
    yield from party_slots(document)
    def variant(kind, path, change):
        return kind, forged_copy(document, path, change)
    cells = {}
    for at, declaration in enumerate(document["decls"]):
        if declaration.get("nominal_kind") not in CELLS:
            continue
        cells[declaration["name"]] = at
        for field, row in enumerate(declaration["fields"]):
            yield variant(f"{declaration['name']}-{row['name']}-type", ["decls", at, "fields", field],
                          lambda r: r.update({"type": "MissingType"}))
            if row["type"] != "Int":
                yield variant(f"{declaration['name']}-{row['name']}-int", ["decls", at, "fields", field],
                              lambda r: r.update({"type": "Int"}))
            if row["field_kind"] == "shared_field" and declaration["nominal_kind"] in {"zone", "party"} and "default" in row:
                here = ["decls", at, "fields", field]
                label = f"{declaration['name']}-{row['name']}-default"
                yield variant(f"{label}-missing", here, lambda r: r.pop("default"))
                yield variant(f"{label}-empty", here, lambda r: r.update({"default": ""}))
                yield variant(f"{label}-type", here, lambda r: r.update({"default": NO_LITERAL[r["type"]]}))
                yield variant(f"{label}-call", here, lambda r: r.update({"default": "Missing()"}))
                if row["type"] == "Int":
                    for tag, value in (("unclosed", "(-3x"), ("range", "(-2147483649)"), ("noncanonical", "001")):
                        yield variant(f"{label}-{tag}", here, lambda r, v=value: r.update({"default": v}))
                if row["type"] == "String":
                    yield variant(f"{label}-escape", here, lambda r: r.update({"default": r'"\q"'}))
            elif row["field_kind"] != "shared_field":
                yield variant(f"{declaration['name']}-{row['name']}-stray-default", ["decls", at, "fields", field],
                              lambda r: r.update({"default": "1"}))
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
                if step["source_type"] == "AST_ASSIGNMENT" and step["uses"] and not writes_receiver(step):
                    yield variant(f"{label}-uses", path, lambda s: s.update({"uses": []}))


if sys.argv[1:2] == ["--party-slots"]:
    del sys.argv[1]
    refuse_all("party slot", party_slots)
else:
    refuse_all("cell", forged)
