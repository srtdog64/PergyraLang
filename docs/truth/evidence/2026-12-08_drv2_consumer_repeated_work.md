# Fixed DRV-2: two repeated operations removed from the consumer

Observed on 2026-12-08 KST in WSL `Ubuntu-C-WSL`, following the
[decision](../decisions/2026-12-08_drv2_optimization_alongside_v1.md) to
optimize alongside V1. The change is `b94395a51` and `2b8e240e5` on
`fab843984`. It was first written and measured on `27d478f43`, which holds
none of the `g12-wrong-output` commits (`07a960b48` and later) that the
other lane was landing; both sides of the first comparisons were built from
that base. The last section repeats the checks after the rebase onto
`fab843984`. Every run used the
363,248,436-byte input, SHA-256
`ab7d3d61e1493616590a98420a181e35cd20f61bf50d04ef9d7a3ce677c4d991`, with
`--mir-json-backend=c|llvm --observe-mir-consumer-stages`, a 1,800 s
deadline and a 14 GiB address-space limit.

## Before

Head driver SHA-256
`81676e1f3d7c6737c741e759874731f6387f61e95cb29774281d517c68814074`, C
target: exit 1 after 24:40.34 (1,469 s user), peak RSS 10,350,144 KiB.

| Stage | Start (s) | End (s) |
|---|---:|---:|
| MIR JSON input | 0.0 | 9.1 |
| Scalar-route admission | 10.1 | 360.2 |
| Graph-plan routine fold | 360.2 | 1,479.8 (refusal) |

The refusal is `stage=collection_ownership_transition ordinal=7564`, where
7564 is the routine ordinal in the fold (8,663 routines). Routines 7565 to
8662, the clone-site check, partition, extension preparation, seal,
lifetime verification and emission never ran. The input holds 138,745
instructions, 80,814 blocks, 1,929 collection ownership rows in 746
routines and 1,363 ownership receipts; 82.7% of the instructions precede
the stop.

A scratch copy of the fold owner logged progress every 100 routines.
Graph-plan time per added expression node was 1.35 ms over routines 300
to 1000, 2.0 ms over 1000 to 5000 and 2.5 ms over 5000 to 7500. The rise
follows the routine mix; no stack sample walked the state of earlier
routines. Extrapolating from the 5000 to 7500 window, the fold would end
near 1,706 s with RSS at 11,921,765 KiB (11.4 GiB), so the 1,800 s limit
would be reached at or right after the fold.

## Repeated operations

Forty gdb stack samples, taken every 30 s:

- Scalar-route, 9 of 10 samples: `MirCapturedRequiredAbiLayoutRowAdmission`
  called `Substring` on the whole 363 MB JSON. That runs `strlen` over the
  input for every ABI layout row read.
- Graph-plan, 28 of 30 samples: `DirectMirScalarProgramReferencedEnumFactReady`
  and `DirectMirScalarProgramPayloadFreeEnumFactReady` recomputed the
  whole-fact digest and the quadratic uniqueness checks for every
  enum-reading expression node.

## Change

- The ABI row owner reads the id through `StringWindowSubstring` with the
  extent it has already proven. The text returned is the same.
- The referenced-enum and payload-free-enum fact owners attach a
  validation receipt when they seal a fact and return the fact only after
  one full replay passes. A later readiness check matches the receipt
  (family, digest, presence and counts) in the schema owner's
  `DirectMirScalarProgramEnumValidationReceiptAdmitsRead`. A fact with no
  receipt is replayed in full. A receipt in verification mode replays the
  fact on every read and fails closed on any divergence. Production seals
  with verification off.

## After

The repository `make` build of the change on `27d478f43` produced the
driver with SHA-256
`fa3f1c40024a7f8478bd24239a670729688101a613a7c422a366cae5cf3a83dd`.

| Target | Wall time | User time | Peak RSS (KiB) | Peak VmSize (KiB) | Outcome |
|---|---:|---:|---:|---:|---|
| C | 1:11.23 | 62.2 s | 10,350,240 | 10,399,300 | Exit 1, routine 7564, same diagnostic |
| LLVM | 1:11.71 | 62.8 s | 10,349,984 | 10,386,892 | Exit 1, routine 7564, same diagnostic |

| Stage (C) | Start (s) | End (s) |
|---|---:|---:|
| MIR JSON input | 0.0 | 8.1 |
| Scalar-route admission | 10.1 | 33.4 |
| Graph-plan routine fold | 33.4 | 71.6 (refusal) |

The refusal line is the same text as before:
`stage=collection_ownership_transition ordinal=7564 block=-1 row=-1`.
Earlier builds of the change gave the same outcome: the first commit alone
(SHA-256 `41d3a765…`) ran 1:11.7 on both targets, and a build of the same
source by the installed-driver build script (`249beda0…`) ran 1:16.5.

## Next limit: memory

Time is no longer close to its limit; memory is. At the stop the address
space is 10,399,300 KiB of the 14,680,064 KiB limit, 4.1 GiB short of it.
The rest of the fold projects to about 1.6 GiB more (1,663,945 KiB), which
leaves about 2.6 GiB for the seal, lifetime and emission stages that have
never run on this input.

A scratch `LD_PRELOAD` sampler (one stack per MiB requested) ran on the
`249beda0…` build. The working process requested 6.04 GiB and freed
0.49 GiB.

| Share | Allocation site |
|---:|---|
| 40% | `SeedSemanticBuiltinSignatures`, called from `DirectMirScalarProgramBuiltinSignatureFactFromName` once per builtin call node; it rebuilds and splits the whole builtin registry |
| 10% | `Concat` in `DirectMirScalarProgramPayloadEnumVariantRowForName` on every lookup |
| 8% | `MirRoutineGraphDistancesAvoidingUsingQueue` behind each block-dominance query |
| 6% | reading the input file |

Building the builtin registry projection once per route would remove the
largest share. It needs a new fact passed through the expression-admission
chain, so it was left out of this change.

## Gates

These gates ran in WSL on the change applied to `27d478f43` (tree
`f950178c…`). `make self-host-compiler` built the driver above (exit 0,
1,049 s).

| Gate | Result |
|---|---|
| `enum_validation_receipt_owner.sh` (C/LLVM reuse, verification mode, stale/forged/cross-family/grown/mutated refusal, 2,048 repeated reads) | PASS, 80 s |
| `logical_record_validation_receipt_owner.sh` | PASS, 82 s |
| `self_hosted_component_contract_smoke.sh` (line caps, generator drift) | PASS |
| `direct_mir_enum_payload_record_demand.sh` | PASS |
| `self-host-direct-mir-scalar-enum-readonly-ref-test-smoke` (16 ABI refusals, escape refusal) | PASS, 204 s |
| `LLVM_ENABLED=1 self-host-codegen-bootstrap-test-smoke` | PASS, gen2 == gen3 (128,207 lines), 902 s |
| `self-host-driver-bootstrap-full-test-smoke` | PASS, MIR-consumer gen2 == gen3 (229,463 lines), 2,173 s |
| `self-host-domain-runtime-zone-sync-test-smoke` | PASS, 206 s |
| `self-host-preparation-contract-test-smoke` | PASS, 380 s; the Rocq model step was a declared skip (`PGY_ALLOW_MISSING_COQ=1`, no Rocq here) |

The graph-plan aggregate `self-host-direct-mir-scalar-graph-plan-test-smoke`
was run with `make -k` on both sides: 43 targets pass and 55 fail, and the
two failing sets are the same. No required CI job runs this aggregate; it
is in `self_host_parity.yml` (manual or tag runs only).

Three targets fail here in the same way on the base build, so they are not
caused by this change:

- `self-host-logical-record-shape-query-test-smoke`: public C stops with
  `borrow_boundary_escape` at `logical_record_shape_query.pgy:71:5`.
- `self-host-direct-mir-scalar-payload-enum-match-binding-test-smoke`: the
  C projection fails.
- `self-host-one-mir-tagged-enum-payload-projection-test-smoke`: the
  mutation script raises `IndexError`.

`scripts/ci_push_linux_steps.sh` now runs
`enum_validation_receipt_owner.sh` in the self-host gate shard, so the
verification-mode gate runs on every push. The logical-record receipt gate
is still not run by any push job.

## After the rebase onto `fab843984`

The branch was rebased without conflicts onto `fab843984`, which is 46
commits past `27d478f43` and includes the destructure route. Two WSL trees
were built with `make self-host-compiler`: the base tree at `fab843984`
(driver SHA-256 `421564784a38…`) and the new tree at the rebased branch,
whose source is `2b8e240e5` (driver `6c028431c584…`). The native C sources
are the same in both trees.

**Fixed DRV-2.** Both drivers now refuse the fixed input while reading it,
on C and LLVM, after 11 to 13 s and with peak RSS about 453,600 KiB. 228
instructions carry a compiler Clone site list, which `13f7deb6e` retired
when compiler copies became `Clone` calls in self-host MIR, and the
machine-layer fact check then fails. The base and the new driver print the
same 229 error lines. The fixed input predates that commit, so the
graph-plan fold cannot be timed again with the current driver until a new
fixed input is chosen
([OPEN](../decisions/2026-12-08_open_fixed_drv2_input_after_clone_calls.md)).
The 1,480 s to 71 s result above holds on `27d478f43` only.

**Default-route sweep.** Both trees compiled and ran the 2,746 programs of
`list_all.txt` on C and LLVM, 6 at a time per target, each after one serial
warm-up compile. Columns are over the 2,028 programs the 2026-11-24 native
rows admit.

| Target | Tree | Equal | Refused | Other output | Admitted though native refuses |
|---|---|---:|---:|---:|---:|
| C | base | 1,484 | 541 | 3 | 73 |
| C | new | 1,484 | 541 | 3 | 73 |
| LLVM | base | 1,071 | 957 | 0 | 42 |
| LLVM | new | 1,071 | 957 | 0 | 42 |

No row changed between base and new: the compile status, the error flag,
the run status and the output hash are the same for every program on both
targets. 71 C logs on each side show unresolved program symbols (`Keep`,
`Pattern*`, zone authority exports); they are the same 71 programs on both
sides and none is a runtime-object link failure. The LLVM warm-up program
is refused before linking, but no LLVM log on either side shows a link
failure.

**Integration gates.** These ran on the new tree (source `2b8e240e5`).
`bin/pgy.exe` was removed before each self-compile target, and the driver
SHA-256 was `6c028431c584…` before and after.

| Gate | Result |
|---|---|
| `LLVM_ENABLED=1 self-host-codegen-bootstrap-test-smoke` | PASS, gen2 == gen3 (128,747 lines), 979 s |
| `self-host-driver-bootstrap-full-test-smoke` | PASS, MIR-consumer gen2 == gen3 (230,821 lines), 2,465 s |
| `self-host-domain-runtime-zone-sync-test-smoke` | PASS, 269 s |
| `self-host-preparation-contract-test-smoke` | PASS, 504 s; the Rocq model step was a declared skip (`PGY_ALLOW_MISSING_COQ=1`) |
| `enum_validation_receipt_owner.sh` | PASS, 107 s |
| `self_hosted_component_contract_smoke.sh` | PASS, 7 s |
