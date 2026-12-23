#!/usr/bin/env python3
"""Every forged wrapper row is refused on C and LLVM, and no artifact is written.

The forged rows disagree with the wrapper they name: a result type with an
undeclared payload or with its payloads exchanged, a match on a variant the
wrapper does not have, a binding of another type, and a missing binding.
"""
from direct_mir_forged_rows import refuse_all, variant as forged_copy

# Layouts the compiler ABI rows fix; other gates forge those.
FIXED = {"Option<Int>", "Option<String>", "Option<Bool>", "Result<Int>", "Result<Bool>"}


def arguments(text):
    if not text.endswith(">") or not text.startswith(("Option<", "Result<")):
        return []
    depth, start, parts = 0, text.index("<") + 1, []
    for at in range(start, len(text) - 1):
        depth += (text[at] == "<") - (text[at] == ">")
        if text[at] == "," and depth == 0:
            parts.append(text[start:at].strip())
            start = at + 1
    return parts + [text[start:-1].strip()]


def other_types(text):
    parts = arguments(text)
    if not parts or text in FIXED or "Unknown" in parts:
        return
    family = text[:6]
    yield "payload", f"{family}<{', '.join(['MissingType'] + parts[1:])}>"
    if len(parts) == 2 and parts[0] != parts[1]:
        yield "exchanged", f"{family}<{parts[1]}, {parts[0]}>"


def forged(document):
    def variant(kind, path, change):
        return kind, forged_copy(document, path, change)
    for at, routine in enumerate(document["routines"]):
        name, here = routine["name"], ["routines", at]
        for kind, text in other_types(routine["return"] or ""):
            yield variant(f"{name}-return-{kind}", here, lambda r, t=text: r.update({"return": t}))
        for ordinal, param in enumerate(routine["params"]):
            for kind, text in other_types(param["type"] or ""):
                yield variant(f"{name}-{ordinal}-{kind}", here + ["params", ordinal],
                              lambda p, t=text: p.update({"type": t, "abi_type_name": t}))
        for block, body in enumerate(routine["blocks"]):
            for row, step in enumerate(body["instructions"]):
                path = here + ["blocks", block, "instructions", row]
                label = f"{name}-{block}-{row}"
                if step["kind"] == "def":
                    for kind, text in other_types(step.get("abi_type_name") or ""):
                        yield variant(f"{label}-{kind}", path, lambda s, t=text: s.update({"abi_type_name": t}))
                if step.get("match_variant") not in ("Some", "None", "Ok", "Err"):
                    continue
                yield variant(f"{label}-variant", path, lambda s: s.update({"match_variant": "Missing"}))
                if step.get("match_binding_types"):
                    yield variant(f"{label}-binding", path, lambda s: s.update(
                        {"match_binding_types": ["MissingType"] * len(s["match_binding_types"])}))
                    yield variant(f"{label}-unbound", path, lambda s: s.update({"match_binding_types": []}))


refuse_all("wrapper", forged)
