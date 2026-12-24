"""Rows of a `parallel` block that a sound run cannot have.

A block is one call that starts its arms and waits for them. The changed rows
name another run, join the arms with another operator, call an arm beside the
run that starts it, start a writing arm twice, give two arms one place to
write, let an arm change a subject that another arm reads, give a written
capture a value that has no place, or declare another result for an arm.
"""
from direct_mir_forged_rows import digest, refuse_all, variant


def reseal(row):
    row["expr0_graph"]["digest"] = digest(row["expr0_graph"])


def run_row(row):
    return any(node["kind"] == "call" and node["call_target_name"] == "Parallel_Run"
               for node in (row.get("expr0_graph") or {}).get("nodes", []))


def renamed(row):
    for node in row["expr0_graph"]["nodes"]:
        for key in ("text", "call_target_name"):
            node[key] = node[key].replace("Parallel_Run", "Parallel_Stop")
    row["expr0"] = row["expr0"].replace("Parallel_Run", "Parallel_Stop")
    reseal(row)


def joined(row):
    next(n for n in row["expr0_graph"]["nodes"] if n["kind"] == "add")["kind"] = "multiply"
    reseal(row)


def arms(nodes):
    """The root node of each arm's call, in order."""
    roots = []

    def walk(at):
        if nodes[at]["kind"] == "add":
            walk(nodes[at]["left"])
            walk(nodes[at]["right"])
        else:
            roots.append(at)

    walk(nodes[-1]["right"])
    return roots


def called(nodes, root):
    while nodes[root]["kind"] == "call_argument":
        root = nodes[root]["left"]
    return nodes[root]["call_target_name"]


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


def used(run, nodes):
    names = {node["text"] for node in nodes if node["kind"] == "leaf"}
    return [use for use in run["uses"] if use.rsplit(".", 1)[0] in names]


def beside(log, run, root):
    """The Log row takes the value of a call of the arm."""
    nodes = tree(run["expr0_graph"]["nodes"], root)
    log.update({"expr0": f"Log({nodes[-1]['text']})", "expr0_graph": {"root": len(nodes) - 1, "nodes": nodes},
                "uses": used(run, nodes)})
    reseal(log)


def twice(row, root):
    """The run starts the arm two times and no other."""
    nodes = row["expr0_graph"]["nodes"]
    built = [nodes[0], nodes[1]]
    ends = []
    for _ in range(2):
        shift = len(built)
        built += [dict(node, **{key: None if node[key] is None else node[key] + shift for key in ("left", "right")})
                  for node in tree(nodes, root)]
        ends.append(len(built) - 1)
    total = f"{nodes[root]['text']} + {nodes[root]['text']}"
    built.append(dict(nodes[-1], kind="add", text=total, left=ends[0], right=ends[1]))
    built.append(dict(nodes[-1], text=f"Parallel_Run(({total}))", right=len(built) - 1))
    row.update({"expr0": built[-1]["text"], "expr0_graph": {"root": len(built) - 1, "nodes": built},
                "uses": used(row, built)})
    reseal(row)


def argument(nodes, root, ordinal):
    chain = []
    while nodes[root]["kind"] == "call_argument":
        chain.append(root)
        root = nodes[root]["left"]
    return nodes[nodes[chain[::-1][ordinal]]["right"]]


def shared(row, first, second, taken, given):
    """The second arm gets the place the first arm writes."""
    nodes = row["expr0_graph"]["nodes"]
    argument(nodes, second, given).update({"text": argument(nodes, first, taken)["text"]})
    row["uses"] = used(row, nodes)
    reseal(row)


def writes(routine):
    return [(ordinal, param["type"]) for ordinal, param in enumerate(routine["params"])
            if param["carriage"] in ("value-result", "mutable-identity")]


def unplaced(row, root, ordinal):
    argument(row["expr0_graph"]["nodes"], root, ordinal).update({"kind": "integer_literal", "text": "7"})
    reseal(row)


def lent(nodes, root, routine):
    """The objects the arm only reads: (parameter ordinal, type, caller's name)."""
    return [(ordinal, param["type"], argument(nodes, root, ordinal)["text"])
            for ordinal, param in enumerate(routine["params"])
            if param["carriage"] == "readonly-ref" and param["pass"] == "indirect"]


def forged(document):
    routines = {routine["name"]: (number, routine) for number, routine in enumerate(document["routines"])}
    if "Parallel_Run" in routines:
        return
    for number, routine in enumerate(document["routines"]):
        if routine["name"].startswith("Parallel_Arm_") and routine["return"] == "Long":
            yield f"{number}-result", variant(document, ("routines", number), lambda r: r.update({"return": "Int"}))
        for at, block in enumerate(routine["blocks"]):
            for index, row in enumerate(block["instructions"]):
                if not run_row(row):
                    continue
                path = ("routines", number, "blocks", at, "instructions", index)
                name = f"{number}-{at}-{index}"
                nodes = row["expr0_graph"]["nodes"]
                roots = arms(nodes)
                yield f"{name}-run", variant(document, path, renamed)
                for later, other in enumerate(block["instructions"]):
                    if later > index and other["kind"] == "stmt" and other.get("arg0") == "Log":
                        yield f"{name}-beside-{later}", variant(
                            document, path[:-1] + (later,), lambda r: beside(r, row, roots[0]))
                        break
                if len(roots) > 1:
                    yield f"{name}-joined", variant(document, path, joined)
                if called(nodes, roots[0]) not in routines:
                    continue
                formals = {param["name"] for param in routine["params"]}
                reads = [(root, *read) for root in roots
                         for read in lent(nodes, root, routines[called(nodes, root)][1])]
                for root, ordinal, kind, text in reads:
                    # One object under one name, or maybe one under two formals.
                    if any(other != root and other_kind == kind and
                           (name_there == text or {name_there, text} <= formals)
                           for other, _, other_kind, name_there in reads):
                        yield f"{name}-changed-{root}", variant(
                            document, ("routines", routines[called(nodes, root)][0], "params", ordinal),
                            lambda p: p.update({"carriage": "mutable-identity"}))
                written = writes(routines[called(nodes, roots[0])][1])
                if not written:
                    continue
                yield f"{name}-twice", variant(document, path, lambda r: twice(r, roots[0]))
                yield f"{name}-unplaced", variant(document, path, lambda r: unplaced(r, roots[0], written[0][0]))
                for root in roots[1:]:
                    given = [o for o, kind in writes(routines[called(nodes, root)][1]) if kind == written[0][1]]
                    if given:
                        yield f"{name}-shared-{root}", variant(
                            document, path, lambda r: shared(r, roots[0], root, written[0][0], given[0]))


refuse_all("parallel", forged)
