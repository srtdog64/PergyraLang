"""Channel rows that give a channel a second name or another payload.

A channel is one runtime object with one owner. The changed rows start a
channel local from another channel, take a capacity that is not an Int, name
another payload type than the local declares, name an operation the protocol
does not have, use an operation on a value that is not a channel, or read a
channel outside an operation.
"""
from direct_mir_forged_rows import digest, refuse_all, variant


def leaf(text, kind="leaf"):
    return {"kind": kind, "text": text, "call_target_kind": "none", "call_target_name": "",
            "call_target_syntax_id": 0, "runtime_call_abi_id": 0, "binding_syntax_id": 0,
            "binding_kind": "none", "binding_ordinal": None, "left": None, "right": None}


def single(text, kind="leaf"):
    graph = {"root": 0, "digest": 0, "nodes": [leaf(text, kind)]}
    graph["digest"] = digest(graph)
    return graph


def starts(row, text, graph, uses):
    row.update({"expr0": text, "expr0_graph": graph, "uses": uses})


def renamed(graph, old, new):
    for node in graph["nodes"]:
        node["text"] = node["text"].replace(old, new)
        node["call_target_name"] = node["call_target_name"].replace(old, new)
    graph["digest"] = digest(graph)


def operation(row):
    """The call node of a channel operation in the row, or None."""
    for node in (row.get("expr0_graph") or {}).get("nodes", []):
        if node["kind"] == "call" and node["call_target_name"].startswith("Channel_"):
            return node
    return None


def other_name(row):
    name = operation(row)["call_target_name"]
    row["expr0"] = row["expr0"].replace(name, "Channel_Peek")
    renamed(row["expr0_graph"], name, "Channel_Peek")


def another_receiver(row):
    """The operation's first argument becomes an Int literal."""
    nodes = row["expr0_graph"]["nodes"]
    call = nodes.index(operation(row))
    argument = next(n for n in nodes if n["kind"] == "call_argument" and n["left"] == call)
    nodes[argument["right"]] = leaf("7", "integer_literal")
    row["expr0_graph"]["digest"] = digest(row["expr0_graph"])


def capacity(row):
    nodes = row["expr0_graph"]["nodes"]
    nodes[nodes[-1]["right"]] = leaf('"2"', "string_literal")
    row["expr0_graph"]["digest"] = digest(row["expr0_graph"])


def payload(row):
    other = "Channel<String>" if row["abi_type_name"] == "Channel<Int>" else "Channel<Int>"
    row.update({"abi_type_name": other, "expr1": other})


def forged(document):
    for number, routine in enumerate(document["routines"]):
        seen = {}
        for at, block in enumerate(routine["blocks"]):
            for index, row in enumerate(block["instructions"]):
                path = ("routines", number, "blocks", at, "instructions", index)
                name = f"{number}-{at}-{index}"
                kind = row.get("abi_type_name") or ""
                if row["kind"] == "def" and kind.startswith("Channel<"):
                    yield f"{name}-payload", variant(document, path, payload)
                    if row["expr0_graph"]["nodes"][-1]["right"] is not None:
                        yield f"{name}-capacity", variant(document, path, capacity)
                    if kind in seen:
                        local, version = seen[kind]
                        yield f"{name}-copied", variant(
                            document, path, lambda r: starts(r, local, single(local), [version]))
                    seen[kind] = (row["arg0"], row["result"])
                elif operation(row):
                    yield f"{name}-operation", variant(document, path, other_name)
                    yield f"{name}-receiver", variant(document, path, another_receiver)
                elif row["kind"] == "stmt" and row.get("arg0") == "Log" and seen:
                    local, version = list(seen.values())[-1]
                    yield f"{name}-value", variant(
                        document, path, lambda r: starts(r, f"Log({local})", single(local), [version]))


refuse_all("channel", forged)
