# The compiler source on its general route · 2026-12-23 KST

The general C route compiles today's compiler source: the canonical entry
(9,589 routines) and the installed driver's entry (9,592). The driver
built from that C writes the same artifacts as the default build, on the
compiler's own source and on 2,107 programs. Tree: WSL `/root/d26`,
`4be9fb6f0` on `5a8b9c435`.
[Directive](../../agent_work_directives/compiler_source_general_route_2026-12-23.md)

## What stopped it

| Shape | Change |
|---|---|
| A copying push into an Array moved out of an `inout` member | The move row carries the element owner, so the push is admitted when the Array owns its elements |
| An `Int` or a payload-free enum beside the `inout` record it was read from | The producer wrote a `Clone` of a value without storage, which no backend can copy. It writes none |
| A HashMap local assigned again on one path | The join carries it |
| `ReadStdin` in the debug session of the installed entry | The host-I/O runtime owners carry it to `pgy_read_stdin` |

Two owners listed the field types of a record without `Long`; both now
include it.

Ten copies of one host-I/O readiness condition became
`direct_mir_scalar_program_host_io_runtime_fact_owner.pgy`.

## Native defects found on the way

- C: a HashMap local assigned again in a branch or a loop did not compile
  ("conflicting types"). The join compared the spelling of the type.
- LLVM: the same program, and the one with a List, a Queue or a Set, was
  refused. The later version of the local had no declared type.

`backend_compare/hashmap_rebound_on_paths` and
`collection_rebound_on_paths` cover both.

## Cost of the general C writer

Two checks repeated work for every expression of the plan. Of 90 stack
samples taken while the driver wrote the canonical program's C, 19 were in a
count of all operations made again per expression, and 28 were in the search
for `Option<Int>`, which read every expression for each one. The use count is
now made once, and the search stops at the first `Option<Int>`.

| Fixed DRV-2 input, both targets side by side | C user time | C peak RSS (KiB) | LLVM user time | LLVM peak RSS (KiB) |
|---|---:|---:|---:|---:|
| `5a8b9c435` | 225.46 s | 6,040,940 | 228.55 s | 8,084,028 |
| These commits | 119.22 s | 6,088,668 | 119.44 s | 8,212,380 |

The use count and the search change no output: the C of this input is the
same text (sha256 `47e24dd5078e9262`) with and without them.

## Gate

`direct_mir_compiler_source_shape_owner.sh` (new, in `ci-push-linux`) runs
24 programs on general C and LLVM under ASan with native's output, 6 of them
without a leak and 18 with the leak listed. Three neighbours stay refused.

Forged MIR for the new shapes (a join with one use, with the same use twice or
with another local's use, `ReadStdin` with another target or a source identity)
is refused on both targets.

`direct_mir_scalar_read_file_direct_call_owner.sh` was already failing: it
searched the source of an owner that had moved, and did not link the math
library on Linux. The text search is gone and the link is fixed. Its execution
and mutation checks pass.

## The emitted driver against the default build

One run each, one after the other: user time and peak RSS.

| Stage on the compiler's own source | Default build | Built by general C |
|---|---:|---:|
| Source to MIR | 37.53 s / 6,088,664 KiB | 29.53 s / 5,345,308 KiB |
| Source to C, default route | 75.79 s / 9,349,228 KiB | 63.34 s / 7,479,672 KiB |
| MIR to C, general route | 159.02 s / 6,828,320 KiB | 177.16 s / 4,537,944 KiB |
| MIR to LLVM, general route | 141.80 s / 9,058,976 KiB | 168.23 s / 6,342,452 KiB |

The four outputs match. Over 2,107 example and comparison programs the
two drivers give the same exit status and the same output in nine modes:
tokens, AST, DIR, MIR, default C, C from MIR, general C, general LLVM and the
capability manifest.

## Fixed DRV-2

14 GiB address-space limit, 1,800 s per process, one run each, C and LLVM
side by side, nothing else running. The driver predates one tightened refusal
in `4be9fb6f0`; [Integration](#integration) says why the numbers stand.

| Driver | Target | Wall time | User time | Peak RSS (KiB) | Outcome |
|---|---|---:|---:|---:|---|
| `a028ef75…` (`4be9fb6f0`) | C | 2:04.89 | 119.22 s | 6,088,668 | Emits the program |
| `a028ef75…` (`4be9fb6f0`) | LLVM | 2:06.87 | 119.44 s | 8,212,380 | Emits the program |

## Still open

- An `inout` formal that a callee leaves holding static text or another
  owner's storage is still released by the caller. Of 96 runs of 54 small
  programs on `5a8b9c435`, 42 end in a bad or double free. The compiler
  source has no such store. The next change withholds that release.
- The compiler source keeps its manual releases. Without 464 of the 466 it is
  still admitted and writes the same artifacts, at 6.91 GB for the MIR and
  12.18 GB for the default C of its own source (5.28 and 7.36 GB with them).
- The installed driver is still built by the default route. A driver built by
  the general route needs `PGY_RUNTIME_MAX_FILE_BYTES` raised: the native
  runtime stops `ReadFile` at 64 MiB, and the MIR above has 400 MB.
- A record built with braces and returned (`return Rows { names: names }`) is
  refused on both targets. The same record built with parentheses is not.

## Integration

- One battery ran on `4be9fb6f0`, the last of the three commits. Passed: codegen
  bootstrap gen2 == gen3 (134,280 lines), driver bootstrap gen2 == gen3
  (251,819 lines), domain runtime zone sync, the preparation contract, the
  bootstrap policy corpus, the seed step targets, all 122 core steps, 16
  self-host steps and 54 gates steps, the Platform driver shard on C and
  LLVM, and fourteen ownership, runtime and scalar gates run next to them.
- An earlier battery on the same work failed three steps: a gate script the
  reachability check could not follow, a new fact owner missing from the SoT
  registry, and a gate that expects a call result without an ownership row to
  be refused for that reason. The first two were bookkeeping. For the third
  the row rule was tightened again. The driver before and after that change
  writes the same text for all 2,746 programs and the same C for the
  compiler's own MIR (sha `d6a53a7d59f014ec`), so the measurements above,
  taken with the earlier driver, stand.
- Platform `ci-linux` passed 98 of 99 steps. The other one compiles
  `slot_security.c`, which needs the OpenSSL headers.
- Sweep of 2,746 programs on the default routes: no result changed against
  the `cc53de587` rows. Equal to native: C 1,557, LLVM 1,352.
- Lowest free memory during the battery: 12.0 GB of 31 GB.
