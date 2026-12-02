# Exact record member binding and storage-preserving writes

Observed 2026-12-02 KST in Ubuntu-C-WSL, on the `12d02e100` compiler source
plus the member-rebind and lifetime changes. The installed driver built
by the Pergyra seed has SHA-256
`d972e3769a7fd3c79d2b8ffe30e33f091fe7d2c183e085eaad7faca8d88cac98`.
The source-graph build-key input SHA-256 is
`fc5205a5e86ffbdda897463d5050c1e7dc968da86d04bc27f95a8703306a14a3`.

## Exact target and cleanup

- C and LLVM use one projection that binds the ordered member path to the
  operation result's local row. Formal-member restoration requires the
  source graph's root to name the same parameter as the copy-out local.
- The branch-member gate checks direct, by-value, inout and nested targets.
  The same-type wrong-local input substitutes a real field graph and its
  use from the other declaration. Both targets refuse it at expression
  use validation, without an artifact. The gate now runs in Linux push CI.
- A plain scalar field write in the caller preserves the definition that
  owns the other fields' backing. The earlier tightened binder driver
  `a6af9e8be142a2fc016f95cb6fea95e38069042a3beaa60c9a3cedc1ce461678`
  leaked one four-byte allocation on each backend with this write. On the
  final driver both backends print the expected output and pass ASan and
  LSan with stack and register roots disabled.
- The member-restore, record-array literal, Array<String> cleanup,
  installed driver CLI, four cleanup-release suites, component, keyword
  and SoT registry gates passed on the final change. The four release
  suites ran 17 cases across both backends. The registry counted 79
  authorities and 145 derived carriers.

## Fixed full-input replay

The tightened binder driver identified above replayed the same
[363,248,436-byte canonical MIR](2026-12-02_record_member_rebind_target.md)
within the existing 14 GiB address-space and 1,800 s time limits. C stopped
in 594.93 s and LLVM in 593.78 s. Both refused routine 1648 at collection
ownership transition admission and wrote no artifact. The scalar-write
lifetime change runs after this admission stage. The full replay and
focused lifetime validation have separate executable identities.

## Rocq

The [published proof job](https://github.com/srtdog64/PergyraLang/actions/runs/46823673613/job/143263454437)
ran the original cost model and audit. The revised
[model](../../semantics/proofs/OwnershipCleanCostFloor.v) charges one
retired wrapper for an executed unpack and derives the exact flag charge
from the flags executed in the same run. The full Rocq 9.3.0 kernel gate
checked 92 proofs plus the approval export and binding consumer. Each of
the three cost audit `Print Assumptions` commands reports a closed
context. The corpus still uses the two approved Slot abstractions.
