#!/usr/bin/env python3
"""Mandatory compile-only source rejection: no target build or execution."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import subprocess
import sys

def sha(data):
    return hashlib.sha256(data).hexdigest()

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, required=True)
    parser.add_argument("--native", type=Path, default=Path("bin/pgy"))
    parser.add_argument("--driver", type=Path, default=Path("bin/pgy-self-driver"))
    parser.add_argument("--work", type=Path, required=True)
    args = parser.parse_args()
    root = args.root.resolve()
    native, driver = [(root / p).resolve() for p in (args.native, args.driver)]
    machine = driver.with_name(driver.name + ".machine-layer-manifest.json")
    work = args.work
    if work.is_absolute() or not work.parts or work.parts[0] != ".tmp" or ".." in work.parts:
        parser.error("work must be a fresh relative .tmp directory")
    out = root / work
    if out.exists():
        parser.error("work must not exist")
    out.mkdir(parents=True)
    fixture = Path("tests/self_hosted/parity/fixture/memory_algorithm_negative")
    registry = root / fixture / "expected_refusals.json"
    expected_names = {"persistent_explicit_drop_invalid.pgy", "robinhood_rebind_unproved_invalid.pgy", "forwarded_set_drop.pgy"}
    receipt = {"schema": "pergyra.memory-algorithm-negative.v1",
               "scope": "compile-only; never execute or link fixture programs",
               "success": False, "rows": {}, "failures": []}
    def checkpoint():
        (out / "receipt.json").write_text(json.dumps(receipt, indent=2) + "\n")
    checkpoint()
    try:
        receipt.update({key: sha(path.read_bytes()) for key, path in
                        (("native_sha", native), ("driver_sha", driver),
                         ("machine_manifest_sha", machine), ("registry_sha", registry))})
        entries = json.loads(registry.read_text())
        if (len(entries) != len(expected_names) or
                {e["source"] for e in entries} != expected_names or
                {p.name for p in (root / fixture).glob("*.pgy")} != expected_names):
            raise ValueError("negative inventory differs")
        inputs = []
        for entry in entries:
            src = fixture / entry["source"]
            if (root / src).is_symlink() or sha((root / src).read_bytes()) != entry["sha256"]:
                raise ValueError("negative fixture bytes drifted: " + str(src))
            if (entry["native_error_count"] < 1 or
                    entry["selfhost_code"] != "borrow_boundary_escape" or
                    not entry["native_expected"] or not entry["selfhost_expected"]):
                raise ValueError("missing rejection contract")
            inputs.append((src, entry))
    except (OSError, ValueError, KeyError, TypeError) as exc:
        receipt["failures"].append({"kind": "input_or_toolchain_failure", "detail": str(exc)})
        checkpoint()
        return 1
    for src, entry in inputs:
        name = src.stem
        folder = out / name
        folder.mkdir()
        rel = folder.relative_to(root)
        row = {"source_sha": entry["sha256"], "legs": {}}
        receipt["rows"][name] = row
        # All commands are explicit compile/emit-only routes. The default
        # driver writes source C (or a diagnostic) to stdout, not an executable.
        commands = [
            ("native-C", [native, "--native-pipeline", src, "--emit-c", "-o", rel/"native.c"], folder/"native.c", True),
            ("native-LLVM", [native, "--native-pipeline", src, "--emit-llvm", "-o", rel/"native.ll"], folder/"native.ll", True),
            ("native-MIR", [native, "--native-pipeline", "--mir-json", src], None, True),
            ("source-MIR", [driver, "--emit-mir-json-verified", src, "-o", rel/"source.mir.json"], folder/"source.mir.json", False),
            ("source-C", [driver, "--emit-c-artifact-verified", src, rel/"source.c"], folder/"source.c", False),
            ("default-C", [driver, src], None, False),
            ("source-LLVM", [driver, "--emit-source-llvm-ir-verified", src, "-o", rel/"source.ll"], folder/"source.ll", False),
        ]
        for label, command, artifact, is_native in commands:
            cmd = list(map(str, command))
            (folder / (label + ".command.json")).write_text(json.dumps(cmd) + "\n")
            try:
                p = subprocess.run(cmd, cwd=root, capture_output=True, timeout=120)
                status, stdout, stderr = p.returncode, p.stdout, p.stderr
            except subprocess.TimeoutExpired as exc:
                status, stdout, stderr = 124, exc.stdout or b"", exc.stderr or b""
            except OSError as exc:
                status, stdout, stderr = 127, b"", str(exc).encode()
            (folder / (label + ".stdout")).write_bytes(stdout)
            (folder / (label + ".stderr")).write_bytes(stderr)
            (folder / (label + ".exit")).write_text(str(status) + "\n")
            published = artifact is not None and artifact.exists()
            if is_native:
                lines = stderr.decode(errors="replace").splitlines()
                errors = [line for line in lines if line.startswith("[ERROR]")]
                expected = re.compile(r"\[ERROR\] [0-9]+:[0-9]+ - " + re.escape(entry["native_expected"]))
                # Reject unrelated parse/IO failures, truncated diagnostics,
                # and any stdout publication on native MIR/emit routes.
                diagnostic_ok = (not stdout and len(errors) == entry["native_error_count"]
                                 and all(expected.fullmatch(line) for line in errors)
                                 and f"pgy: {len(errors)} error(s); aborting" in lines)
            else:
                lines = stdout.decode(errors="replace").splitlines()
                # Source driver reports its structured semantic diagnostic
                # on stdout; do not mistake generated C/MIR/LLVM for refusal.
                required = ["Diagnostic: pgy.selfhost.semantic.v1", "Status: error",
                            "Stage: semantic", "Severity: error",
                            "Code: " + entry["selfhost_code"], "Facts:",
                            "- boundary: " + entry["selfhost_expected"],
                            "- type: Array<String>"]
                diagnostic_ok = (not stderr and bool(lines) and lines[0] == required[0]
                                 and all(lines.count(line) == 1 for line in required))
                if diagnostic_ok:
                    # The only allowed trailing content is the fact listing.
                    allowed = ("Reason: ", "Fix: ", "Span: ")
                    facts = lines.index("Facts:")
                    diagnostic_ok = (all(line in required or line.startswith(allowed)
                                         for line in lines[:facts])
                                     and all(line.startswith("- ") for line in lines[facts+1:]))
            ok = status == 1 and diagnostic_ok and not published
            row["legs"][label] = {"status": status, "stdout_sha": sha(stdout),
                                 "stderr_sha": sha(stderr), "artifact_present": published,
                                 "exact_semantic_refusal": ok}
            if not ok:
                receipt["failures"].append({"case": name, "leg": label,
                                            "kind": "semantic_refusal_mismatch"})
            checkpoint()
    receipt["success"] = (not receipt["failures"] and set(receipt["rows"]) ==
                          {Path(n).stem for n in expected_names} and
                          all(len(r["legs"]) == 7 and
                              all(v["exact_semantic_refusal"] for v in r["legs"].values())
                              for r in receipt["rows"].values()))
    checkpoint()
    print(json.dumps({"success": receipt["success"], "cases": len(receipt["rows"]),
                      "failures": receipt["failures"], "receipt": str(out/"receipt.json")}))
    return 0 if receipt["success"] else 1

if __name__ == "__main__":
    sys.exit(main())
