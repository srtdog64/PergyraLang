#!/usr/bin/env python3
"""Exercise imported authority at the verified source boundary."""
import json
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[4]
DRIVER = Path(os.environ.get("PGY_SELF_DRIVER_BIN", ROOT / "bin/pgy-self-driver")).resolve()
MODULE = """ability Paint { func Ready(self) -> Bool; }
export subject Pen { let ink: Int; }
role Ink for Pen {
    impl ability Paint { func Ready(self) -> Bool { return self.ink > 0; } }
}
export zone Canvas {
    subject slot pen: Pen
    authority pen requires Paint
}
"""


def invoke(directory, *args, success=True):
    if not __debug__:
        raise RuntimeError("the parity checks require Python assertions")
    result = subprocess.run([DRIVER, *args], cwd=directory, stdout=subprocess.PIPE,
                            stderr=subprocess.STDOUT, text=True, timeout=60)
    if result.returncode != (0 if success else 1):
        raise AssertionError((args, result.returncode, result.stdout[:1200]))
    return result.stdout


def run(directory, backend, name, expected):
    source = directory / name
    binary = directory / (name + ".bin")
    if backend == "c":
        command = [os.environ.get("CC", "gcc"), "-std=c11", "-D_DEFAULT_SOURCE", "-pthread",
                   "-fwrapv", "-fno-strict-aliasing", "-I", ROOT / "src", "-I", ROOT / "src/runtime"]
    else:
        command = [os.environ.get("CLANG_BIN", "clang"), "-x", "ir"]
    subprocess.run([*command, "-O2", source, "-o", binary], check=True, timeout=60)
    output = subprocess.check_output([binary], text=True, timeout=10)
    assert output == expected, output


def check(directory):
    (directory / "main.pgy").write_text('import "colors.pgy";\nfunc Main() -> Void { Log("ready"); }\n')
    module = directory / "colors.pgy"
    module.write_text(MODULE)
    invoke(directory, "--emit-mir-json-verified", "main.pgy", "-o", "program.json")
    mir = json.loads((directory / "program.json").read_text())
    zone, = (row for row in mir["decls"] if row.get("nominal_kind") == "zone")
    assert zone["zone_authorities"] == [
        {"subject_slot": "pen", "requires": [{"base": "Paint", "actuals": []}]}
    ]
    missing_role = MODULE[:MODULE.index("role Ink")] + MODULE[MODULE.index("export zone"):]
    missing_action_role = MODULE + """subject Visitor {
    action Observe(self) -> Void { Log("seen"); }
    action PaintOnce(self) -> Void requires Paint within Canvas authorized by self { Log("bad"); }
}
"""
    def requirement(text):
        return MODULE.replace("authority pen requires Paint", text)

    for invalid, reason, line, column in (
        (missing_role, "PGY_SEM_ABILITY_CONTRACT_INVALID", 5, 5),
        (missing_action_role, "PGY_SEM_ABILITY_CONTRACT_INVALID", 12, 5),
        (requirement("authority pen requires Missing"), "PGY_SEM_ABILITY_CONTRACT_INVALID", 8, 28),
        (requirement("authority lost requires Paint"), "PGY_SEM_ZONE_CONTRACT_INVALID", 8, 5),
        (requirement("authority pen requires Paint, Paint"), "PGY_SEM_ZONE_CONTRACT_INVALID", 8, 28),
        (requirement("authority pen requires Paint\n    authority pen"), "PGY_SEM_ZONE_CONTRACT_INVALID", 9, 5),
    ):
        module.write_text(invalid)
        for backend, args in (
            ("c", ("--emit-c-artifact-verified", "main.pgy", "bad.c")),
            ("ll", ("--emit-source-llvm-ir-json-diagnostic-verified", "main.pgy", "-o", "bad.ll")),
        ):
            refusal = invoke(directory, *args, success=False)
            if backend == "ll":
                marker, data = refusal.split("\n", 1)
                assert marker == "pgy.selfhost.public-diagnostic.v1", refusal
                diagnostic, = json.loads(data)
                assert diagnostic["code"] == reason, refusal
                assert diagnostic["location"] == {"file": "colors.pgy", "line": line, "column": column}, refusal
            else:
                assert f"Span: colors.pgy:{line}:{column}" in refusal, refusal
            assert not (directory / f"bad.{backend}").exists()


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as temp:
        check(Path(temp))
    print("imported zone authority PASS")
