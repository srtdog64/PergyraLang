"""Match one emitted pgy.selfhost.semantic.v1 borrow error to its source."""
import re


def matches_borrow_error(lines, source_name, facts):
    header = ["Diagnostic: pgy.selfhost.semantic.v1", "Status: error", "Stage: semantic",
              "Severity: error", "Code: borrow_boundary_escape"]
    # Matching individual lines anywhere in a log can join two unrelated errors.
    if lines[:5] != header or lines[8:] != ["Facts:", *facts]:
        return False
    return (re.fullmatch(r"Reason: \S.*", lines[5]) is not None
            and re.fullmatch(r"Fix: \S.*", lines[6]) is not None
            and re.fullmatch(r"Span: " + re.escape(source_name) + r":[1-9]\d*:[1-9]\d*",
                             lines[7]) is not None)
