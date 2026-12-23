#!/usr/bin/env python3
"""Every forged wrapper row is refused on C and LLVM, and no artifact is written.

The forged rows disagree with the wrapper they name: a result type with an
undeclared payload or with its payloads exchanged, a match on a variant the
wrapper does not have, a binding of another type, and a missing binding.
"""
import concurrent.futures
import copy
import json
import os
import subprocess
import sys

DRIVER, WORK = sys.argv[1:3]
NAMES = sys.argv[3:]
# Layouts the compiler ABI rows fix; other gates forge those.
FIXED = {"Option<Int>", "Option<String>", "Option<Bool>", "Result<Int>", "Result<Bool>"}


def arguments(text):
    if not text.endswith(">") or not text.startswith(("Option<", "Result<")):
        return []
    depth, start, parts = 0, text.index("<") + 1, []
    for at in range(start, len(text) - 1):
        depth += (text[at] == "<") - (text[at] == ">")
        if text[at] == "," and depth == 0:
            parts.append(text[start:at].strip())
            start = at + 1
    return parts + [text[start:-1].strip()]


def other_types(text):
    parts = arguments(text)
    if not parts or text in FIXED or "Unknown" in parts:
        return
    family = text[:6]
    yield "payload", f"{family}<{', '.join(['MissingType'] + parts[1:])}>"
    if len(parts) == 2 and parts[0] != parts[1]:
        yield "exchanged", f"{family}<{parts[1]}, {parts[0]}>"


def forged(document):
    def variant(kind, path, change):
        other = copy.deepcopy(document)
        row = other
        for step in path:
            row = row[step]
        change(row)
        return kind, other
    for at, routine in enumerate(document["routines"]):
        name, here = routine["name"], ["routines", at]
        for kind, text in other_types(routine["return"] or ""):
            yield variant(f"{name}-return-{kind}", here, lambda r, t=text: r.update({"return": t}))
        for ordinal, param in enumerate(routine["params"]):
            for kind, text in other_types(param["type"] or ""):
                yield variant(f"{name}-{ordinal}-{kind}", here + ["params", ordinal],
                              lambda p, t=text: p.update({"type": t, "abi_type_name": t}))
        for block, body in enumerate(routine["blocks"]):
            for row, step in enumerate(body["instructions"]):
                path = here + ["blocks", block, "instructions", row]
                label = f"{name}-{block}-{row}"
                if step["kind"] == "def":
                    for kind, text in other_types(step.get("abi_type_name") or ""):
                        yield variant(f"{label}-{kind}", path, lambda s, t=text: s.update({"abi_type_name": t}))
                if step.get("match_variant") not in ("Some", "None", "Ok", "Err"):
                    continue
                yield variant(f"{label}-variant", path, lambda s: s.update({"match_variant": "Missing"}))
                if step.get("match_binding_types"):
                    yield variant(f"{label}-binding", path, lambda s: s.update(
                        {"match_binding_types": ["MissingType"] * len(s["match_binding_types"])}))
                    yield variant(f"{label}-unbound", path, lambda s: s.update({"match_binding_types": []}))


def run(case):
    name, expected, text = case
    source = f"{WORK}/{name}.forged.json"
    with open(source, "w", encoding="utf-8", newline="\n") as stream:
        stream.write(text)
    for backend in ("c", "llvm"):
        output = f"{WORK}/{name}.forged.{backend}"
        done = subprocess.run([DRIVER, f"--mir-json-backend={backend}", source, "-o", output],
                              stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        if expected == "admitted":
            if done.returncode != 0 or not os.path.exists(output):
                return f"{backend} refused the unchanged {name}: {done.stdout.strip()[-200:]}"
        elif done.returncode == 0:
            return f"{backend} admitted {name}"
        elif os.path.exists(output):
            return f"{backend} refused {name} but wrote an artifact"
        elif "ERROR" not in done.stdout:
            return f"{backend} stopped on {name} without a diagnostic: {done.stdout.strip()[-200:]}"
    os.remove(source)
    return ""


def cases():
    for name in NAMES:
        with open(f"{WORK}/{name}.mir.json", encoding="utf-8") as stream:
            document = json.load(stream)
        yield name, "admitted", json.dumps(document, separators=(",", ":"))
        for kind, other in forged(document):
            yield f"{name}-{kind}", "refused", json.dumps(other, separators=(",", ":"))


with concurrent.futures.ThreadPoolExecutor(4) as pool:
    results = list(pool.map(run, cases()))
failures = [text for text in results if text]
for text in failures:
    print(text, file=sys.stderr)
print(f"{len(results) - len(NAMES)} forged wrapper rows refused on C and LLVM" if not failures else f"{len(failures)} forged rows failed")
sys.exit(1 if failures else 0)
