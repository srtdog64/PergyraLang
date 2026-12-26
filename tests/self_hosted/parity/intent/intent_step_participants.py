"""Check that step-local who reaches verified MIR without losing aliases."""
import json
from pathlib import Path
import subprocess
import sys

native, driver, work = sys.argv[1:]
root = Path(work)
fixture = Path("tests/self_hosted/parity/fixture/intent_step_participants.pgy")
text = fixture.read_text(encoding="utf-8")
anchor = "who: lead, ally;"
if text.count(anchor) != 1:
    raise SystemExit("participant list anchor drifted")


def invoke(name, args, output, refusal=None):
    if output.exists():
        raise SystemExit(f"{name}: stale artifact")
    flag = [] if args[0] == "--emit-c-artifact-verified" else ["-o"]
    proc = subprocess.run([driver, *args, *flag, output.as_posix()],
                          capture_output=True, timeout=120)
    diagnostic = (proc.stdout + proc.stderr).decode("utf-8", errors="replace")
    if refusal is None:
        if proc.returncode or not output.is_file() or not output.stat().st_size:
            raise SystemExit(f"{name}: no successful artifact: {diagnostic}")
    elif proc.returncode != 1 or output.exists() or refusal not in diagnostic:
        raise SystemExit(f"{name}: wrong refusal or artifact published: {diagnostic}")


def produce(name, source, refusal=None):
    path = root / f"{name}.pgy"
    path.write_text(source, encoding="utf-8", newline="\n")
    output = root / f"{name}.mir.json"
    invoke(name, ["--emit-mir-json-verified", path.as_posix()], output, refusal)
    return output


def participants(path):
    document = json.loads(path.read_text(encoding="utf-8-sig"))
    return [(row["arg0"], row["arg1"], row["slot_anchor"])
            for routine in document["routines"] if routine["kind"] == "intent"
            for block in routine["blocks"] for row in block["instructions"]
            if row.get("name") == "IntentWho"]


for case, source, aliases in [
    ("raid", text, ["lead", "ally"]),
    ("reordered", text.replace(anchor, "who: ally, /* actor */ lead;"), ["ally", "lead"]),
    ("default", text.replace(anchor, "").replace("step award", anchor + "\n    step award"),
     ["lead", "ally"]),
    ("override", text.replace("step award", "who: ally;\n    step award"), ["lead", "ally"]),
]:
    mir = produce(case, source)
    if participants(mir) != [(alias, "award", "award") for alias in aliases]:
        raise SystemExit(f"{case}: lost, reordered or detached participant facts")

for case, clause, refusal in [
    ("empty", "who: ;", "Code: expected_token"),
    ("trailing", "who: lead,;", "Code: expected_token"),
    ("numeric", "who: lead, 42;", "Code: expected_token"),
    ("duplicate", "who: lead; who: ally;", "Code: declaration_clause_duplicate"),
    ("unknown", "who: lead, missing;", "who participant is unresolved"),
]:
    produce(case, text.replace(anchor, clause), refusal)

# Native must actually transfer ally (2) into the stale slot (99). The
# current self-host plan has only one placement. Replace these refusals
# with the same runtime observation when it supports the full list.
for backend in ("c", "llvm"):
    binary = root / f"raid-native-{backend}"
    if sys.platform == "win32":
        binary = binary.with_suffix(".exe")
    subprocess.run([native, "--native-pipeline", f"--backend={backend}", "--opt=dev",
                    fixture.as_posix(), "-o", binary.as_posix()], check=True, timeout=120)
    observed = subprocess.run([binary], capture_output=True, check=True, timeout=20)
    if observed.stdout.replace(b"\r\n", b"\n") != b"true\n" or observed.stderr:
        raise SystemExit(f"{backend}: native did not materialize both participants")
    refusal = "MIR intent step semantic carriers are incomplete"
    mode = "--emit-c-artifact-verified" if backend == "c" else "--emit-source-llvm-ir-verified"
    invoke(backend, [mode, fixture.as_posix()], root / f"raid-source.{backend}", refusal)
    invoke(backend, [f"--mir-json-backend={backend}", (root / "raid.mir.json").as_posix()],
           root / f"raid.{backend}", refusal)
print("[intent-step-participants] ordered MIR aliases and controlled refusals: PASS")
