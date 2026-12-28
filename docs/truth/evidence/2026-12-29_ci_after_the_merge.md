# CI after the merge · 2026-12-29 KST

`5612d0b18` published the merge before its long local run had finished. Its
[CI run](https://github.com/srtdog64/PergyraLang/actions/runs/52325935250)
failed in five jobs, and the fixed-point join was skipped with them. The
aggregate job `build-linux-self-host-contracts` failed only because the two
jobs it waits for did.

| Job | Failing check | Cause | Fix |
|---|---|---|---|
| `build-linux`, `build-linux-self-host-gates` | `parser_surface_coverage` on `type_test` | Default C sent `value is Type` and `Duration` programs through the AST round trip, which has no form for them. They died with a route error. | `9ff9f717f` sends them to the general MIR emitter. |
| `build-linux-self-host-preparation` | SoT registry | Three new `*_fact_owner.pgy` files had no row. | `1345d2e8e` adds the rows: 80 authorities, 151 derived carriers. |
| `build-linux-self-host-contracts-a` | Identity cell receiver, LLVM link | The emitted module calls the region functions of the runtime, and the test linked without it. | `b178c2bd2` links the runtime. |
| `self-host-bootstrap-linux` | `public_return_type_mismatch` receipt | The parser now accepts a method between two enum variants, so the imported file is valid and the program is refused for the variant that does not exist. | `20e32dbab` expects that diagnostic in 10 receipt gates. |

## Local checks of the fixes

On `b178c2bd2`, with a driver built from it:

- 27 gates pass: the parser surface, the default route diagnostics, the type
  and Duration gate, all 19 public receipt gates and the 5 installed-driver
  steps that `self-host-bootstrap-linux` runs after its first failure.
- The type and Duration gate now also runs five of its programs on default C.
- 13 repository programs use `is` or a `Duration`. Native admits 9 of them,
  and default C gives the same output and exit code for each. The other 4
  are refused on both.
- All 12 steps of the preparation shard pass in 756 s, and so do the component
  contract and the size gate.

## The local run on `f8981f20c`

- The codegen bootstrap reaches `gen2 == gen3` at 151,733 lines.
- The Platform driver shard passes in 4,642 s: 2 backends, 20 body fixtures
  and 285 MIR fixtures.
- The sanitizer jobs, the smokes outside the shards and the C23 gates pass.
- The core, self-host, gates and preparation shards failed on the checks in
  the table above. Five more steps ran out of time while the shards shared
  the machine: `collection_replacement_cleanup_owner`,
  `direct_mir_owned_string_reachable_proof`, `effect_builtin_normalized_owner`,
  `enum_validation_receipt_owner` and `member_indexed_read_permission`. CI
  passed all five on `5612d0b18`. `enum_validation_receipt_owner` also passed
  here alone.
- The full driver bootstrap, zone sync, the preparation contract and the
  2,746-program sweep were still running when this note was written.
  [Gates](../state/gates.md) carries their outcome.

The merge was pushed before the shards had run once on this machine. They
report every failure in the table except the installed-driver receipts, which
`ci-push-linux` does not cover.
