# Fixed DRV-2 zone Clone and older Option local

Observed on 2026-12-11 KST in Ubuntu-C-WSL on `sa-scan-reuse` at
`8f2bf758c0688adddf94dd676481fbb68ae0428a`. The local candidate includes
the scoped logical-record verification patch and the changes below.

- Fixed input SHA-256
  `c5cfa16b7bf9b8185b49bc464aaf4aa9b9c7ea37389ff9f3bf863ddd351f29a6`.
- Release installed driver SHA-256
  `a0d93f2a4e6efab3ec9decd23d5f3bc1f41fc5c2f64ccd0fdda40a47a87b547b`.
- Both `--mir-json-backend` runs used 14 GiB address space and 1,800 s.
- Raw logs and isolated builds are in `/root/pgy-fixed-drv2-20261211.fYdsne`.

## Reached executable boundary

The pre-existing zone work passed a primitive-slot copy on both targets.
It still refused a slot with `Option<payload-enum>`, and both fixed DRV-2
legs stopped at the `Clone(source_c)` call. The updated owner emits fresh
slot cells. For a supported `Option<payload-enum>` it reads the active
variant and independently copies String leaves along admitted member paths.
The positive fixture checks `Some` and `None`. The failure fixture keeps a
temporary source out of the field-by-field projection.

Fixed routine 8859 carries `admitted_receipt` as `Option<Unknown>` in the
source-local inventory. Both SSA definitions carry
`Option<DriverSourceMirPayloadReceipt>` and its phi joins those definitions.
The inventory and declared-local join now accept that admitted record Option
as the concrete type. The test emits identical artifacts for the old source
row and rejects a conflicting concrete definition.

| Stage | Fixed C | Fixed LLVM |
| --- | --- | --- |
| Primitive zone copy | `builtin-call` at row 142659 | same |
| Tagged outcome copy | `local_inventory`, ordinal 8860 | same |
| Tagged copy and admitted Option local | `value type plan`, `stage=inputs` | same |
| Latest wall time | 36.41 s | 36.32 s |
| Latest user time | 32.38 s | 32.43 s |
| Latest peak RSS | 2,993,560 KiB | 2,992,728 KiB |

The latest fixed runs exited 1 without artifacts. The intent routines are
the next reached family. Both compiler Clone sites and the old Option local
now pass their admission boundary.

## Check results and release gaps

- The installed-driver build, 2,716 component line-cap checks, the sealed
  logical-record receipt gate, the subject/zone Clone parity gate and the
  Option local parity and negative gate passed.
- LeakSanitizer on the supported zone copy, with leak detection enabled,
  reports 18 bytes in three allocations on both targets. The two identity
  labels and the active String payload have independent storage, but their
  identity-cell ownership does not reach the local retirement plan.
  The older subject-only control also leaks with detection enabled.
- The scalar cell-transfer kernel executed 42 checks in a scratch run
  that built the probe through the Pergyra codegen seed. Native and
  self-host MIR supplied the inputs for both backends. The repository
  script's native probe-build invocation reached its 60 s timeout.
  These checks exercise the transfer operation only.

## Intent census on the unchanged fixed input

`MirIntentRoutinePlanFromOwners` admits the carriers of all 15 routines
and 25 steps. `DirectMirIntentCellPlacementFromOwners` resolves the
placement in `CompilePergyraCArtifact` and `CompilePergyraProgram`.
The other 23 steps all name a valid actor cell and no projected zone cell.
The first is `FrontendPipeline.Intake` with `SourceIntakeZone`. Its
declaration includes `object slot paths` and `object slot imports`.
The direct identity-cell layout accepts subject slots in a zone, while
these mixed zones use the existing opaque read-only treatment.

These receipts leave two requirements for the full direct replay.
The general routine plan must carry intent actions, slot placement,
synchronization, outcome branches and cleanup into both emitters, including
the mixed zone layouts. Copied subject storage must carry retirement or
handoff authority through replacement, writeback and exit. The scalar
transfer kernel copies state and provides no such ownership receipt.

The build identified above predates the probe-only intent placement and
transfer fixes and the standalone readiness import correction. This
candidate remains local. A full fixed artifact, publication and required
CI for the candidate remain open.
