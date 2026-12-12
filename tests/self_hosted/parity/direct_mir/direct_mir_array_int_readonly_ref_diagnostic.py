"""Validate one diagnostic from the readonly array source controls."""
import json
import sys

path, case, producer = sys.argv[1:]
# Public ArrayPush stops at signature checking before the write verdict.
if case == "push" and producer in ("public-c", "public-llvm"):
    expected = ("PGY_SEM_BUILTIN_ARGS_INVALID", "type", "semantic:builtin:signature_mismatch")
elif case in ("push", "set"):
    expected = ("PGY_SEM_IMMUTABLE_FIELD_WRITE", "type", "semantic:immutable_field:write")
elif case in ("return", "copyout"):
    expected = ("PGY_SEM_BORROW_ESCAPE", "resource", "semantic:borrow_escape")
else:
    raise SystemExit(f"unrecognized readonly source case {case!r}")

with open(path, encoding="utf-8") as report:
    diagnostics = json.load(report)
keys = ("severity", "stage", "code", "layer", "cause_ir")
observed = [tuple(row.get(key) for key in keys) for row in diagnostics]
if observed != [("error", "semantic", *expected)]:
    raise SystemExit(f"unexpected readonly diagnostics {observed!r}")
