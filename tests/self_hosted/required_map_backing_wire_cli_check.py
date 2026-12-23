#!/usr/bin/env python3
"""Check ordinary verified source MIR artifacts from the exact prior targeted.py cases.

Pass the actual target directory containing fresh-string.mir, fresh-bool.mir,
rebind-bool.mir and the expected-refusal paths. This does not infer native
admission or run a target program; the command/exit receipts are separate.
"""
import json
import pathlib
import sys

root = pathlib.Path(sys.argv[1])
field = "required_map_backing_facets"
string = json.loads((root / "fresh-string.mir").read_text())
wire = string[field]
assert wire["schema"] == "pgy.mir.required-map-backing.v1"
assert wire["row_count"] == 2 and len(wire["rows"]) == 2
assert wire["source_digest"] > 0 and wire["source_graph_count"] > 0
assert wire["collection_digest"] >= 0
assert wire["rows"] == [
    {"routine_id": 9, "formal_id": 11, "parameter_index": 0, "required": 0,
     "mask": 0, "array_preserved": 3, "instruction_id": 1, "lane": 0,
     "graph_digest": 1332260414, "formal_leaf_offset": 4, "dependency_formal": 0},
    {"routine_id": 17, "formal_id": 19, "parameter_index": 0, "required": 1,
     "mask": 0, "array_preserved": 3, "instruction_id": 0, "lane": 0,
     "graph_digest": 1184773314, "formal_leaf_offset": 2, "dependency_formal": 11},
]
# Source-owner metadata must not manufacture old authoritative flow summaries.
for routine in string["routines"]:
    if routine["source_syntax_id"] in (9, 17):
        assert "function_param_flow_summaries" not in routine
        assert "function_param_flow_summary_count" not in routine
for case in ("fresh-bool", "rebind-bool"):
    assert field not in json.loads((root / f"{case}.mir").read_text())
for case in ("rebind-string", "foreign-string"):
    assert not (root / f"{case}.mir").exists()
print("source MIR required-backing producer shape: exact row identity, unknown absence, refused outputs absent")
