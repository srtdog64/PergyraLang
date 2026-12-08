# OPEN (2026-12-08): which fixed DRV-2 input, now that compiler copies are `Clone` calls?

Status: OPEN, waiting for the user.

## The question

The V1 ownership finish line names the fixed DRV-2 input: 363,248,436
bytes, SHA-256
`ab7d3d61e1493616590a98420a181e35cd20f61bf50d04ef9d7a3ce677c4d991`.

`13f7deb6e` ("Write compiler copies into self-host MIR as Clone calls")
retired the compiler Clone site list on MIR instructions. The fixed input
is older than that commit, and 228 of its instructions still carry such a
list.

Since then the installed driver refuses the input while reading it. The
driver built from `fab843984` and the one built from the rebased
optimization branch (`2b8e240e5`) print the same 229 error lines on C and
on LLVM after 11 to 13 s: 228 lines of `instruction carries a retired
compiler Clone site list`, then `MIR machine-layer facts are missing or
invalid`
([run](../evidence/2026-12-08_drv2_consumer_repeated_work.md)).

The input therefore no longer measures ownership refusals or consumer time.
The fold timing in that evidence (1,480 s down to 71 s, stop at routine
7564) holds on `27d478f43` only.

## Choices

- **A. Regenerate.** Emit the MIR of the canonical program again with the
  current native compiler at a named commit and make that the fixed input.
  The finish line moves to a new SHA-256. The earlier stops (4439 to 7564)
  are no longer comparable with the new one.
- **B. Migrate the existing file.** Rewrite the 228 site lists in the
  current input as the `Clone` calls that `13f7deb6e` emits, and leave the
  rest of the file unchanged. This is still a new input with a new SHA-256,
  and the rewrite must be checked against what the current compiler emits.

Teaching the driver to read the retired form again is not a choice: it
would be a second read path for a retired fact.

Whichever is chosen, record the new SHA-256 and the commit that produced
the input, then measure the stop and the time again on C and LLVM.
