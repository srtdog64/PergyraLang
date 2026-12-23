#!/usr/bin/env python3
"""Every forged type or layout of an Option of a declared type is refused on C and LLVM."""
from direct_mir_forged_rows import refuse_all, variant as forged_copy


def options(document):
    named = [row["name"] for row in document["decls"] if row["kind"] in ("struct", "class", "enum")]
    return {f"Option<{name}>": name for name in named}


def retyped(name):
    def apply(row):
        row["abi_type_name"] = name
        if "type" in row:
            row["type"] = name
    return apply


def rows(document):
    for at, routine in enumerate(document["routines"]):
        for ordinal, param in enumerate(routine["params"]):
            yield f"{routine['name']}-{ordinal}", ["routines", at, "params", ordinal], param
        for block, body in enumerate(routine["blocks"]):
            for row, step in enumerate(body["instructions"]):
                yield (f"{routine['name']}-{block}-{row}",
                       ["routines", at, "blocks", block, "instructions", row], step)


def forged(document):
    wrappers = options(document)
    for label, path, row in rows(document):
        if row.get("match_binding_types") and row["match_binding_types"][0] in wrappers.values():
            yield f"{label}-binding", forged_copy(document, path, lambda r: r.update({"match_binding_types": ["Int"]}))
        if row.get("abi_type_name") not in wrappers:
            continue
        if row.get("expr0") not in ("None", "None()"):
            yield f"{label}-unknown", forged_copy(document, path, retyped("Option<Unknown>"))
        yield f"{label}-payload", forged_copy(document, path, retyped("Option<Int>"))
        if row["abi_layout_required"]:
            size = row["abi_layout"]["size"] + 4
            yield f"{label}-unclaimed", forged_copy(document, path, lambda r: r.update({"abi_layout_required": False}))
            yield f"{label}-id", forged_copy(document, path, lambda r: r.update({"abi_layout_id": r["abi_layout_id"] + 1}))
            yield f"{label}-size", forged_copy(document, path, lambda r: r["abi_layout"].update({"size": size}))
        else:
            yield f"{label}-claimed", forged_copy(document, path, lambda r: r.update({"abi_layout_required": True}))
        if "pass" in row:
            yield f"{label}-pass", forged_copy(document, path, lambda r: r.update({"pass": "indirect"}))
            yield f"{label}-resource", forged_copy(document, path, lambda r: r.update({"resource": "region"}))
            yield f"{label}-carriage", forged_copy(document, path, lambda r: r.update({"carriage": "value-result"}))


refuse_all("type", forged)
