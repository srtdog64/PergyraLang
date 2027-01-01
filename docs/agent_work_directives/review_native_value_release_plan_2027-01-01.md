# Review: native releases each value by its own evidence

Plan: [native_value_release_plan](native_value_release_plan_2027-01-01.md).
The user passed on the answer of another session on 2027-01-01. It had read the
source, the baseline and the game's measurements, and changed nothing. No
candidate exists yet, so there is no verdict.

| # | Finding | Answer |
|---|---|---|
| 1 | The release must not depend on the whole function. `mir_string_partial_roots_closed` has the same limits. | Accepted after reading the source. Steps 2 and 7. |
| 2 | The type says how to release. Whether it may be released needs evidence of ownership, since a literal, a new text and a call result are all `String`. | Accepted. It corrects the author's proposal to go by type alone. |
| 3 | Releasing on replacement needs the order of evaluation and proof that both values do not share storage. | Accepted. Under "Rules already decided". |
| 4 | Use the MIR evidence that exists and one plan for C and LLVM, with no analyzer per type. | Accepted. Objective card. |
| 5 | Use the game's `watch_array` as the first integration case. | Accepted. Step 4. |
| 6 | The baseline used a native compiler older than the driver. Measure both from one source. | Accepted. Four native source commits lie between them. Step 1. |
| 7 | 132 of 400 is not a measure of V1, because programs that allocate nothing and refused programs are in the sample. | Accepted. The record says so for programs that allocate nothing. |
