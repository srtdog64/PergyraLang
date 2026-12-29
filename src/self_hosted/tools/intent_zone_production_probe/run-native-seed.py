"""One cross-platform owner for the current-source intent production probe.

Native-seed generated probe results and installed source-MIR observations are
separate receipts. No malformed MIR reaches an emission or execution route.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parents[4]
PROBE = Path(__file__).with_name("main.pgy")
FIXTURE = ROOT / "tests/self_hosted/parity/fixture/intent_guard_post_compensation_execution.pgy"
BOUNDARY = ROOT / "tests/self_hosted/parity/mir/full_mir_phase_process_owner.py"
EXPECTED = ["actual source DIR -> canonical RIR evidence accepted",
            "production absence/stale and retagged or wrong-alias cleanup refused"]


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def record(path, payload):
    with path.open("x", encoding="utf-8") as stream:
        json.dump(payload, stream, indent=2)
        stream.write("\n")


def checkout_relative(path, root=ROOT):
    # The installed runtime accepts checkout-local relative paths by default.
    # Validate before creating anything and never widen that runtime policy.
    path = Path(path)
    if ".." in path.parts:
        raise ValueError(f"checkout path contains parent traversal: {path}")
    absolute = path.absolute()
    try:
        absolute.relative_to(root)
        return absolute.resolve().relative_to(root)
    except ValueError as error:
        raise ValueError(f"path escapes the checkout: {path}") from error


def run(label, command, evidence, cwd, limit=180, heavy=False, output=None):
    command = [str(item) for item in command]
    stdout = output or evidence / (label + ".stdout")
    stderr = evidence / (label + ".stderr")
    payload = {"command": command, "cwd": str(cwd), "timeout_seconds": limit,
               "peak_scope": "not measured", "exit_code": None}
    if heavy and sys.platform == "linux":
        # Existing full-MIR owner bounds this compile and drains the child group.
        # GNU time records max individual RSS, NOT concurrent tree RSS.
        peak = evidence / (label + ".time.txt")
        phase = evidence / (label + ".process.json")
        command = ["/usr/bin/time", "-v", "-o", str(peak), sys.executable,
                   str(BOUNDARY), "--receipt", str(phase), "--", *command]
        payload.update(peak_scope="GNU time maximum RSS, not simultaneous tree RSS",
                       process_receipt=str(phase), peak_receipt=str(peak))
        payload["wrapped_command"] = command
        limit += 30  # existing owner has its own 30-minute maximum and drain
    started = time.monotonic()
    try:
        with stdout.open("xb") as out, stderr.open("xb") as err:
            result = subprocess.run(command, cwd=cwd, stdout=out, stderr=err,
                                    timeout=limit, check=False)
        payload["exit_code"] = result.returncode
        if result.returncode:
            raise RuntimeError(f"{label}: exit {result.returncode}; see {stderr}")
    finally:
        payload["wall_seconds"] = time.monotonic() - started
        for key, path in [("stdout_sha256", stdout), ("stderr_sha256", stderr)]:
            if path.is_file():
                payload[key] = sha(path)
        record(evidence / (label + ".receipt.json"), payload)
    return stdout


def check_installed_mir(path, special):
    data = json.loads(path.read_text(encoding="utf-8-sig"))
    intents = [row for row in data["routines"] if row.get("kind") == "intent"]
    if len(intents) != 1 or intents[0].get("name") != "RunWorkflow":
        raise RuntimeError("installed canonical intent fixture changed")
    blocks = [row for row in intents[0]["blocks"] if row.get("intent_block_role") == "invalidation"]
    if len(blocks) != 1:
        raise RuntimeError("installed canonical invalidation block changed")
    selected = []
    for block in intents[0]["blocks"]:
        for row in block["instructions"]:
            if row.get("name") != "DetachInvalidation":
                continue
            binding = row.get("binding_source_syntax_id", 0)
            if block.get("intent_block_role") != "invalidation" or row.get("kind") != "cleanup" or type(binding) is not int or binding != 0:
                raise RuntimeError("installed canonical detach role/kind/nonbinder identity differs")
            selected.append(row)
    steps = [(row.get("arg0"), row.get("arg1"), row.get("slot_anchor"), row.get("source_type"))
             for row in selected]
    expected = [("work", "ZoneHandle", "work", "AST_INTENT_INVOLVES"),
                ("shadow_work", "ZoneHandle", "shadow_work", "AST_INTENT_INVOLVES"),
                ("work", "ZoneHandle" if special else "ForwardA", "work", "AST_INTENT_STEP"),
                ("work", "ForwardB", "work", "AST_INTENT_STEP")]
    if steps != expected:
        raise RuntimeError(f"installed canonical cleanup sequence drift: {steps!r}")
    all_rows = [(block.get("intent_block_role"), row) for block in intents[0]["blocks"] for row in block["instructions"]]
    binding_ids = []
    for alias in ["work", "shadow_work"]:
        pair = []
        for name in ["IntentBinding", "IntentParticipant"]:
            hits = [(role, row) for role, row in all_rows if row.get("name") == name and row.get("arg0") == alias]
            if len(hits) != 1:
                raise RuntimeError(f"installed canonical zone binder/mirror count differs: {alias}/{name}")
            role, row = hits[0]
            anchor = "participant" if name == "IntentBinding" else "RunWorkflow"
            if role not in ("entry", "body") or row.get("kind") != "stmt" or row.get("slot_anchor") != anchor or row.get("arg1") != "WorkflowZone" or row.get("source_type") != "AST_INTENT_INVOLVES":
                raise RuntimeError(f"installed canonical zone binder/mirror mismatch: {alias}/{name}")
            binding = row.get("binding_source_syntax_id")
            if type(binding) is not int or binding <= 0:
                raise RuntimeError("installed canonical resource binding identity missing")
            pair.append(binding)
        if pair[0] != pair[1]:
            raise RuntimeError("installed canonical binder/mirror identity differs")
        binding_ids.append(pair[0])
    if binding_ids[0] == binding_ids[1]:
        raise RuntimeError("installed distinct zone resources share identity")
    return steps, binding_ids


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--seed", type=Path, required=True)
    parser.add_argument("--driver", type=Path, help="same-run installed driver (required by official shard)")
    parser.add_argument("--scratch", type=Path, required=True)
    parser.add_argument("--backends", nargs="+", choices=["c", "llvm"], default=["c", "llvm"])
    args = parser.parse_args()
    if len(set(args.backends)) != len(args.backends):
        parser.error("duplicate backend")
    seed = args.seed.resolve(strict=True)
    driver = args.driver.resolve(strict=True) if args.driver else None
    try:
        scratch = ROOT / checkout_relative(args.scratch)
    except ValueError as error:
        parser.error(str(error))
    scratch.mkdir(parents=True, exist_ok=True)
    work = Path(tempfile.mkdtemp(prefix="run.", dir=ROOT / checkout_relative(scratch)))
    checkout_relative(work)
    print(f"[intent-zone-source] evidence: {work}", flush=True)
    suffix = ".exe" if os.name == "nt" else ""
    text = FIXTURE.read_text(encoding="utf-8")
    anchor = "step ForwardA {"
    if text.count(anchor) != 1:
        raise RuntimeError("fixture rename anchor drifted")
    variant = work / "zone-named-step.pgy"
    variant.write_text(text.replace(anchor, "step ZoneHandle {"), encoding="utf-8", newline="\n")
    record(work / "inputs.json", {"seed_sha256": sha(seed), "driver_sha256": sha(driver) if driver else None,
                                 "probe_sha256": sha(PROBE), "fixture_sha256": sha(FIXTURE),
                                 "variant_sha256": sha(variant), "backends": args.backends})
    source_cases = [("ordinary", FIXTURE), ("zone-named", variant)]
    for kind, source in source_cases:
        ast = work / (kind + ".ast")
        run("parser-" + kind, [seed, source, "--native-pipeline", "--ast"], work, ROOT, output=ast)
        if not ast.stat().st_size:
            raise RuntimeError("empty parser AST")
        if driver:
            mir = work / (kind + ".installed.mir.json")
            run("installed-" + kind, [driver, "--emit-mir-json-verified",
                checkout_relative(source).as_posix(), "-o", checkout_relative(mir).as_posix()], work, ROOT)
            steps, binding_ids = check_installed_mir(mir, kind == "zone-named")
            record(work / (kind + ".installed-evidence.json"),
                   {"driver_sha256": sha(driver), "source_sha256": sha(source),
                    "mir_sha256": sha(mir), "cleanup_rows": steps, "zone_binding_ids": binding_ids})
    for backend in args.backends:
        executable = work / ("producer-" + backend + suffix)
        run("seed-compile-" + backend, [seed, PROBE, "--native-pipeline", "--backend=" + backend,
            "-o", executable], work, ROOT, limit=1800, heavy=True)
        for kind, source in source_cases:
            # The native text dump is diagnostic only. The probe uses the
            # real source parser, including its expression graph and locations.
            source_path = checkout_relative(source).as_posix()
            ast = work / (kind + ".ast")
            result = run("seed-probe-" + backend + "-" + kind,
                         [executable, source_path], work, ROOT)
            if result.read_text(encoding="utf-8").splitlines() != EXPECTED:
                raise RuntimeError("production validator assertions or diagnostics drifted")
            record(work / (backend + "-" + kind + ".probe-evidence.json"),
                   {"seed_sha256": sha(seed), "probe_binary_sha256": sha(executable),
                    "source_path": source_path, "source_sha256": sha(source),
                    "diagnostic_parser_ast_sha256": sha(ast), "stdout_sha256": sha(result)})
    record(work / "PASS.json", {"native_seed_probe_backends": args.backends,
                               "installed_source_mir": bool(driver), "fixtures": 2})
    if driver:
        print("[intent-zone-source] native-seed production validator and installed source-MIR checks: PASS")
    else:
        print("[intent-zone-source] native-seed production validator only: PASS (installed source-MIR not requested)")


if __name__ == "__main__":
    main()
