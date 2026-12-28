"""Permutation and identity checks for zone_layer_projection_runtime.

From the repo root, use the same driver and self.mir.json as
domain_runtime_assignment_execution_owner.sh. Run with --driver PATH --mir PATH.
--check-cases exercises only the input generator, without invoking a compiler.
"""

import argparse
import copy
import itertools
import json
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[4]
ROLES = (
    ("Poisoned", "effect-bearer", "bearer"),
    ("TrustedLink", "relation-source", "source"),
    ("TrustedLink", "relation-target", "target"),
)


def participants(document):
    return document["domain_runtime_assignments"]["participant_roles"]


def reference(document):
    """Slow fixture oracle. Never used to select a production role."""
    topology = document["domain_topology"]["rows"]
    result = []
    for name, kind, field in ROLES:
        (role,) = [r for r in participants(document)
                   if r["owner_name"] == name and r["role"] == kind]
        owner = role["owner_syntax_id"]
        if role["field_name"] != field or role["field_type_name"] != "Player":
            raise ValueError("unexpected fixture binding")
        if not any(r["owner_name"] == name for r in topology):
            raise ValueError("fixture has no directive for this layer")
        for row in topology:
            if (row["owner_name"] == name) != (row["owner_source_syntax_id"] == owner):
                raise ValueError("inconsistent owner")
        result.append((owner, role["field_syntax_id"]))
    return result


def cases(document):
    expected = reference(document)
    original = participants(document)
    if len(original) != 3:
        raise ValueError("expected exactly three participants")
    fresh = max(row["owner_source_syntax_id"]
                for row in document["domain_topology"]["rows"]) + 1
    for index, order in enumerate(itertools.permutations(original)):
        good = copy.deepcopy(document)
        good["domain_runtime_assignments"]["participant_roles"] = copy.deepcopy(list(order))
        if reference(good) != expected:
            raise ValueError("oracle depends on participant order")
        bad = copy.deepcopy(good)
        # Change BOTH rows together. Peer-only checks still see one consistent
        # relation owner, even with the bearer between the two relation rows.
        for role in participants(bad):
            if role["owner_name"] == "TrustedLink":
                role["owner_syntax_id"] = fresh
        try:
            reference(bad)
        except ValueError as error:
            if str(error) != "inconsistent owner":
                raise
        else:
            raise ValueError("stale relation passed the oracle")
        yield index, good, bad


def check_generator():
    rows = [dict(owner_name=name, owner_source_syntax_id=i)
            for i, name in enumerate(("Poisoned", "TrustedLink", "BattleZone"), 1)]
    roles = [dict(owner_name=name, owner_syntax_id=1 if name == "Poisoned" else 2,
                  role=role, field_name=field, field_type_name="Player", field_syntax_id=i)
             for i, (name, role, field) in enumerate(ROLES, 10)]
    fixture = dict(domain_topology=dict(rows=rows),
                   domain_runtime_assignments=dict(participant_roles=roles))
    before = copy.deepcopy(fixture)
    orders = set()
    for _, good, bad in cases(fixture):
        orders.add(tuple(role["field_syntax_id"] for role in participants(good)))
        stale = [role for role in participants(bad) if role["owner_syntax_id"] == 4]
        if len(stale) != 2:
            raise ValueError("expected two stale relation IDs")
        for role in stale:
            role["owner_syntax_id"] = 2
        if good != bad:
            raise ValueError("mutation changed unrelated facts")
    if len(orders) != 6 or fixture != before:
        raise ValueError("permutations incomplete or baseline mutated")
    print("Generator only: 6 orders and 6 paired mutations. No compiler run.")


def run(driver, document, work):
    def invoke(*args):
        return subprocess.run([str(driver), *args], cwd=ROOT, capture_output=True,
                              timeout=120, check=False)

    baseline = None
    for index, good, bad in cases(document):
        path = work / f"order-{index}.mir.json"
        rel = path.relative_to(ROOT).as_posix()
        path.write_text(json.dumps(good, separators=(",", ":")), encoding="utf-8")
        emitted = invoke("--mir-json", rel)
        if emitted.returncode or not emitted.stdout.strip():
            raise RuntimeError(f"order {index} failed: {emitted.stderr[-800:]!r}")
        if baseline is None:
            baseline = emitted.stdout
        elif emitted.stdout != baseline:
            raise RuntimeError(f"order {index} changed emitted C")
        path.write_text(json.dumps(bad, separators=(",", ":")), encoding="utf-8")
        for target in ("c", "llvm"):
            output = work / f"refused-{index}.{target}"
            rejected = invoke(f"--mir-json-backend={target}", rel,
                              "-o", output.relative_to(ROOT).as_posix())
            diagnostic = rejected.stdout + rejected.stderr
            if rejected.returncode <= 0 or output.exists() or not any(
                message in diagnostic for message in (
                    b"MIR machine-layer facts are missing or invalid",
                    b"MIR domain runtime assignment facts are missing or invalid",
                )
            ):
                raise RuntimeError(f"order {index} {target}: {diagnostic[-800:]!r}")
    print("6 C projections agree. 12 direct backend admissions rejected stale owners.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check-cases", action="store_true")
    parser.add_argument("--driver", type=Path)
    parser.add_argument("--mir", type=Path)
    options = parser.parse_args()
    if options.check_cases and not (options.driver or options.mir):
        check_generator()
    elif options.driver and options.mir and not options.check_cases:
        data = json.loads(options.mir.read_text(encoding="utf-8"))
        (ROOT / ".tmp").mkdir(exist_ok=True)
        with tempfile.TemporaryDirectory(prefix="role-order-", dir=ROOT / ".tmp") as temp:
            run(options.driver.resolve(strict=True), data, Path(temp))
    else:
        parser.error("use --check-cases or both --driver and --mir")
