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
    elif proc.returncode != 1 or output.exists() or not all(
            fact in diagnostic for fact in ([refusal] if isinstance(refusal, str) else refusal)):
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
    ("inferred", text.replace(anchor, ""), ["lead"]),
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


def refuse_source(name, source, code, native_error):
    produce(name, source, code)
    path = (root / f"{name}.pgy").as_posix()
    for backend in ("c", "llvm"):
        mode = "--emit-c-artifact-verified" if backend == "c" else "--emit-source-llvm-ir-verified"
        invoke(name, [mode, path], root / f"{name}.{backend}", code)
        output = root / f"{name}-native-{backend}.exe"
        native_run = subprocess.run([native, "--native-pipeline", f"--backend={backend}", path,
                                     "-o", output.as_posix()], capture_output=True, timeout=120)
        detail = (native_run.stdout + native_run.stderr).decode("utf-8", errors="replace")
        if native_run.returncode != 1 or output.exists() or native_error not in detail:
            raise SystemExit(f"{name}: wrong native {backend} refusal or published artifact: {detail}")


# An earlier invalid placement or authority must not disappear before checking.
for clause, first, second in [
    ("where", "where: Missing;", "where: Hall;"),
    ("using", "using: missing;", "using: hall;"),
    ("intent", "intent: Missing();", "intent: Next();"),
    ("requires", "requires: Missing;", "requires: Raider;"),
    ("authorized by", "authorized by: missing;", "authorized by: lead;"),
    ("causes", "causes: Missing;", "causes: Reward;"),
    ("move", "transfer: hall -> target;", "move hall to other;"),
    ("transfer", "move hall to other;", "transfer: hall -> target;"),
]:
    name = "duplicate-" + clause.replace(" ", "-")
    existing = second if second in text else anchor
    inserted = first + "\n        " + second
    if existing == anchor:
        inserted += "\n        " + anchor
    source = text.replace(existing, inserted)
    line = source[:source.index(second)].count("\n") + 1
    refuse_source(name, source, ["Code: declaration_clause_duplicate", f"Span: {name}.pgy:{line}:9"],
                  f"Duplicate '{clause}' clause in intent step")

subject_error = "who participant must bind to a subject"
native_error = "who participant 'hall' must bind to a subject type"
refuse_source("zone-first", text.replace(anchor, "who: hall;"), subject_error, native_error)
refuse_source("zone-second", text.replace(anchor, "who: lead, hall;"), subject_error, native_error)
refuse_source("zone-default", text.replace(anchor, "").replace("step award", "who: hall; step award"),
              subject_error, native_error)
guard = fixture.with_name("intent_guard_order.pgy").read_text(encoding="utf-8")
guard_clause = "guard: tavern.rogue.affinity > minimum;"
refuse_source("guard-type", guard.replace(guard_clause, "guard: 17;"),
              "condition_not_bool", "Intent guard expects a Bool value, got 'Int'")
# The action result is in scope for expect and post, never for this guard.
refuse_source("guard-outcome", guard.replace(guard_clause, "guard: toasted;"),
              "Code: undefined_symbol", "Undefined symbol 'toasted'")


# Repetition does not create a second binding for a single outcome.
bound = "on toasted: rogue.Toast(desired);"
plain = "on: rogue.Toast(desired);"
if guard.count(bound) != 1:
    raise SystemExit("outcome anchor drifted")
for name, calls in [("outcome-first", [bound, plain]), ("outcome-last", [plain, bound])]:
    refuse_source(name, guard.replace(bound, " ".join(calls)),
                  ["Code: intent_shape_invalid", "an outcome binding requires exactly one on call"],
                  "outcome binding 'toasted' requires exactly one on-call")


# A later call cannot rely on the first call's parameter proof. Check the
# source diagnostic, both target requests, and absence of a verified artifact.
schedule = fixture.with_name("intent_step_schedule.pgy").read_text(encoding="utf-8")
second = "on: ally.Mark(2);"
undo = "compensate: ally.Mark(6);"
if schedule.count(second) != 1 or schedule.count(undo) != 1:
    raise SystemExit("ordered member call anchors drifted")
for name, clause in [("second-type", second), ("undo-type", undo)]:
    refuse_source(name, schedule.replace(clause, clause.split("(")[0] + "(keep);"),
                  ["Code: member_call_arg_type_mismatch", "- func: ally.Mark",
                   "- expected: Int", "- actual: Bool"],
                  "Argument 1 for 'Mark' expects 'Int', got 'Bool'")
refuse_source("second-arity", schedule.replace(second, "on: ally.Mark();"),
              ["Code: call_arity_mismatch", "- func: ally.Mark", "- expected: 1", "- actual: 0"],
              "'Mark' expects 1 argument(s), got 0")
refuse_source("second-name", schedule.replace(second, "on: ally.NoSuch();"),
              ["Code: undefined_function", "- func: ally.NoSuch"], "Unknown method 'Runner.NoSuch'")


# The execution gate compares these emitted programs with the stale-slot
# oracle. Both source and MIR input must publish each artifact here.
for backend in ("c", "llvm"):
    binary = root / f"raid-native-{backend}"
    if sys.platform == "win32":
        binary = binary.with_suffix(".exe")
    subprocess.run([native, "--native-pipeline", f"--backend={backend}", "--opt=dev",
                    fixture.as_posix(), "-o", binary.as_posix()], check=True, timeout=120)
    observed = subprocess.run([binary], capture_output=True, check=True, timeout=20)
    if observed.stdout.replace(b"\r\n", b"\n") != b"true\n" or observed.stderr:
        raise SystemExit(f"{backend}: native did not materialize both participants")
    mode = "--emit-c-artifact-verified" if backend == "c" else "--emit-source-llvm-ir-verified"
    invoke(backend, [mode, fixture.as_posix()], root / f"raid-source.{backend}")
    invoke(backend, [f"--mir-json-backend={backend}", (root / "raid.mir.json").as_posix()],
           root / f"raid.{backend}")
print("[intent-step-participants] ordered aliases, both emitters and controlled refusals: PASS")
