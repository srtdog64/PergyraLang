#!/usr/bin/env python3
"""Every forged generic row is refused on C and LLVM, and no artifact is written.

A generic routine stands in the MIR once, with type parameters and without
physical layout rows; each call names the types it is used with. The forged
rows give a type parameter a layout row or an indirect pass, name an unknown
type or no type at a call, name another callable, and point the call at
another node or instruction.
"""
from direct_mir_forged_rows import refuse_all, variant


def names_parameter(text, generics):
    word = "".join(c if c.isalnum() or c == "_" else " " for c in text or "").split()
    return any(name in word for name in generics)


def forged(document):
    for at, routine in enumerate(document["routines"]):
        generics = routine.get("generics") or []
        for ordinal, param in enumerate(routine["params"]):
            if not names_parameter(param["type"], generics):
                continue
            path, label = ["routines", at, "params", ordinal], f"{routine['name']}-{ordinal}"
            yield f"{label}-layout", variant(document, path, lambda p: p.update(
                {"abi_layout_required": True, "abi_layout_id": 1}))
            yield f"{label}-pass", variant(document, path, lambda p: p.update(
                {"pass": "indirect" if p["pass"] == "direct" else "direct"}))
            yield f"{label}-type", variant(document, path, lambda p: p.update(
                {"type": "Missing", "abi_type_name": "Missing"}))
    for row, call in enumerate(document["generic_method_specializations"]):
        path, label = ["generic_method_specializations", row], f"call-{row}-{call['specialized_symbol']}"
        yield f"{label}-type", variant(document, path, lambda c: c.update(
            {"generic_actuals": ["Missing"] * len(c["generic_actuals"])}))
        yield f"{label}-untyped", variant(document, path, lambda c: c.update({"generic_actuals": []}))
        yield f"{label}-callable", variant(document, path, lambda c: c.update({"callable": "Missing"}))
        for occurrence in range(len(call["occurrences"])):
            here = path + ["occurrences", occurrence]
            yield f"{label}-{occurrence}-node", variant(
                document, here, lambda o: o.update({"call_node": o["call_node"] + 1}))
            yield f"{label}-{occurrence}-instruction", variant(
                document, here, lambda o: o.update({"instruction_id": o["instruction_id"] + 1000}))


refuse_all("generic", forged)
