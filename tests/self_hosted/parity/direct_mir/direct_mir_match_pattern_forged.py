"""Match case rows that no longer say what the routine needs.

A routine that returns from every arm of a match without a default relies on
its cases to cover the enum. The changed rows name an unknown variant, leave
one out, put a condition on a case the cover needs, carry a condition whose
graph is missing or is not a Bool, or leave out a value the condition reads.
"""
import copy

from direct_mir_forged_rows import refuse_all, variant


def cases(routine):
    for at, block in enumerate(routine["blocks"]):
        for row, instruction in enumerate(block["instructions"]):
            if instruction.get("source_type") == "AST_MATCH_CASE":
                yield at, row, instruction


def covered(routine, found):
    """No code follows the last case's false edge: the cases cover the enum."""
    if routine["return"] in (None, "Void") or not found:
        return False
    after = routine["blocks"][found[-1][0]]["succ_false"]
    return not any(block["instructions"] for block in routine["blocks"] if block["id"] == after)


def variant_of(pattern):
    return pattern.split("(")[0].split(".")[-1]


def only_here(case, found):
    """The first variant of `case` is in no other case without a condition."""
    first = variant_of(case["match_patterns"][0])
    others = [other for _, _, other in found if other is not case and not other.get("expr1_graph")]
    listed = [variant_of(p) for other in others for p in other["match_patterns"]]
    return first not in listed + [variant_of(p) for p in case["match_patterns"][1:]]


def named(patterns):
    def change(row):
        row["match_patterns"] = patterns
        if row.get("match_variant"):
            row["match_variant"] = patterns[0]
    return change


def condition(text, graph):
    def change(row):
        row["expr1"] = text
        row["expr1_graph"] = copy.deepcopy(graph)
    return change


def forged(document):
    for number, routine in enumerate(document["routines"]):
        found = list(cases(routine))
        guards = [case for _, _, case in found if case.get("expr1_graph")]
        ends = covered(routine, found)
        for at, row, case in found:
            path = ("routines", number, "blocks", at, "instructions", row)
            name = f"{number}-{at}-{row}"
            patterns = case["match_patterns"]
            if case.get("match_subject_family") == "enum":
                yield f"{name}-unknown", variant(document, path, named(patterns[:-1] + ["Absent"]))
            if len(patterns) > 1 and ends and not case.get("expr1_graph") and only_here(case, found):
                yield f"{name}-left-out", variant(document, path, named(patterns[1:]))
            if guards and ends and not case.get("expr1_graph") and not case.get("match_bindings"):
                yield f"{name}-guarded", variant(
                    document, path, condition(guards[0]["expr1"], guards[0]["expr1_graph"]))
            if case.get("expr1_graph"):
                yield f"{name}-no-graph", variant(document, path, condition(case["expr1"], None))
                yield f"{name}-not-bool", variant(document, path, condition(case["expr0"], case["expr0_graph"]))
                for use in range(len(case["uses"])):
                    yield f"{name}-unread-{use}", variant(document, path, lambda row: row["uses"].pop(use))


refuse_all("match case", forged)
