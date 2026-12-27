#!/usr/bin/env python3
"""Run the exact native callable authority source and direct ABI witnesses."""
import argparse
import hashlib
import json
import subprocess
import sys
import tempfile
from pathlib import Path

NESTED = {
    "nested_ordered_factory": "c18fee8f6d227af67a6db88afd1713c7c7916c8ee805046188239c5c17ae44a5",
    "nested_callable_parameter": "d7c7d4c8ec6519178e26ec792d95f628285f6d192cee1cb2e24a1ac3e556a910",
}
WANT_SHA = "f0b5c2c2211c8d67ed15e75e656c7862d086e9245420892a7de62cd9ec582a06"


def sha(b):
    return hashlib.sha256(b).hexdigest()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--compiler", type=Path, required=True)
    ap.add_argument("--mutation", type=Path, required=True)
    ap.add_argument("--c-unit", type=Path, required=True)
    ap.add_argument("--llvm-unit", type=Path, required=True)
    ap.add_argument("--output-parent", type=Path, required=True)
    args = ap.parse_args()
    root = Path(__file__).resolve().parent
    compiler = args.compiler.resolve()
    args.output_parent.mkdir(parents=True, exist_ok=True)
    out = Path(tempfile.mkdtemp(prefix="callable-native-authority.",
                                dir=args.output_parent.resolve()))
    receipt = {"compiler_sha256": sha(compiler.read_bytes()), "legs": []}
    failures = []

    def run(label, argv, cwd, timeout=90):
        try:
            r = subprocess.run([str(v) for v in argv], cwd=cwd,
                               capture_output=True, timeout=timeout)
        except subprocess.TimeoutExpired as e:
            (out / (label + ".stdout")).write_bytes(e.stdout or b"")
            (out / (label + ".stderr")).write_bytes(e.stderr or b"")
            failures.append(label + ": timeout")
            return None
        (out / (label + ".stdout")).write_bytes(r.stdout)
        (out / (label + ".stderr")).write_bytes(r.stderr)
        receipt["legs"].append({"label": label, "argv": [str(v) for v in argv],
                                "rc": r.returncode, "stdout_sha": sha(r.stdout),
                                "stderr_sha": sha(r.stderr)})
        if r.returncode:
            failures.append(label + ": nonzero return")
        return r

    units = (
        ("mutation", args.mutation, b"callable occurrence mutation checks passed\n"),
        ("c-abi", args.c_unit, b"nested callable declarator shape checks passed\n"),
        ("llvm-abi", args.llvm_unit, b"LLVM nested callable ABI shape checks passed\n"),
    )
    for label, executable, expected in units:
        r = run(label, [executable.resolve()], Path.cwd())
        if r is None or r.returncode or r.stdout != expected or r.stderr:
            failures.append(label + ": exact unit marker mismatch")

    for backend in ("c", "llvm"):
        # Preserve the exact prior five source-type and source-runtime oracles.
        target = out / ("original-" + backend)
        r = run("original-" + backend, [
            sys.executable, root / "callable_type_authority_gate_single.py",
            "--only", backend, "--c-bin", compiler, "--llvm-bin", compiler,
            "--output-dir", target], Path.cwd(), timeout=360)
        try:
            old = json.loads((target / "receipt.json").read_text())
            if (r is None or r.returncode or old != {"cases": 5, "backends": 1,
                                                     "failures": [], "status": "PASS"}):
                failures.append("original-" + backend + ": exact receipt mismatch")
        except (OSError, ValueError):
            failures.append("original-" + backend + ": missing receipt")

        for name, pin in NESTED.items():
            source = root / (name + ".pgy")
            expected = (root / (name + ".expected")).read_bytes()
            tag = backend + "-" + name
            if sha(source.read_bytes()) != pin or sha(expected) != WANT_SHA:
                failures.append(tag + ": fixture pin mismatch")
                continue
            base = [compiler, source, "--native-pipeline", "--backend=" + backend]
            generated = out / (tag + (".c" if backend == "c" else ".ll"))
            exe = out / (tag + ".bin")
            mir = run(tag + ".mir", base + ["--mir-json"], Path.cwd())
            emit = run(tag + ".emit", base + ["--emit-" + backend, "-o", generated], Path.cwd())
            build = run(tag + ".compile", base + ["-o", exe], Path.cwd())
            if (mir is None or mir.returncode or not mir.stdout or emit is None
                    or emit.returncode or not generated.is_file() or not generated.stat().st_size
                    or build is None or build.returncode or not exe.is_file()):
                failures.append(tag + ": MIR/emit/compile must succeed")
                continue
            runtime = run(tag + ".run", [exe], Path.cwd())
            if runtime is None or runtime.returncode or runtime.stdout != expected:
                failures.append(tag + ": exact runtime output mismatch")

    receipt["failures"] = failures
    receipt["status"] = "FAIL" if failures else "PASS"
    (out / "receipt.json").write_text(json.dumps(receipt, indent=2) + "\n")
    print(json.dumps({"receipt": str(out / "receipt.json"), "original_src": 10,
                      "nested_src": 4, "units": 3, "failures": failures,
                      "status": receipt["status"]}, indent=2))
    return bool(failures)


if __name__ == "__main__":
    sys.exit(main())
