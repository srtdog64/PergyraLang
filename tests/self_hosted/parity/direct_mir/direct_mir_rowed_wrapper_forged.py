#!/usr/bin/env python3
"""Every forged layout row of a rowed wrapper is refused on C and LLVM.

A changed row gets the layout number that belongs to it, so only the
comparison with the row the producer writes for the type can refuse it.
"""
import copy

from direct_mir_forged_rows import refuse_all, variant as forged_copy

ROWED = {"Option<Int>", "Option<Long>", "Option<Float>", "Option<Double>", "Option<Bool>", "Option<String>",
         "Result<Int>", "Result<Bool>", "Result<String>"}
MODULUS = 1 << 28


def layout_number(layout):
    value = 60621699

    def byte(one):
        nonlocal value
        value = ((value ^ one) * 435) % MODULUS

    def text(word):
        for one in (word or "").encode("utf-8"):
            byte(one)
        byte(255)

    def number(count):
        for shift in (0, 8, 16, 24):
            byte((count >> shift) & 0xFF)

    text(layout["type"])
    for key in ("size", "align"):
        number(layout[key])
    number(len(layout["fields"]))
    for field in layout["fields"]:
        text(field["name"])
        for key in ("offset", "size", "align"):
            number(field[key])
    text(layout["runtime_fn"])
    text(layout["inner_c_type"])
    number(layout["representation"])
    text(layout["discriminant"])
    number(layout["primary_tag"])
    number(layout["secondary_tag"])
    text(layout["niche_none_pattern"])
    return 536870912 + value


def swap_tags(layout):
    layout["primary_tag"], layout["secondary_tag"] = layout["secondary_tag"], layout["primary_tag"]


def move_payload(layout):
    layout["fields"][1]["offset"] += 4


def widen_payload(layout):
    layout["fields"][1]["size"] += 4


def rename_payload(layout):
    layout["fields"][1]["name"] = "other"


def grow(layout):
    layout["size"] += 8


CHANGES = {"tags": swap_tags, "offset": move_payload, "width": widen_payload, "field": rename_payload, "size": grow}


def sealed(change):
    def apply(row):
        layout = copy.deepcopy(row["abi_layout"])
        if layout_number(layout) != row["abi_layout_id"]:
            raise SystemExit("the layout number is computed another way now")
        change(layout)
        row.update({"abi_layout": layout, "abi_layout_id": layout_number(layout)})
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
    for label, path, row in rows(document):
        if row.get("abi_type_name") not in ROWED:
            continue
        for kind, change in CHANGES.items():
            yield f"{label}-{kind}", forged_copy(document, path, sealed(change))
        yield f"{label}-number", forged_copy(document, path, lambda r: r.update({"abi_layout_id": r["abi_layout_id"] + 1}))
        yield f"{label}-absent", forged_copy(document, path, lambda r: r.update(
            {"abi_layout": None, "abi_layout_id": 0, "abi_layout_required": False}))
        if "pass" in row:
            yield f"{label}-pass", forged_copy(document, path, lambda r: r.update({"pass": "indirect"}))
            yield f"{label}-resource", forged_copy(document, path, lambda r: r.update({"resource": "region"}))
            yield f"{label}-carriage", forged_copy(document, path, lambda r: r.update({"carriage": "value-result"}))


refuse_all("layout", forged)
