"""Refusal-only mutations of admitted Intent program MIR.

usage: intent_program_mir_mutations.py legacy|composite|nested|guard|schedule|fresh SOURCE OUTPUT_DIR

Each mutation leaves MIR that no backend may emit. The shell gate asserts a
controlled failure without an artifact; no mutated program is run. Removing a
whole optional carrier (a compensation, a priority, one invalidation detach) or
editing only a text mirror of a graph leaves a coherent program under graph
authority, so those are not refusal inputs.
"""
import copy
import json
import os
import sys

family, source, output_dir = sys.argv[1:]
with open(source, encoding="utf-8-sig") as stream:
    baseline = json.load(stream)

def intent_rows(document):
    routine = next(row for row in document["routines"]
                   if row.get("kind") == "intent")
    return [instruction for block in routine["blocks"]
            for instruction in block["instructions"]]


def intent_block(document, role):
    routine = next(row for row in document["routines"] if row.get("kind") == "intent")
    return next(block for block in routine["blocks"] if block.get("intent_block_role") == role)


def bindings(document):
    return [row for row in intent_rows(document) if row.get("name") == "IntentBinding"]


def mirror(document, binding):
    kind = "IntentParticipant" if binding["slot_anchor"] == "participant" else "IntentValue"
    return next(row for row in intent_rows(document)
                if row.get("name") == kind and row.get("arg0") == binding["arg0"])


def write(name, mutate):
    document = copy.deepcopy(baseline)
    mutate(document)
    path = os.path.join(output_dir, name + ".mir.json")
    with open(path, "w", encoding="utf-8", newline="\n") as stream:
        json.dump(document, stream, separators=(",", ":"))
        stream.write("\n")

def duplicate_mode(document):
    routine = next(row for row in document["routines"]
                   if row.get("kind") == "intent")
    block = routine["blocks"][0]
    row = next(item for item in block["instructions"]
               if item.get("name") == "IntentMode")
    duplicate = copy.deepcopy(row)
    duplicate["id"] = 999991
    block["instructions"].insert(2, duplicate)

def invalid_priority(document):
    row = next(item for item in intent_rows(document)
               if item.get("name") == "IntentEval" and
               item.get("arg0") == "priority")
    row["expr0"] = "not-an-int"
    row["expr0_graph"]["nodes"][0]["text"] = "not-an-int"

def drift_zone_field(document):
    zone = next(row for row in document["decls"]
                if row.get("nominal_kind") == "zone")
    zone["fields"][0]["name"] = "other_counter"


def crossed_cleanup_roles(document):
    rollback = intent_block(document, "rollback")
    invalidation = intent_block(document, "invalidation")
    rollback["intent_block_role"], invalidation["intent_block_role"] = "invalidation", "rollback"


def main_call_nodes(document):
    routine = next(row for row in document["routines"] if row["name"] == "Main")
    return routine["blocks"][0]["instructions"][2]["expr0_graph"]["nodes"]


def crossed_formal_order(document):
    routine = next(row for row in document["routines"] if row.get("kind") == "intent")
    rows = routine["blocks"][0]["instructions"]
    positions = [index for index, row in enumerate(rows) if row.get("name") == "IntentBinding"]
    assert len(positions) == 2
    first, second = positions
    rows[first], rows[second] = rows[second], rows[first]


def crossed_call_arguments(document):
    nodes = main_call_nodes(document)
    nodes[2]["text"], nodes[4]["text"] = nodes[4]["text"], nodes[2]["text"]


def duplicate_binding_id(document):
    first, second = bindings(document)
    second["binding_source_syntax_id"] = first["binding_source_syntax_id"]
    mirror(document, second)["binding_source_syntax_id"] = first["binding_source_syntax_id"]


def crossed_mirror_id(document):
    first, second = bindings(document)
    mirror(document, first)["binding_source_syntax_id"] = second["binding_source_syntax_id"]


def orphan_binding_mirror(document):
    routine = next(row for row in document["routines"] if row.get("kind") == "intent")
    duplicate = copy.deepcopy(mirror(document, bindings(document)[0]))
    duplicate["id"] = 999992
    duplicate["arg0"] = "orphan"
    routine["blocks"][0]["instructions"].insert(2, duplicate)


def nonbinding_identity(document):
    row = next(item for item in intent_rows(document) if item.get("name") == "CommitIntent")
    row["binding_source_syntax_id"] = bindings(document)[0]["binding_source_syntax_id"]


def completion(document):
    return next(row for row in intent_rows(document)
                if row.get("name") == "IntentCheck" and row.get("arg0") == "success")


def completion_unknown_field(document):
    nodes = completion(document)["expr0_graph"]["nodes"]
    next(node for node in nodes if node.get("text") == "value")["text"] = "unknown_value"


def completion_wrong_operator(document):
    nodes = completion(document)["expr0_graph"]["nodes"]
    next(node for node in nodes if node.get("kind") == "greater")["kind"] = "add"


def legacy():
    # Positive IDs originate in each producer; agreement is relational, not an
    # assertion that different parsers assign the same numeric source IDs.
    baseline_bindings = bindings(baseline)
    assert len(baseline_bindings) == 2
    baseline_ids = [row["binding_source_syntax_id"] for row in baseline_bindings]
    assert all(type(value) is int and value > 0 for value in baseline_ids)
    assert len(set(baseline_ids)) == len(baseline_ids)
    assert all(mirror(baseline, row)["binding_source_syntax_id"] == row["binding_source_syntax_id"]
               for row in baseline_bindings)
    for routine in baseline["routines"]:
        roles = [block.get("intent_block_role") for block in routine["blocks"]]
        if routine.get("kind") == "intent":
            assert all(role in ("entry", "body", "cleanup", "rollback", "invalidation", "execution", "mirror") for role in roles)
            assert all(roles.count(role) == 1 for role in ("entry", "cleanup", "rollback", "invalidation"))
        else:
            assert all(role is None for role in roles)
    for name, mutation in (
        ("completion-missing-graph", lambda d: completion(d).pop("expr0_graph")),
        ("completion-unknown-field", completion_unknown_field),
        ("completion-wrong-operator", completion_wrong_operator),
        ("old-subject-wire", lambda d: d["decls"][0].update(kind="subject")),
        ("crossed-nominal-kind", lambda d: d["decls"][0].update(nominal_kind="class")),
        ("duplicate-mode", duplicate_mode),
        ("invalid-priority", invalid_priority),
        ("zone-field-drift", drift_zone_field),
        ("missing-call-target-id", lambda d: main_call_nodes(d)[1].update(call_target_syntax_id=0)),
        ("crossed-call-target-id", lambda d: main_call_nodes(d)[1].update(
            call_target_syntax_id=next(r["source_syntax_id"] for r in d["routines"] if r["kind"] == "method"))),
        ("crossed-call-binder-id", lambda d: main_call_nodes(d)[0].update(
            binding_syntax_id=next(r["source_syntax_id"] for r in d["routines"] if r["kind"] == "method"))),
        ("crossed-formal-order", crossed_formal_order),
        ("crossed-call-arguments", crossed_call_arguments),
        ("missing-binding-id", lambda d: bindings(d)[0].pop("binding_source_syntax_id")),
        ("zero-binding-id", lambda d: bindings(d)[0].update(binding_source_syntax_id=0)),
        ("string-binding-id", lambda d: bindings(d)[0].update(binding_source_syntax_id="17")),
        ("duplicate-binding-id", duplicate_binding_id),
        ("crossed-mirror-id", crossed_mirror_id),
        ("missing-mirror-id", lambda d: mirror(d, bindings(d)[0]).pop("binding_source_syntax_id")),
        ("orphan-binding-mirror", orphan_binding_mirror),
        ("nonbinding-identity", nonbinding_identity),
        ("missing-block-role", lambda d: intent_block(d, "entry").pop("intent_block_role")),
        ("mistyped-block-role", lambda d: intent_block(d, "entry").update(intent_block_role=0)),
        ("unknown-block-role", lambda d: intent_block(d, "entry").update(intent_block_role="unknown")),
        ("duplicate-root-block-role", lambda d: intent_block(d, "cleanup").update(intent_block_role="entry")),
        ("crossed-cleanup-block-role", crossed_cleanup_roles),
        ("cyclic-body-block-role", lambda d: intent_block(d, "entry").update(succ_true=intent_block(d, "entry")["id"])),
        ("nonintent-block-role", lambda d: next(r for r in d["routines"] if r["name"] == "Main")["blocks"][0].update(intent_block_role="entry")),
    ):
        write(name, mutation)

    # A JSON object cannot model a duplicate key; encode this refusal input directly.
    wire = json.dumps(baseline, separators=(",", ":"))
    field = '"binding_source_syntax_id":' + str(baseline_ids[0])
    assert field in wire
    with open(os.path.join(output_dir, "duplicate-binding-key.mir.json"), "w",
              encoding="utf-8", newline="\n") as stream:
        stream.write(wire.replace(field, field + "," + field, 1) + "\n")
    role_field = '"intent_block_role":"entry"'
    assert role_field in wire
    with open(os.path.join(output_dir, "duplicate-block-role-key.mir.json"), "w",
              encoding="utf-8", newline="\n") as stream:
        stream.write(wire.replace(role_field, role_field + "," + role_field, 1) + "\n")


def routine(document, name):
    return next(row for row in document["routines"] if row["name"] == name)


def direct_calls(document, name):
    return [node for row in document["routines"] for block in row["blocks"]
            for instruction in block["instructions"]
            for graph_name in ("expr0_graph", "expr1_graph")
            for graph in [instruction.get(graph_name)] if graph is not None
            for node in graph["nodes"]
            if node.get("call_target_kind") == "direct" and node.get("call_target_name") == name]


def crosswire_observability_id(document, target, donor, count):
    targets, donors = direct_calls(document, target), direct_calls(document, donor)
    assert len(targets) == count and len(donors) == count
    targets[0]["runtime_call_abi_id"] = donors[0]["runtime_call_abi_id"]


def composite():
    def duplicate_mode(document):
        block = routine(document, "ProcessOrder")["blocks"][0]["instructions"]
        block.insert(2, copy.deepcopy(next(row for row in block if row["name"] == "IntentMode")))

    def drift_zone_slot(document):
        zone = next(row for row in document["decls"] if row["name"] == "OrderZone")
        zone["fields"][0]["field_kind"] = "field"

    for name, mutation in (
        ("duplicate-mode", duplicate_mode),
        ("zone-slot-drift", drift_zone_slot),
        ("observability-id-crosswire", lambda d: crosswire_observability_id(
            d, "IntentLastName", "IntentLastStepCount", 1)),
    ):
        write(name, mutation)


def nested():
    def drift_priority_graph(document):
        block = routine(document, "InnerPriority")["blocks"][0]["instructions"]
        row = next(row for row in block if row["name"] == "IntentEval" and row["arg0"] == "priority")
        row["expr0_graph"]["nodes"][0]["text"] = "wrongPriority"

    def duplicate_source_identity(document):
        routine(document, "InnerPriority")["source_syntax_id"] = routine(
            document, "OuterPriority")["source_syntax_id"]

    def crosswire_action_name(document):
        rows = [row for block in routine(document, "OuterPriority")["blocks"]
                for row in block["instructions"]]
        row = next(row for row in rows if row["name"] == "IntentEval" and row["arg0"] == "child-intent")
        row["expr0"] = row["expr0"].replace("InnerPriority", "OuterPriority")
        for node in row["expr0_graph"]["nodes"]:
            node["text"] = node["text"].replace("InnerPriority", "OuterPriority")
            if node["call_target_name"] == "InnerPriority":
                node["call_target_name"] = "OuterPriority"

    for name, mutation in (
        ("priority-graph-drift", drift_priority_graph),
        ("duplicate-source-identity", duplicate_source_identity),
        ("method-owner-crosswire", lambda d: routine(d, "Capture").update(owner="WrongProbe")),
        ("receiver-source-identity-zero",
         lambda d: routine(d, "Capture")["params"][0].update(source_syntax_id=0)),
        ("action-name-crosswire", crosswire_action_name),
        ("observability-id-crosswire", lambda d: crosswire_observability_id(
            d, "IntentActiveName", "IntentActivePriority", 2)),
    ):
        write(name, mutation)


def guard():
    def check(document, phase):
        rows = [row for row in intent_rows(document) if row.get("name") == "IntentCheck"
                and row.get("arg0") == phase and row.get("arg1") == "toast"]
        if len(rows) != 1:
            raise SystemExit(f"expected one toast {phase} check")
        return rows[0]

    def wrong_type(document):
        # Keep the text mirror and change only the executable comparison.
        nodes = check(document, "guard")["expr0_graph"]["nodes"]
        next(node for node in nodes if node["kind"] == "greater")["kind"] = "add"

    def premature_outcome(document):
        # A valid Bool result in expect is still out of scope for guard.
        outcome = check(document, "expect")
        check(document, "guard").update(expr0=outcome["expr0"], expr0_graph=outcome["expr0_graph"])

    write("guard-current-outcome", premature_outcome)
    write("guard-non-bool", wrong_type)
    write("duplicate-guard", lambda document: check(document, "expect").update(arg0="guard"))


def fresh():
    def actuals(document):
        main = next(r for r in document["routines"] if r["name"] == "Main")
        call = next(i for b in main["blocks"] for i in b["instructions"]
                    if (i.get("expr0") or "").startswith("Log(Assemble("))
        nodes = call["expr0_graph"]["nodes"]
        return [n for n in nodes if n["kind"] == "call_argument" and
                n["text"].startswith("Assemble(") and nodes[n["right"]]["text"].startswith("Scout(")]

    def share_storage(document):
        first, second = actuals(document)
        if first["right"] == second["right"]:
            raise SystemExit("fresh participants lost distinct storage")
        second["right"] = first["right"]

    write("shared-fresh-argument", share_storage)


def schedule():
    def phase(document, name, step):
        return [r for r in intent_rows(document) if r.get("name") == name
                and r.get("arg1") == step and (name != "IntentEval" or r["arg0"] == "on")]

    def actions(document):
        return phase(document, "IntentEval", "start")

    def participants(document):
        return phase(document, "IntentWho", "start")

    def target(row):
        return next(n for n in row["expr0_graph"]["nodes"] if n.get("call_target_syntax_id", 0) > 0)

    if [r["arg0"] for r in participants(baseline)] != ["ally", "extra", "lead"]:
        raise SystemExit("participant order changed")
    if [target(r)["call_target_name"] for r in actions(baseline)] != [
            "Runner_Mark", "Runner_Mark", "Runner_Finish"]:
        raise SystemExit("repeated call identities drifted")

    def reversed_ids(document):
        a, b, _ = actions(document)
        a["id"], b["id"] = b["id"], a["id"]

    def wrong_target(document):
        _, second, third = actions(document)
        target(second)["call_target_syntax_id"] = target(third)["call_target_syntax_id"]

    def authorities(document):
        return phase(document, "IntentAuthorizedBy", "start")

    def role(document):
        return next(d for d in document["decls"] if d.get("kind") == "role" and d["name"] == "RunnerLicense")

    if [r["arg0"] for r in authorities(baseline)] != ["lead", "ally"] or role(baseline)["for_type"] != "Runner":
        raise SystemExit("authority or role identity changed")

    write("role-on-zone", lambda d: role(d).update(for_type="Course"))
    write("duplicate-authority", lambda d: authorities(d)[1].update(arg0="lead"))
    write("unlicensed-slot", lambda d: authorities(d)[1].update(arg0="extra"))
    write("duplicate-who", lambda d: participants(d)[1].update(arg0="ally"))
    write("zone-in-who", lambda d: participants(d)[0].update(arg0="course"))
    write("crossed-step", lambda d: actions(d)[1].update(slot_anchor="finish"))
    write("duplicate-action-id", lambda d: actions(d)[1].update(id=actions(d)[0]["id"]))
    write("reordered-action-ids", reversed_ids)
    write("crossed-action-target", wrong_target)


{"legacy": legacy, "composite": composite, "nested": nested,
 "guard": guard, "schedule": schedule, "fresh": fresh}[family]()
