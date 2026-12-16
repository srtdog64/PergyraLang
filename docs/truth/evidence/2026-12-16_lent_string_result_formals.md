# Lent String result formals · 2026-12-16 KST

Work list O4, the String result provenance on the fixed DRV-2 input.
`415747ba2` records, for each routine whose String result is lent or
mixed, which formals that result borrows, and maps them through each call
(commit message has the rule). It lands with the Intent route deletion;
the [integration run](2026-12-16_intent_route_deletion.md#results)
covers both.

## Fixed DRV-2

Input `3233381a…`, release drivers built from `fa3954500` (base) and
`415747ba2`, path relative to the tree, 14 GiB address-space limit. Every
run exits 1 at scalar CFG readiness 26. The candidate refuses 14 String
Array pushes of an unproved call result; the base refuses 28.

| Round | Target | Candidate user / wall | Base user / wall | Candidate / base peak RSS (KiB) | Load |
|---|---|---:|---:|---:|---|
| 1 | C | 88.45 / 90.56 s | 82.27 / 85.86 s | 3,469,736 / 3,469,664 | 4.0–4.2 |
| 1 | LLVM | 86.56 / 88.75 s | 90.52 / 94.93 s | 3,469,416 / 3,468,776 | 4.7–4.9 |
| 2 | C | 84.89 / 87.87 s | 87.60 / 91.15 s | 3,468,504 / 3,469,076 | 5.0 |
| 2 | LLVM | 81.10 / 83.56 s | 87.22 / 90.43 s | 3,468,708 / 3,469,528 | 5.0–5.1 |
| 3 | C | 135.89 / 139.60 s | 86.18 / 88.40 s | 3,469,460 / 3,469,416 | 9.4 / 5.1 |
| 3 | LLVM | 85.50 / 87.67 s | 125.52 / 130.23 s | 3,469,728 / 3,469,648 | 5.0 / 9.5 |
| 4 | C | 78.59 / 80.91 s | 78.15 / 81.91 s | 3,469,560 / 3,468,948 | 4.1–4.3 |
| 4 | LLVM | 78.56 / 86.11 s | 102.19 / 105.53 s | 3,468,808 / 3,469,464 | 4.1 / 7.1 |

The runs at load 7 and above are another job's noise, one on each side.
Without them the mean user time is 83.98 s against 83.55 s on C and
82.93 s against 88.87 s on LLVM. Peak RSS differs by less than 0.03%.

## The remaining 14

Twelve are in callers of `MirObjectStringFactAtBounds`. Its result leaf
reads a field of a local record (`""` on one path, the payload of an
Option local on another), so no formal mapping proves it. The fixed input
is MIR from the `a1608bfb3` source, without the front-end copy that would
make that result owned, and the backend must not add a copy the MIR does
not carry. The other two are not traced yet. Closing the twelve needs the producer-side copy of the
[directive](../../agent_work_directives/drv2_string_result_ownership_2026-12-13.md)
and a regenerated fixed input, which is a new
[fixed-input decision](../decisions/2026-12-12_fixed_drv2_intent_clause_mir.md).
