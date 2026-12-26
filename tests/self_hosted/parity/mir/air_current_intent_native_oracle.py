#!/usr/bin/env python3
"""Independent native admission and exact typed intent plan oracle."""
import json
import sys
from pathlib import Path


def load(path):
    return json.loads(Path(path).read_bytes())


def typed_plan(d):
    p = d["intent_execution"]
    steps = sorted(
        (s["step_name"], s["has_predecessor"],
         s["predecessor_step_name"] if s["has_predecessor"] else "",
         s["outcome_enum_name"], s["success_variant_index"], s["success_variant_name"],
         s["failure_variant_index"], s["failure_variant_name"], s["where_zone_name"])
        for s in p["steps"]
    )
    terminals = sorted(
        (s["role"], s["source_step_name"], s["source_variant_index"], s["source_variant_name"],
         s["result_enum_name"], s["result_variant_index"], s["result_variant_name"])
        for s in p["terminals"]
    )
    return steps, terminals


EXPECTED_TYPED = (
    [("A", False, "", "WorkflowOutcomeA", 0, "WorkflowASucceeded", 1, "WorkflowAFailed", "WorkflowZone"),
     ("B", True, "A", "WorkflowOutcomeB", 0, "WorkflowBSucceeded", 1, "WorkflowBFailed", "WorkflowZone")],
    sorted([("success", "B", 0, "WorkflowBSucceeded", "WorkflowOutcome", 0, "WorkflowCommitted"),
            ("failure", "A", 1, "WorkflowAFailed", "WorkflowOutcome", 1, "WorkflowFailedA"),
            ("failure", "B", 1, "WorkflowBFailed", "WorkflowOutcome", 2, "WorkflowFailedB")]),
)


def main(args):
    assert len(args) in (3, 4)
    label, air, mir = args[:3]
    assert label in ("ordinary", "domain", "typed", "unsupported", "no-step")
    air, mir = load(air), load(mir)
    s = air["summary"]
    assert s["mir_evidence_collection_started"] and s["mir_evidence_bound"]
    assert s["mir_evidence_binding_fingerprint"] and s["drift_count"] == 0
    assert len(air["intents"]) == {"ordinary": 0, "domain": 0, "typed": 2, "unsupported": 1, "no-step": 0}[label]
    if label == "typed":
        assert typed_plan(mir) == EXPECTED_TYPED
    elif label == "unsupported":
        intent = air["intents"][0]
        assert tuple(intent[k] for k in ("owner", "step", "failure", "sync")) == ("RunIntent", "Run", "recoverable", "sync")
        assert s["evidence_count"] == 17 and s["mir_evidence_binding_fingerprint"] == 6099031046105130546
        assert mir.get("intent_execution") is None
        rows = [f for f in mir["routines"] if f["name"] == "RunIntent"]
        assert len(rows) == 1 and rows[0]["return"] == "Bool" and rows[0]["source_syntax_id"] == 109
    elif label == "no-step":
        assert s["evidence_count"] == 6 and s["mir_evidence_binding_fingerprint"] == 16893331069687639965
        assert mir.get("intent_execution") is None
    if len(args) == 4:
        assert label == "typed" and typed_plan(load(args[3])) == EXPECTED_TYPED


if __name__ == "__main__":
    main(sys.argv[1:])
