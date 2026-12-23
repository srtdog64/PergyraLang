#!/usr/bin/env python3
"""Every forged field row of a record that holds an enum is refused on C and LLVM.

A record field may name an enum, an Option or a Result. The forged rows give
such a field a type no declaration has, the type Int, or the type of the
record itself, and take away the enum declaration the field names.
"""
from direct_mir_forged_rows import refuse_all, variant

PLAIN = {"Int", "Long", "Float", "Double", "Bool", "String"}


def forged(document):
    enums = {decl["name"] for decl in document["decls"] if decl["kind"] == "enum"}
    named = set()
    for at, decl in enumerate(document["decls"]):
        if decl["kind"] not in ("struct", "class"):
            continue
        for ordinal, field in enumerate(decl["fields"]):
            wrapper = field["type"].startswith(("Option<", "Result<"))
            if field["type"] not in enums and not wrapper:
                continue
            named.add(field["type"])
            path, label = ["decls", at, "fields", ordinal], f"{decl['name']}-{field['name']}"
            for kind, other in (("missing", "Missing"), ("int", "Int"), ("self", decl["name"])):
                yield f"{label}-{kind}", variant(document, path, lambda f: f.update({"type": other}))
    for at, decl in enumerate(document["decls"]):
        if decl["name"] in named:
            yield f"{decl['name']}-undeclared", variant(document, [], lambda d: d["decls"].pop(at))


refuse_all("record enum field", forged)
