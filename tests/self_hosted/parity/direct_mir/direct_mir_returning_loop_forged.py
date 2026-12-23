#!/usr/bin/env python3
"""A loop summary that names another header is refused or changes nothing.

A `while` whose body always leaves has no back edge, so only the header block
its summary names tells it from an `if`, and both compile to the same blocks.
Each summary is given every other block as its header, no header when nothing
leads back to it, and the kind of the other loop statement. The C and LLVM
routes refuse the row or write the artifact of the unchanged program.
"""
from direct_mir_forged_rows import refuse_all, variant


def forged(document):
    for at, routine in enumerate(document["routines"]):
        blocks = routine["blocks"]
        for row, summary in enumerate(routine.get("loop_flow_summaries") or []):
            path = ["routines", at, "loop_flow_summaries", row]
            label = f"{routine['name']}-{row}"
            header = summary["header_block"]
            headers = [block for block in range(len(blocks)) if block != header]
            entered_again = any(header in (body.get("succ_true"), body.get("succ_false"))
                                for body in blocks[header:])
            if summary["kind"] == "while" and not entered_again:
                headers.append(-1)
            for other in headers:
                yield f"{label}-header-{other}", variant(
                    document, path, lambda s, other=other: s.update({"header_block": other}))
            other = "for" if summary["kind"] == "while" else "while"
            yield f"{label}-kind", variant(document, path, lambda s, other=other: s.update({"kind": other}))


refuse_all("loop", forged, unread=True)
