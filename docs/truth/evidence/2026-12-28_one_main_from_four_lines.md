# One main from four lines · 2026-12-28 KST

The user asked for one branch with all work in it. This merge joins four
lines that had grown apart since `1680b0b98`, on top of `f19f4637d`:

| Line | Where it was | Head |
|---|---|---|
| Ownership integration, with PRs 21 and 25 inside | [PR 26](https://github.com/srtdog64/PergyraLang/pull/26) | `975bc73d4` |
| Local main and its uncommitted work | the shared checkout | `d5edab576`, snapshot `997a03dcb` |
| One storage, one holder | WSL clones | [record](2026-12-28_one_storage_one_holder.md) |
| Releases of rebound locals and reader temporaries | WSL clone | `021f9f730` |

`Duration` values, the `is` type test and calls of a method by its function
name came from a fifth branch, `dot/verified-readiness26-sot-252r2`. Its
rewrite of lambdas was tied to single program shapes and was left out.
PR 26 had failing jobs on each of its heads. Its
[own receipts](2026-12-28_pr26_ci_receipts.md) are kept as written.

## Routes

PR 26 sent all default C through the general MIR emitter. That emitter still
refuses 298 repository programs that the AST route compiles, so `175368536`
restored the AST route for programs that no MIR scope claims. A claimed
refusal is still final. The largest groups are calls of `extern "C"`
functions (62), definition projection (26) and receiver carriage (21). The
AST route and the routes for single program shapes stay on the deletion list.

Two defects of the AST route remain, both also on `f19f4637d`:

- It does not drop shared indent and outer line breaks from a `Log` literal
  that holds a line break. Native C and the general emitter do.
- It leaves 48 bytes in two allocations when a member copy grows. The
  general emitter leaves none.

## Defects found by the merge

- `MapSet` and `MapRemove` made the native checker copy each value read out
  of the map before, and nothing released those copies. The map gate leaked
  26,004 bytes. `09a12328d` keeps such a read apart from the slots.
- The semantic owner probe had grown to 307,533 lines, because a source
  claim imported both backends. `6eb215bae` splits the claim from its
  emission. On one machine the native compile of the probe takes 409 s of
  user time. It took 1,018 s before the split, and 923 s on `f19f4637d`.
- `be560cd39` replaces a `strcpy` that the string safety gate bans.
- Appending the rows of an intent copied the input tables each time, because
  a late refusal path returned them. The LLVM request for the whole driver
  ran out of its 14 GiB. `f8981f20c` appends in place.

## What ran

On `f8981f20c`, on one Linux machine:

- The word inventory, the native build and the driver build pass. The codegen
  bootstrap reaches `gen2 == gen3` at 151,733 lines.
- The installed driver compiles its own source on both backends (below).
- On earlier commits of the merge: 170 parity gates pass, and one more passes
  with a longer local build limit than its 300 s. All 45 gates of
  `tests/ownership` ran: 11 need Rocq and 2 need inputs, which the machine
  lacks. One failed on the `strcpy` above and passes since. The rest pass.
- `hashmap_runtime_owner` ran past its 240 s limit on the loaded machine and
  has not run alone yet.
- 60 random programs (seed 12281) on four routes: no wrong output and no
  memory error. Leaks: native 39, default C 43, default LLVM 39.

The user asked to publish before the long part was done. The full driver
bootstrap, zone sync, the preparation contract, the push shards, the Platform
driver shard and the 2,746-program sweep had no result for `f8981f20c` when
this note was written. [Gates](../state/gates.md) carries their outcome.

## Source requests

The installed driver compiled the whole driver from source under the 14 GiB
and 1,800 s process limits. C took 236.96 s
and 11,878,736 KiB, LLVM took 246.80 s and 10,844,464 KiB. Both outputs were
verified. SHA-256 prefixes: driver `42f58bb6`, C `4118f724`, LLVM `9f71cf9e`.
