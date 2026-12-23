#!/usr/bin/env python3
"""Every forged signature row is refused on C and LLVM, and no artifact is written.

The forged rows name no signature any routine can have: a type or a result
type no declaration has, a carriage no parameter has, and an Array ABI row
that is missing, belongs to another type or disagrees with its own layout.
"""
import copy

from direct_mir_forged_rows import refuse_all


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


refuse_all("signature", forged)
