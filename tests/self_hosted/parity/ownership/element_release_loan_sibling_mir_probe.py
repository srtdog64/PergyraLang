"""Failure evidence only: inspect sibling verified MIR, never a default-route proof."""
import hashlib
import json
import re
import sys
from pathlib import Path

# The small fixture already produced this sibling; no new compiler command.
MIR_LIMIT = 4 * 1024 * 1024
LOG_LIMIT = 64 * 1024
# Fixed kind tags in ast_expression_graph_owner.pgy. Other kinds stay unknown.
CALL_TAGS = {"call": 17, "call_argument": 18}


def bounded_read(path, limit):
    with Path(path).open("rb") as stream:
        data = stream.read(limit + 1)
    if len(data) > limit:
        raise ValueError("limit")
    return data


def number(value):
    return value if type(value) is int and 0 <= value <= 2147483647 else None


def unique_object(pairs):
    value = {}
    for key, item in pairs:
        if key in value:
            raise ValueError("duplicate key")
        value[key] = item
    return value


def earlier_edge_arity(node, index, count):
    arity = 0
    for edge in ("left", "right"):
        if edge not in node:
            return None
        value = node[edge]
        if value is None:
            continue
        target = number(value)
        if target is None or target >= index or target >= count:
            return None
        arity += 1
    return arity


def marker(nodes, index):
    # Wire-local spine only. Stop on irregular or excessively long structure.
    depth = 0
    while 0 <= index < len(nodes) and depth <= 64:
        node = nodes[index]
        if not isinstance(node, dict):
            break
        if node.get("kind") == "call":
            return {"wire_call_node": index, "argument_prefix_count": depth,
                    "runtime_abi_id": number(node.get("runtime_call_abi_id"))}
        if node.get("kind") != "call_argument":
            break
        previous = number(node.get("left"))
        if previous is None or previous >= index:
            break
        index = previous
        depth += 1
    return None


def lane_summary(instruction, lane, diagnostic_node):
    graph = instruction.get(f"expr{lane}_graph")
    result = {"lane": lane, "wire_node_count": None}
    if not isinstance(graph, dict) or not isinstance(graph.get("nodes"), list):
        return result
    nodes = graph["nodes"]
    result.update(wire_node_count=len(nodes), wire_root=number(graph.get("root")))
    if diagnostic_node >= len(nodes) or not isinstance(nodes[diagnostic_node], dict):
        return result
    node = nodes[diagnostic_node]
    kind = node.get("kind")
    result.update(candidate_wire_node=diagnostic_node,
                  call_kind_tag=CALL_TAGS.get(kind) if isinstance(kind, str) else None,
                  wire_edge_arity=earlier_edge_arity(node, diagnostic_node, len(nodes)),
                  runtime_abi_id=number(node.get("runtime_call_abi_id")),
                  wire_call_spine=marker(nodes, diagnostic_node))
    return result


def evidence(mir_path, log_path):
    receipt = {"scope": "sibling-verified-mir-not-default-route-identity"}
    try:
        raw = bounded_read(mir_path, MIR_LIMIT)
        receipt.update(bytes=len(raw), sha256=hashlib.sha256(raw).hexdigest())
        log = bounded_read(log_path, LOG_LIMIT)
        candidates = re.findall(rb"stage=builtin-call node=([0-9]{1,10}) row=([0-9]{1,10}) source=AST_CALL(?:\r?\n|$)", log)
        if len(candidates) != 1:
            receipt.update(status="no-unique-bounded-builtin-call-diagnostic")
            return receipt
        node, row = (number(int(value)) for value in candidates[0])
        if node is None or row is None:
            raise ValueError("coordinate")
        receipt.update(diagnostic_node=node, diagnostic_row=row)
        doc = json.loads(raw, object_pairs_hook=unique_object)
        # ProgramRoutineIndex appends instruction rows in routine/block/wire order.
        # No claim that the default route's normalized graph uses the same wire node.
        global_row = 0
        for routine_i, routine in enumerate(doc["routines"]):
            for block_i, block in enumerate(routine["blocks"]):
                for row_i, instruction in enumerate(block["instructions"]):
                    if global_row == row:
                        receipt.update(status="sibling-wire-coordinate-candidate",
                                       routine_ordinal=routine_i, block_ordinal=block_i,
                                       instruction_ordinal=row_i,
                                       wire_source_is_call=instruction.get("source_type") == "AST_CALL",
                                       lanes=[lane_summary(instruction, lane, node) for lane in (0, 1)])
                        return receipt
                    global_row += 1
        receipt.update(status="sibling-row-not-present")
        return receipt
    except (OSError, ValueError, TypeError, KeyError, AttributeError, RecursionError):
        receipt.update(status="bounded-evidence-unavailable")
        return receipt


if __name__ == "__main__":
    # Exactly one bounded structural line. Never print untrusted values or errors.
    print("sibling-mir-probe " + json.dumps(evidence(*sys.argv[1:3]), separators=(",", ":")))
