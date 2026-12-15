#!/usr/bin/env python3
"""Judge one ownership cleanup stress run against its baseline.

Usage: ownership_cleanup_stress_verdict.py VERDICT.tsv BASELINE.tsv [--write-baseline]

Rows are program, route, status, leaked bytes, leaked allocations. Exit 1 on a
SAFETY failure, a route that got worse than its baseline row, or a row that is
missing on either side; exit 0 otherwise. With --write-baseline a run that
passes SAFETY rewrites BASELINE.tsv from VERDICT.tsv.
"""
from __future__ import annotations

import sys
from pathlib import Path

ROUTES = ("general-c", "general-llvm", "default-c", "default-llvm")
UNSAFE = {"MEMERR", "WRONG", "CRASH", "TIMEOUT", "BUILD_FAIL"}
SUITE_ERRORS = {"ORACLE_REFUSED": "native refuses the program",
                "NATIVE_ADMITS": "native admits the must-refuse program"}
HEADER = ("# Ownership cleanup stress baseline: program, route, status, leaked bytes,\n"
          "# leaked allocations. Rewrite it with PGY_OWNERSHIP_STRESS_WRITE_BASELINE=1.\n")

Row = tuple[str, int, int]


def load(path: Path) -> dict[tuple[str, str], Row]:
    rows: dict[tuple[str, str], Row] = {}
    for number, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
        if not line or line.startswith("#"):
            continue
        fields = line.split("\t")
        if len(fields) != 5:
            raise SystemExit(f"{path}:{number}: expected 5 tab-separated fields, got {len(fields)}")
        program, route, status, size, allocs = fields
        rows[(program, route)] = (status, int(size), int(allocs))
    return rows


def cell(row: Row | None) -> str:
    if row is None:
        return "-"
    status, size, allocs = row
    if status == "LEAK":
        return f"{size}B/{allocs}"
    return {"CLEAN": "0", "REFUSED": "refused", "REFUSED_OK": "refused",
            "ADMITTED_CLEAN": "admitted, clean"}.get(status, status)


def compare(old: Row, new: Row) -> str:
    """Return 'worse', 'better' or 'same' for one route of one program."""
    if old[0] == new[0] and old[1] == new[1]:
        return "same"
    admitted_before = old[0] in ("CLEAN", "LEAK")
    admitted_now = new[0] in ("CLEAN", "LEAK")
    if admitted_before and not admitted_now:
        return "worse"
    if not admitted_before and admitted_now:
        return "better"
    if admitted_before and admitted_now:
        return "worse" if new[1] > old[1] else "better"
    # Must-refuse rows move between REFUSED_OK and ADMITTED_CLEAN; a memory
    # error already failed SAFETY, so either move is a change to record.
    return "better"


def main(argv: list[str]) -> int:
    if len(argv) not in (3, 4) or (len(argv) == 4 and argv[3] != "--write-baseline"):
        print(__doc__, file=sys.stderr)
        return 2
    current = load(Path(argv[1]))
    baseline_path = Path(argv[2])
    baseline = load(baseline_path) if baseline_path.exists() else {}

    programs = sorted({program for program, _ in current})
    print("| program | " + " | ".join(ROUTES) + " |")
    for program in programs:
        print(f"| {program} | " + " | ".join(cell(current.get((program, r))) for r in ROUTES) + " |")

    unsafe = sorted((p, r, row[0]) for (p, r), row in current.items() if row[0] in UNSAFE)
    suite = sorted((p, SUITE_ERRORS[row[0]]) for (p, _), row in current.items() if row[0] in SUITE_ERRORS)
    print("SAFETY:", "FAIL" if unsafe or suite else "PASS")
    for program, route, status in unsafe:
        print(f"  {status}: {program} on {route}")
    for program, reason in suite:
        print(f"  {program}: {reason}; the suite is not judged")
    for route in ROUTES:
        rows = [current[(p, route)] for p in programs if (p, route) in current]
        admitted = [row for row in rows if row[0] in ("CLEAN", "LEAK")]
        clean = sum(1 for row in admitted if row[0] == "CLEAN")
        leaked = sum(row[1] for row in admitted)
        print(f"  {route:13} leak-free {clean}/{len(admitted)} admitted, {leaked} B leaked")
    if unsafe or suite:
        return 1

    if len(argv) == 4:
        lines = [f"{p}\t{r}\t{s}\t{b}\t{a}" for (p, r), (s, b, a) in sorted(current.items())]
        baseline_path.write_text(HEADER + "\n".join(lines) + "\n", encoding="utf-8", newline="\n")
        print(f"baseline rewritten: {baseline_path} ({len(lines)} rows)")
        return 0

    worse, better = [], []
    for key in sorted(set(current) | set(baseline)):
        old, new = baseline.get(key), current.get(key)
        if old is None or new is None:
            side = "baseline" if old is None else "this run"
            worse.append(f"  no row in {side}: {key[0]} {key[1]}")
            continue
        verdict = compare(old, new)
        line = f"  {key[0]} {key[1]}: {cell(old)} -> {cell(new)}"
        if verdict == "worse":
            worse.append(line)
        elif verdict == "better":
            better.append(line)
    print("CLEANUP against baseline:", "WORSE" if worse else "not worse")
    for line in worse:
        print("  worse" + line[1:])
    for line in better:
        print("  better" + line[1:])
    if better and not worse:
        print("  update baseline.tsv with PGY_OWNERSHIP_STRESS_WRITE_BASELINE=1")
    return 1 if worse else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
