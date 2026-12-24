"""Gives the general C and LLVM routes a MIR with one changed row at a time.

A forged-row script defines `forged(document)`, which yields a name and a
changed copy of a program's MIR, and calls `refuse_all`. Each changed MIR is
refused on both routes with a diagnostic and leaves no artifact. The
unchanged MIR, written back the same way, is admitted, so a refusal comes
from the changed row. With `unread` a changed row that no other row
contradicts may be admitted when the artifact stays the same.
"""
import concurrent.futures
import copy
import json
import os
import subprocess
import sys

MODULUS = 268435456


def hash_int(value, number):
    return (value * 131 + number + 2) % MODULUS


def hash_text(value, text):
    data = text.encode("utf-8")
    value = (value * 131 + len(data)) % MODULUS
    for byte in data:
        value = (value * 131 + byte) % MODULUS
    return value


def digest(graph):
    # The digest the MIR writer gives a graph. An edited graph carries its own,
    # so the refusal comes from the route and not from the reader.
    value = hash_int(hash_int(71, graph["root"]), len(graph["nodes"]))
    for node in graph["nodes"]:
        for key in ("kind", "text", "call_target_kind", "call_target_name"):
            value = hash_text(value, node[key])
        value = hash_int(value, node["runtime_call_abi_id"])
        for key in ("left", "right"):
            value = hash_int(value, -1 if node[key] is None else node[key])
    return 1073741824 + value


def variant(document, path, change):
    """A copy of `document` with `change` applied to the row at `path`."""
    other = copy.deepcopy(document)
    row = other
    for step in path:
        row = row[step]
    change(row)
    return other


def content(path):
    with open(path, "rb") as stream:
        return stream.read()


def refuse_all(rows, forged, unread=False):
    """Command line: DRIVER WORK NAME..., with WORK/NAME.mir.json per program."""
    driver, work = sys.argv[1:3]
    names = sys.argv[3:]

    def run(case):
        program, kind, text = case
        name = f"{program}-{kind}" if kind else program
        same = 0
        source = f"{work}/{name}.forged.json"
        with open(source, "w", encoding="utf-8", newline="\n") as stream:
            stream.write(text)
        for backend in ("c", "llvm"):
            output = f"{work}/{name}.forged.{backend}"
            done = subprocess.run([driver, f"--mir-json-backend={backend}", source, "-o", output],
                                  stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
            if not kind:
                if done.returncode != 0 or not os.path.exists(output):
                    return f"{backend} refused the unchanged {name}: {done.stdout.strip()[-200:]}"
            elif done.returncode == 0:
                if not unread or content(output) != content(f"{work}/{program}.forged.{backend}"):
                    return f"{backend} admitted {name}"
                same += 1
            elif os.path.exists(output):
                return f"{backend} refused {name} but wrote an artifact"
            elif "ERROR" not in done.stdout:
                return f"{backend} stopped on {name} without a diagnostic: {done.stdout.strip()[-200:]}"
        os.remove(source)
        return same

    def cases():
        for name in names:
            with open(f"{work}/{name}.mir.json", encoding="utf-8") as stream:
                document = json.load(stream)
            yield name, "", json.dumps(document, separators=(",", ":"))
            for kind, other in forged(document):
                yield name, kind, json.dumps(other, separators=(",", ":"))

    listed = list(cases())
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        # The unchanged programs first: their artifacts are the ones compared.
        results = list(pool.map(run, [case for case in listed if not case[1]]))
        results += pool.map(run, [case for case in listed if case[1]])
    failures = [text for text in results if isinstance(text, str)]
    for text in failures:
        print(text, file=sys.stderr)
    same = sum(count for count in results if not isinstance(count, str))
    runs = 2 * (len(results) - len(names))
    print(f"{len(failures)} forged {rows} rows failed" if failures else
          f"{runs - same} of {runs} runs of a forged {rows} row refused" +
          (f", {same} with the same artifact" if unread else ""))
    sys.exit(1 if failures or runs == 0 else 0)
