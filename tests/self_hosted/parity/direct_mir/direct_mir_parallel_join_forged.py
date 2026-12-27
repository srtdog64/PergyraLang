"""Rows of a parallel join that no sound join has.

A join is one call that runs its item for every index of a range, all at once.
`Parallel_Each` waits for all runs, `Parallel_First` keeps what the first run to
end wrote at index 0 of an array of its own. The changed rows name another call,
call the item beside the join that runs it, declare another result for the item,
give one array to two of its formals, let it change what every run shares, or
move one of its element reads or writes to a place that is not the run's own.
"""
from direct_mir_forged_rows import digest, refuse_all, variant

JOINS = {"Parallel_Each": "Parallel_First", "Parallel_First": "Parallel_Each"}


def reseal(row, graph="expr0_graph"):
    row[graph]["digest"] = digest(row[graph])


def join_name(row):
    """The call a join row makes, or None for another row."""
    return next((node["call_target_name"] for node in (row.get("expr0_graph") or {}).get("nodes", [])
                 if node["kind"] == "call" and node["call_target_name"] in JOINS), None)


def renamed(row, old, new):
    for node in row["expr0_graph"]["nodes"]:
        for key in ("text", "call_target_name"):
            node[key] = node[key].replace(old, new)
    row["expr0"] = row["expr0"].replace(old, new)
    reseal(row)


def arguments(nodes, root):
    """The callee's name and the root node of each argument of a call."""
    rows = []
    while nodes[root]["kind"] == "call_argument":
        rows.append(nodes[root]["right"])
        root = nodes[root]["left"]
    return nodes[root]["call_target_name"], rows[::-1]


def tree(nodes, root):
    """The nodes under `root`, numbered from 0 in the same order."""
    kept = []

    def walk(at):
        for key in ("left", "right"):
            if nodes[at][key] is not None:
                walk(nodes[at][key])
        kept.append(at)

    walk(root)
    kept.sort()
    place = {at: row for row, at in enumerate(kept)}
    return [dict(nodes[at], **{key: None if nodes[at][key] is None else place[nodes[at][key]]
                               for key in ("left", "right")}) for at in kept]


def used(uses, nodes):
    names = {node["text"] for node in nodes if node["kind"] == "leaf"}
    return [use for use in uses if use.rsplit(".", 1)[0] in names]


def beside(log, join, root):
    """The Log row takes the value of a call of the item."""
    nodes = tree(join["expr0_graph"]["nodes"], root)
    log.update({"expr0": f"Log({nodes[-1]['text']})", "expr0_graph": {"root": len(nodes) - 1, "nodes": nodes},
                "uses": used(join["uses"], nodes)})
    reseal(log)


def given(row, at, text):
    """The argument at node `at` names another binding."""
    nodes = row["expr0_graph"]["nodes"]
    nodes[at]["text"] = text
    row["uses"] = used(row["uses"], nodes)
    reseal(row)


def fixed(row, graph, at):
    """An element is read or written at a place that is not the run's own."""
    text = "1" if row[graph]["nodes"][at]["kind"] == "integer_literal" else "0"
    row[graph]["nodes"][at].update({"kind": "integer_literal", "text": text, "binding_kind": "none",
                                    "binding_syntax_id": 0, "binding_ordinal": None})
    reseal(row, graph)


def elements(routine, first):
    """(block, row, graph, index node, array formal) of each element the item reaches at its own place."""
    for at, block in enumerate(routine["blocks"]):
        for index, row in enumerate(block["instructions"]):
            for graph in ("expr0_graph", "expr1_graph"):
                nodes = (row.get(graph) or {}).get("nodes", [])
                for node in nodes:
                    if node["kind"] != "index":
                        continue
                    base, place = nodes[node["left"]], nodes[node["right"]]
                    if (place["kind"], place["text"]) == ("integer_literal", "0") if first else \
                            place["binding_kind"] == "formal_parameter" and place["binding_ordinal"] == 0:
                        yield at, index, graph, node["right"], base["text"]


def forged_item(document, first, number, item):
    path = ("routines", number)
    yield f"{number}-result", variant(document, path, lambda r: r.update({"return": "Int"}))
    yield f"{number}-index", variant(document, path + ("params", 0), lambda p: p.update({"carriage": "value-result"}))
    written = {param["name"] for param in item["params"] if param["carriage"] == "value-result"}
    for at, row, graph, node, array in elements(item, first):
        if array in written:
            yield f"{number}-place-{at}-{row}-{graph[4]}-{node}", variant(
                document, path + ("blocks", at, "instructions", row), lambda r: fixed(r, graph, node))
    for ordinal, param in enumerate(item["params"]):
        if ordinal == 0 or param["name"] in written:
            continue
        # What every run shares becomes something a run may change.
        carriage = "value-result"
        if param["carriage"] == "readonly-ref" and not param["type"].startswith("Array<"):
            carriage = "mutable-identity"
        elif param["type"].startswith("Array<"):
            reached = [node for block in item["blocks"] for row in block["instructions"]
                       for graph in ("expr0_graph", "expr1_graph") for nodes in [(row.get(graph) or {}).get("nodes", [])]
                       for node in nodes if node["kind"] == "index" and nodes[node["left"]]["text"] == param["name"] and
                       (first or nodes[node["right"]]["binding_ordinal"] != 0)]
            if not reached:
                continue
        yield f"{number}-changed-{ordinal}", variant(
            document, path + ("params", ordinal), lambda p: p.update({"carriage": carriage}))


def forged(document):
    routines = {routine["name"]: (number, routine) for number, routine in enumerate(document["routines"])}
    if JOINS.keys() & routines.keys():
        return
    for number, routine in enumerate(document["routines"]):
        for at, block in enumerate(routine["blocks"]):
            for index, row in enumerate(block["instructions"]):
                started = join_name(row)
                if not started:
                    continue
                path = ("routines", number, "blocks", at, "instructions", index)
                name = f"{number}-{at}-{index}"
                nodes = row["expr0_graph"]["nodes"]
                call = arguments(nodes, row["expr0_graph"]["root"])[1][2]
                callee, passed = arguments(nodes, call)
                if callee not in routines:
                    continue
                yield from forged_item(document, started == "Parallel_First", *routines[callee])
                for other in ("Parallel_Stop", JOINS[started]):
                    yield f"{name}-{other[9:].lower()}", variant(document, path, lambda r: renamed(r, started, other))
                for later, other in enumerate(block["instructions"]):
                    if later > index and other["kind"] == "stmt" and other.get("arg0") == "Log":
                        yield f"{name}-beside-{later}", variant(
                            document, path[:-1] + (later,), lambda r: beside(r, row, call))
                        break
                formals = routines[callee][1]["params"]
                arrays = [ordinal for ordinal, param in enumerate(formals) if param["type"].startswith("Array<")]
                for first in arrays:
                    for second in arrays:
                        if first < second and formals[first]["type"] == formals[second]["type"]:
                            yield f"{name}-shared-{first}-{second}", variant(
                                document, path, lambda r: given(r, passed[second], nodes[passed[first]]["text"]))


refuse_all("join", forged)
