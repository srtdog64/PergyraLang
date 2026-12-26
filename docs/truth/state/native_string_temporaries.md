# Native lifetimes for nested values and owned maps

On 2026-12-27 local main was tested at
`6da73bb6958193bf4a6fbe7716d9f135966c961a`. All 43 unrelated working
tree entries were excluded. The main worker owns publication. The tests
used a scratch compiler build and byte-checked Alrescha inputs.

## Ownership and last consumers at 6da73bb69

- [MIR release planning](../../../src/compiler/mir/mir_string_result.c)
  uses checked heap, clone, region and flow facts after DCE.
  [Constructor leaves](../../../src/compiler/mir/mir_string_leaves.c)
  assign disjoint ranges to simultaneous calls. Alternative exits share
  the widest range. Direct recursive returns forward that range.
  Inactive variants and loans add no allocation. Both emitters use the
  same plan. Only a proven final reader can retire the allocations.
- [Map cleanup](../../../src/compiler/mir/mir_loop_collection_cleanup_synthesis.c)
  selects the typed destructor for private storage. String tables own
  copies. A returned String loan is detached before the table ends.
  Aggregate entries are shallow. Replacing or removing an entry does
  not retire a payload still read through another descriptor. Independent
  array copies and owned String arrays retain distinct release obligations.
- Scalar-only loops reuse slots. Earlier payloads that can cross a join
  or survive in a table stay live until function exit. When every exit
  returns the same private table, the checked caller receives the list of
  allocations and retires it after its reads. Peak storage can grow with
  iterations. Exit cleanliness does not establish a bounded peak.

## Executed on Ubuntu-C-WSL at 6da73bb69

- The package under `.tmp/owned-2d00c6546/` has compiler SHA-256
  `e13e443a084cbbda99d4144334e227d53bb013d789848111230b3ba139f4efa7`.
  The installation and consumer sources were left intact. Logs
  and the reproduction script are in `evidence-6da73bb69.tar.gz`.
- 20 C and LLVM pairs matched expected output without ASan, UBSan or
  LSan findings. Repeated stores into a returned map went from 4,890 B
  per 1,000 entries to 0 B on each backend. The two gates detected six
  omitted frees and four double frees in mutated artifacts. Reading a
  replaced or removed String view failed at the read on both backends.
  Independent clones still printed `old`.
- Alrescha at base `0fa9e29b3` with 208 pinned files passed 134/134,
  including the workbench tree. The 17 B control exited 86. The original
  local map and 1,000-edit cases retained 0 B per backend.
- 3,421 semantic and 773 MIR tests passed. Readonly maps ran 24 positives,
  26 copy admissions, 32 negatives and the direct fact unit. These
  ran on tmpfs after a disk-backed timeout with unchanged input,
  binary hashes and the standard 300-second gate budget.
- Native header, semantic and production sizes passed. The combined size
  gate stopped at the unchanged baseline self-host collection file
  `ast_collection_ownership_verdict_owner.pgy` (600 counted lines, cap 599).
  Its separate working tree changes belong to another worker.

## Open boundary at 6da73bb69

- Next falsifier is a returned container with a retained external alias.
  Neither that escape nor unbounded recursive layouts have a general
  release proof. No Windows, self-host substitution, bootstrap, installed
  driver or remote CI result is claimed for this candidate.
