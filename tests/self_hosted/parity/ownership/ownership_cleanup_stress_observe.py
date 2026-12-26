"""Turn the two sanitizer runs or a compiler refusal into one stress verdict."""
from __future__ import annotations

import json
import os
import re
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "backend"))
from semantic_borrow_diagnostic import matches_borrow_error

LEAK_EXIT = 23
SUMMARY = re.compile(rb"^SUMMARY: AddressSanitizer: (\d+) byte\(s\) leaked in (\d+) allocation\(s\)\.$", re.M)


def refusal(log: Path, kind: str) -> str:
    text = log.read_text(encoding="utf-8")
    if kind == "native":
        try:
            diagnostics = json.loads(text)
        except json.JSONDecodeError:
            return "ORACLE_INVALID"
        if not isinstance(diagnostics, list) or not all(isinstance(d, dict) for d in diagnostics):
            return "ORACLE_INVALID"
        errors = [d for d in diagnostics if d.get("severity") == "error"]
        if (len(errors) == 1 and errors[0].get("stage") == "semantic"
                and errors[0].get("code") == "PGY_SEM_BORROW_ESCAPE"):
            return "REFUSED_OK"
        return "ORACLE_INVALID"

    lines = text.splitlines()
    if kind == "refuse":
        # The native wrapper appends one failure summary on the default routes.
        if lines and (lines[-1] == "pgy: self-host source LLVM intent failed with code 1"
                      or lines[-1].startswith("pgy: self-host driver failed (exit 1) emitting C for ")):
            lines.pop()
        facts = ("- boundary: indexed_string_use_after_element_release", "- type: String")
        if matches_borrow_error(lines, log.parent.name + ".pgy", facts):
            return "REFUSED_OK"
        # Loop bindings can still reach the emitter before a borrow diagnostic.
        if (len(lines) == 1 and lines[0].startswith("CODEGEN ERROR:")
                and {"stage=collection_range", "source=AST_FOR_LOOP"} <= set(lines[0].split())):
            return "CODEGEN_BLOCKED"
    elif (lines[:3] == ["Diagnostic: pgy.selfhost.semantic.v1", "Status: error", "Stage: semantic"]
          or text.startswith(("CODEGEN ERROR:", "MIR collection ownership rows "))):
        return "REFUSED"
    return "EMIT_FAIL"


def judge(directory: Path, route: str, kind: str) -> tuple[str, int, int]:
    exe = str(directory / f"{route}.exe")
    expected_rc = int((directory / "native.rc").read_text()) if kind == "program" else 0
    # LSan can exit before stdout flushes. Only the first run supplies stdout.
    out = directory / f"{route}.out"
    for leak_check in (False, True):
        env = dict(os.environ, UBSAN_OPTIONS="halt_on_error=1",
                   ASAN_OPTIONS=f"detect_leaks={int(leak_check)}:halt_on_error=1",
                   LSAN_OPTIONS=f"use_stacks=0:use_registers=0:exitcode={LEAK_EXIT}")
        log = directory / (route + (".san" if leak_check else ".err"))
        try:
            with log.open("wb") as err, open(os.devnull if leak_check else out, "wb") as stdout:
                proc = subprocess.run([exe], env=env, timeout=120, stderr=err, stdout=stdout)
        except subprocess.TimeoutExpired:
            return "TIMEOUT", 0, 0
        report = log.read_bytes()
        if b"ERROR: AddressSanitizer" in report or b"runtime error:" in report or b"DEADLYSIGNAL" in report:
            return "MEMERR", 0, 0
        if proc.returncode == 124:
            return "TIMEOUT", 0, 0
        if not leak_check:
            if proc.returncode != expected_rc:
                return "CRASH", 0, 0
            if kind == "program" and out.read_bytes() != (directory / "expected").read_bytes():
                return "WRONG", 0, 0

    summaries = SUMMARY.findall(report)
    if (proc.returncode == LEAK_EXIT and len(summaries) == 1
            and report.count(b"ERROR: LeakSanitizer: detected memory leaks") == 1
            and b"fatal error" not in report):
        size, count = map(int, summaries[0])
        return ("ADMITTED_LEAK" if kind == "refuse" else "LEAK"), size, count
    if proc.returncode != expected_rc or b"Sanitizer" in report or b"SUMMARY:" in report:
        return "SAN_FAIL", 0, 0
    return ("ADMITTED_CLEAN" if kind == "refuse" else "CLEAN"), 0, 0


if __name__ == "__main__":
    _, kind, path, route, *diagnostic = sys.argv
    directory = Path(path)
    if diagnostic:
        status = refusal(Path(diagnostic[0]), kind)
        if kind == "native" and status == "REFUSED_OK":
            sys.exit(0)
        result = (status, 0, 0)
    else:
        result = judge(directory, route, kind)
    print(directory.name, route, *result, sep="\t")
