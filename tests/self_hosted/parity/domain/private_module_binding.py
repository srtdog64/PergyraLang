#!/usr/bin/env python3
"""Cross-module identity, forward references, and source visibility."""
import json
import os
import subprocess
from pathlib import Path
import tempfile

from imported_zone_authority import ROOT, invoke, run


def check(directory):
    for name, value in (("One", 1), ("Two", 2)):
        (directory / f"{name}.pgy").write_text(f"""
export zone {name} {{ subject slot item: Hidden }}
subject Hidden {{
    let token: Int;
    action Read(self) -> Int {{ return self.token; }}
}}
export func Test{name}() -> Int {{
    let x: {name} = {name}(Hidden({value}));
    return x.item.Read();
}}
""")
    main = directory / "main.pgy"
    main.write_text('import "One.pgy"; import "Two.pgy";\n'
                    'func Main() -> Void { Log(TestOne()); Log(TestTwo()); }\n')
    invoke(directory, "--emit-mir-json-verified", "main.pgy", "-o", "both.json")
    decls = json.loads((directory / "both.json").read_text())["decls"]
    subjects = {row["source_module_path"]: row["name"] for row in decls
                if row.get("nominal_kind") == "subject"}
    zones = {row["source_module_path"]: row["fields"][0]["type"] for row in decls
             if row.get("nominal_kind") == "zone"}
    assert len(set(subjects.values())) == 2 and subjects == zones, (subjects, zones)
    invoke(directory, "--emit-c-artifact-verified", main.name, "both.c")
    invoke(directory, "--emit-source-llvm-ir-verified", main.name, "-o", "both.ll")
    run(directory, "c", "both.c", "1\n2\n")
    run(directory, "llvm", "both.ll", "1\n2\n")
    # Explicit private has the same boundary in an otherwise implicit module.
    (directory / "implicit.pgy").write_text(
        "private subject Secret { let token: Int; }\n"
        "func ReadToken() -> Int { let s: Secret = Secret(7); return s.token; }\n")
    main.write_text('import "implicit.pgy";\nfunc Main() -> Void { Log(ReadToken()); }\n')
    invoke(directory, "--emit-mir-json-verified", "main.pgy", "-o", "inside.json")
    main.write_text('import "implicit.pgy";\nfunc Main() -> Void { let x = Secret(7); Log(x.token); }\n')
    refusal = invoke(directory, "--emit-mir-json-verified", "main.pgy", "-o", "bad.json", success=False)
    assert "Code: undefined_function" in refusal and "Span: main.pgy:2:" in refusal, refusal
    assert not (directory / "bad.json").exists()
    main.write_text('import "One.pgy";\nfunc Main() -> Void { let h: '
                    + subjects["One.pgy"] + ' = 3; Log(h); }\n')
    refusal = invoke(directory, "--emit-mir-json-verified", "main.pgy", "-o", "bad.json", success=False)
    assert "Code: type_name_invalid" in refusal and "Span: main.pgy:2:" in refusal, refusal
    assert not (directory / "bad.json").exists()
    # A single hidden candidate used to resolve via the namespace suffix.
    for constructor, code in (("Hidden", "undefined_function"),
                              (subjects["One.pgy"], "reserved_word_not_a_value")):
        main.write_text('import "One.pgy";\nfunc Main() -> Void { let h = '
                        + constructor + '(3); Log(h.token); }\n')
        refusal = invoke(directory, "--emit-mir-json-verified", "main.pgy", "-o", "bad.json", success=False)
        assert f"Code: {code}" in refusal and "Span: main.pgy:2:" in refusal, refusal
        assert not (directory / "bad.json").exists()



def check_implicit_pair(directory):
    # Explicit private declarations in modules without an export modifier
    # still own module-local identities, including same-spelling declarations.
    for name, value, function in (("one", 1, "ReadOne"), ("two", 2, "ReadTwo")):
        (directory / f"{name}.pgy").write_text(
            "private subject Secret { let token: Int; }\n"
            f"func {function}() -> Int {{ let s: Secret = Secret({value}); return s.token; }}\n", newline="\n"
        )
    main = directory / "both.pgy"
    main.write_text('import "one.pgy"; import "two.pgy";\n'
                    'func Main() -> Void { Log(ReadOne()); Log(ReadTwo()); }\n', newline="\n")
    native = Path(os.environ.get("PGY_BIN", ROOT / "bin/pgy")).resolve()
    native_ast = subprocess.run([native, "--native-pipeline", "--ast", main.name],
                                cwd=directory, capture_output=True, text=True, timeout=60)
    assert native_ast.returncode == 0, native_ast.stderr
    assert [line.strip() for line in native_ast.stdout.splitlines()
            if line.strip().startswith("Subject:")] == [
                "Subject: __imp0_Secret", "Subject: __imp1_Secret"
            ], native_ast.stdout
    for backend in ("c", "llvm"):
        binary = directory / f"implicit-native-{backend}.exe"
        result = subprocess.run([native, "--native-pipeline", f"--backend={backend}",
                                 main.name, "-o", binary.name], cwd=directory,
                                capture_output=True, text=True, timeout=60)
        assert result.returncode == 0 and binary.is_file(), result.stderr
        assert subprocess.check_output([binary], text=True, timeout=10) == "1\n2\n"

    invoke(directory, "--emit-mir-json-verified", main.name, "-o", "implicit-pair.json")
    decls = json.loads((directory / "implicit-pair.json").read_text())["decls"]
    subjects = {row["source_module_path"]: row["name"] for row in decls
                if row.get("nominal_kind") == "subject"}
    assert subjects == {"one.pgy": "__imp0_Secret", "two.pgy": "__imp1_Secret"}, subjects
    invoke(directory, "--emit-c-artifact-verified", main.name, "implicit-pair.c")
    invoke(directory, "--emit-source-llvm-ir-verified", main.name, "-o", "implicit-pair.ll")
    run(directory, "c", "implicit-pair.c", "1\n2\n")
    run(directory, "llvm", "implicit-pair.ll", "1\n2\n")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as temp:
        check(Path(temp))
        pair = Path(temp) / "implicit-pair"
        pair.mkdir()
        check_implicit_pair(pair)
    print("private module binding PASS")
