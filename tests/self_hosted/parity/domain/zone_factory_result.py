#!/usr/bin/env python3
"""A fresh result lives in its caller. A borrowed return never does."""
import json
from pathlib import Path
import tempfile

from imported_zone_authority import ROOT, invoke, run


def check(directory):
    fixture = ROOT / "tests/self_hosted/fixtures"
    source = (fixture / "domain_runtime_zone_factory_result.pgy").read_text()
    entry = directory / "pair.pgy"
    entry.write_text(source)
    invoke(directory, "--emit-mir-json-verified", entry.name, "-o", "pair.json")
    document = json.loads((directory / "pair.json").read_text())
    expected = "2\n10\n20\n2\n"
    instructions = {r["name"]: [i for b in r["blocks"] for i in b["instructions"]]
                    for r in document["routines"]}
    # A well-typed call returning the same zone is not a constructor.
    # Replacing one branch tests the backend independently of source admission.
    call = next(i for i in instructions["Main"] if i["kind"] == "def")
    branch = next(i for i in instructions["Make"] if i["kind"] == "return")
    for key in ("expr0", "expr0_graph"):
        branch[key] = call[key]
    (directory / "forwarded.json").write_text(json.dumps(document, separators=(",", ":")))
    for backend, ext in (("c", "c"), ("llvm", "ll")):
        output = "source." + ext
        if backend == "c":
            invoke(directory, "--emit-c-artifact-verified", entry.name, output)
        else:
            invoke(directory, "--emit-source-llvm-ir-verified", entry.name, "-o", output)
        run(directory, backend, output, expected)
        option = "--mir-json-backend=" + backend
        invoke(directory, option, "pair.json", "-o", "direct." + ext)
        run(directory, backend, "direct." + ext, expected)
        log = invoke(directory, option, "forwarded.json", "-o", "bad." + ext, success=False)
        assert "failed=program-extension" in log, log
        assert not (directory / ("bad." + ext)).exists()
    early = "return Circuit(Meter(20), Meter(v));"
    cases = [
        (source.replace(early, "let old = Circuit(Meter(20), Meter(v)); return old;"), 12, "return"),
        (source.replace(early, "return Make(v);"), 12, "return"),
        (source.replace(early, "let old = Meter(20); return Circuit(old, Meter(v));"), 12, "return"),
        (source.replace(early, "let old = Circuit(Meter(20), Meter(v)); return Circuit(old.left, Meter(v));"), 12, "return"),
        (source.replace(early, "let old = Circuit(Meter(20), Meter(v)); return Circuit(Meter(v), old.left);"), 12, "return"),
        ((fixture / "domain_runtime_zone_return_rejected.pgy").read_text(), 11, "return"),
        ((fixture / "domain_runtime_world_zone_return_rejected.pgy").read_text(), 13, "func"),
    ]
    for invalid, line, token in cases:
        entry.write_text(invalid)
        for args in (("--emit-mir-json-verified", entry.name, "-o", "bad.json"),
                     ("--emit-c-artifact-verified", entry.name, "bad.c"),
                     ("--emit-source-llvm-ir-verified", entry.name, "-o", "bad.ll")):
            log = invoke(directory, *args, success=False)
            assert "Code: zone_value_copy_requires_transfer" in log, log
            column = invalid.splitlines()[line - 1].index(token) + 1
            assert f"Span: pair.pgy:{line}:{column}\n" in log, log
            assert not (directory / args[-1]).exists()


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as temp:
        check(Path(temp))
    print("zone factory source and MIR C/LLVM PASS")
