#!/usr/bin/env python3
"""Every forged signature row is refused on C and LLVM, and no artifact is written.

The forged rows name no signature any routine can have: a type or a result
type no declaration has, a carriage no parameter has, and an Array ABI row
that is missing, belongs to another type or disagrees with its own layout.
"""
import concurrent.futures
import copy
import json
import os
import subprocess
import sys

DRIVER, WORK = sys.argv[1:3]
NAMES = sys.argv[3:]


def forged(document):
    for row, routine in enumerate(document["routines"]):
        def variant(kind, change):
            other = copy.deepcopy(document)
            change(other["routines"][row])
            return f"{routine['name']}-{kind}", other
        yield variant("result", lambda r: r.update({"return": "MissingType"}))
        for at, param in enumerate(routine["params"]):
            def edit(values):
                return lambda r: r["params"][at].update(values)
            yield variant(f"{at}-type", edit({"type": "MissingType", "abi_type_name": "MissingType"}))
            yield variant(f"{at}-carriage", edit({"carriage": "borrowed"}))
            if not param.get("abi_layout_required"):
                continue
            yield variant(f"{at}-abi", edit({"abi_layout_required": False, "abi_layout_id": 0, "abi_layout": None}))
            yield variant(f"{at}-layout", edit({"abi_layout_id": param["abi_layout_id"] + 1}))
            other = "Array<Bool>" if param["type"] != "Array<Bool>" else "Array<Int>"
            yield variant(f"{at}-family", edit({"type": other, "abi_type_name": other}))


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
print(f"{len(results) - len(NAMES)} forged signature rows refused on C and LLVM" if not failures else f"{len(failures)} forged rows failed")
sys.exit(1 if failures else 0)
