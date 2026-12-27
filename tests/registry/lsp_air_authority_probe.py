#!/usr/bin/env python3
"""Check exact ordinary LSP diagnostics remain unchanged after authority refusal."""
import json
import subprocess
import sys

if len(sys.argv) != 2:
    raise SystemExit("usage: lsp_air_authority_probe.py PROBE")
result = subprocess.run([sys.argv[1]], capture_output=True, text=True, timeout=120)
if result.returncode != 0:
    raise SystemExit(f"probe failed: {result.returncode}\n{result.stderr}\n{result.stdout}")
if result.stderr:
    raise SystemExit(f"unexpected probe stderr: {result.stderr}")
rows = [json.loads(line) for line in result.stdout.splitlines()]
if len(rows) != 6 or not all(isinstance(r.get("diagnostics"), list) for r in rows):
    raise SystemExit("expected six diagnostic objects")
if any(r.get("uri") != "file:///authority.pgy" for r in rows):
    raise SystemExit("unexpected document identity")
code = "PGY_AIR_MEANING_ERASABLE"
for group in range(2):
    positive = rows[group * 3]["diagnostics"]
    blue = [d for d in positive if d.get("code") == code]
    ordinary = [d for d in positive if d.get("code") != code]
    if group == 0 and (not blue or any(d.get("severity") != 3 or
                 d.get("range", {}).get("start", {}).get("line", -1) < 0
                 for d in blue)):
        raise SystemExit("missing located positive BLUE advisory")
    if group == 1 and not any("declares capabilities its body never uses" in
                              d.get("message", "") for d in ordinary):
        raise SystemExit("missing nonblocking ordinary advisory control")
    if any(d.get("severity") == 1 for d in positive):
        raise SystemExit("positive fixture must be semantic-clean")
    for i, row in enumerate(rows[group * 3 + 1:group * 3 + 3], 1):
        if row["diagnostics"] != ordinary:
            raise SystemExit(f"group {group} refusal {i} changed ordinary diagnostics or emitted BLUE")
print("LSP AIR canonical authority: two positives and four checked refusals passed")
