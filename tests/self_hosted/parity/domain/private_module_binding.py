#!/usr/bin/env python3
"""Cross-module identity, forward references, and source visibility."""
import json
from pathlib import Path
import tempfile

from imported_zone_authority import invoke, run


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


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as temp:
        check(Path(temp))
    print("private module binding PASS")
