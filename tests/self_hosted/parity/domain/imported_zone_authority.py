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
    result = subprocess.run([DRIVER, *args], cwd=directory, stdout=subprocess.PIPE,
                            stderr=subprocess.STDOUT, text=True, timeout=60)
    if result.returncode != (0 if success else 1):
        raise AssertionError((args, result.returncode, result.stdout[:1200]))
    return result.stdout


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
    module.write_text(MODULE.replace("requires Paint", "requires Missing"))
    refusal = invoke(directory, "--emit-mir-json-verified", "main.pgy", "-o", "bad.json", success=False)
    assert "SemanticAstZoneAuthorityFacts" in refusal, refusal
    assert not (directory / "bad.json").exists()


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as temp:
        check(Path(temp))
    print("imported zone authority PASS")
