# Ownership stress verdicts and String lifetimes · 2026-12-16 KST

The [stress gate](../../../tests/self_hosted/parity/ownership/ownership_cleanup_stress_owner.sh)
ran on two Linux source snapshots with the same local test changes.
All 88 verdicts matched across the builds. Of 51 executions of positive
cases, 42 reported leaks. The gate checks for regression against the
[baseline](../../../tests/cases/ownership_cleanup_stress/baseline.tsv).

| Driver route | Positive cases admitted | Leak-free | Leaked bytes | Leaked allocations |
|---|---:|---:|---:|---:|
| Verified MIR to C | 12/18 | 3 | 327,626 | 18,287 |
| Verified MIR to LLVM | 12/18 | 3 | 327,626 | 18,287 |
| Default C | 15/18 | 0 | 928,507 | 47,901 |
| Default LLVM | 12/18 | 3 | 327,626 | 18,287 |

All admitted outputs and exit codes matched native C. No admitted case
reported an ASan or UBSan error. The four routes share one verified MIR
export per source for the two general projections. The 88 cells cover
22 inputs. Native C provides the oracle and is outside the leak totals.

## What the four negative inputs demonstrate

Native C emitted `PGY_SEM_BORROW_ESCAPE` for all four inputs. The installed
driver reported `borrow_boundary_escape` with
`indexed_string_use_after_element_release` for the first three.

For [r04](../../../tests/cases/ownership_cleanup_stress/must_refuse/r04_loop_binding_after_set.pgy),
verified MIR was produced. Its iteration fact names `Array<String>` and
`String`. Instruction 8 has `owned-string-set` for receiver 6. All four
routes stopped at `stage=collection_range node=-1 row=6 source=AST_FOR_LOOP`.
The [range admission owner](../../../src/self_hosted/compiler/direct_mir/scalar_cfg/direct_mir_scalar_cfg_program_range_condition_owner.pgy)
reported a code generation block. This run provides no evidence of a
semantic rejection for the loop binding.

Those four cells alone changed from `REFUSED_OK` to `CODEGEN_BLOCKED`.
The new judge failed against the former labels on exactly those cells.
The replacement baseline was generated from the run. Every leak count
and every other status stayed unchanged. A previously observed borrow
refusal that falls back to a code generation block now fails. If a driver
admits a native negative, both sanitizer runs must succeed and any leak is
counted. There is no native stdout oracle for that input.

## Where the 1,574 bytes in s18 went

In [s18](../../../tests/cases/ownership_cleanup_stress/programs/s18_mixed_result_copies.pgy),
all four routes printed `2125`. Each round adds string lengths 4, 4, 5 and
5 to the seed. The 50 seeds sum to 1,225. The default and verified-MIR
artifacts matched byte for byte within each backend.

The MIR fact for `names` has binding 32 and element ownership `unknown`.
The four pushes (instructions 8–11) carry `shallow-mutation`, receiver 32
and source 0. The C and LLVM push operations store the given pointer.
At return, `pgy_as_drop_storage` releases the backing array. Source 0
alone cannot establish a copy at insertion. In particular, the unchanged
branch of `TrimLead` already copies the parameter on return in these
artifacts. This case cannot measure a fix to owned pushes by itself.

| Allocation surviving the run | C allocation site and path | Bytes | Allocations |
|---|---|---:|---:|
| Four stored results per round | `TrimLead` directly twice, `Canonical` once per branch | 1,100 | 200 |
| Intermediate before replacement | `TrimLead(" Map<Int>")` inside `Canonical`, followed by a new result | 450 | 50 |
| Final printed text | `ToString(sum)` in `Main` | 24 | 1 |
| Total per route | | 1,574 | 251 |

The split follows C allocation stacks and the emitted return paths.
LLVM groups the same total by allocator call into 700 bytes from
`pgy_substr`, 850 from `pgy_concat` and 24 from `pgy_tostr`. A fix that
retires the four stored results still has two independent lifetimes to
account for. Recheck the same output, receipts and stacks after a change.

## Reproduction and limits

Run `bash tests/self_hosted/parity/ownership/ownership_cleanup_stress_owner.sh`
from a Linux checkout with its installed pair. Inspect
`.tmp/self_hosted/ownership_cleanup_stress/verdict.tsv` and the per-case
`p.mir.json`, route logs, emitted artifacts, `.out` and `.san` files.

- Original judge on `d5ed9448f` passed the original baseline. A controlled
  second run exiting 124 was reported as clean. A duplicate row hid a
  timeout, an unknown status passed, and the writer accepted 87 rows.
  [Four control groups](../../../tests/self_hosted/parity/ownership/ownership_cleanup_stress_controls.py)
  now run before the suite. They cover the two executions, leak reports,
  diagnostics and baseline protection.
- Final runs used Clang 18.1.3. The first used the installed pair from
  `557061cb2` on its documentation successor `d5ed9448f` (45.4 s).
  On `99296fd03`, the driver was rebuilt with GCC 13.3 and
  `PGY_SELFHOST_CC_PROFILE=test bash tests/self_hosted/parity/driver/self_host_compiler_build.sh`
  using the existing gen2 seed (43.5 s for the gate). Emitted driver C
  produced 244 discarded-qualifier warnings. The shared install was untouched.
- No full bootstrap replay, fixed DRV-2 census, Rocq run or full CI in this
  test-only change. The measurements apply to this corpus and these builds.

| Input or output | Git revision or SHA-256 |
|---|---|
| First source | `d5ed9448f653ccf8f7acd7d48400da2c986a4d85` |
| Second source | `99296fd03e11e52a5740db4ae88954aaede44213` |
| Native compiler on both | `346d1840fed406254f9b6a24416dd1bd4d7d46b493864a0c5c626ef13180cdeb` |
| First driver | `baf9b9cfdd2682209502a652bdd65985d610207f132c086bd249adde175e759d` |
| Second driver | `da1f5e6d88f8d34202cd802d74083f7521ece338eb490046d458fe649a9a35c3` |
| Codegen seed for second driver | `69625be7bd1318695bb118ab516cc4049bc484fa8ec425d331e9aa034ae44e68` |
| Machine manifest on both | `44872a80153f54b29a207a5b96abd746ef289b0ebbfdc4220bdfd28c8789b4f2` |
| Both final verdicts | `fca2f96c01712564c7e863ef48cb2bdf5175a6863909990084411d7b85592666` |
| r04 verified MIR | `ddac2fb1404923e14bdf8e9632b09e5cf3cecce2c99d0aa51f6a81cb6bcd592e` |
| s18 verified MIR | `67879e212084322ea77e5500801bd901a28e63b50218729df9bcdd9dd7f4bb6b` |
