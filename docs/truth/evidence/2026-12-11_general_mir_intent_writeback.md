# General MIR Intent writeback and child clause evidence

Observed 2026-12-11 KST on Ubuntu-C-WSL. Source was the uncommitted compiler
patch on `sa-scan-reuse` at `a2253cd94c8aeb5814077eae71682b48ef77940b`.

| Installer artifact | SHA-256 |
|---|---|
| Source graph input | `6f92fb0e8871de154faf27565eb1efc8538bde597c64d11483a41dbe5cd9c502` |
| Pergyra codegen seed | `d0f3f1af79a77e9843ee8fffdcc3d9a6425c338732f8dab25f12310d9454e942` |
| Release installed driver | `d70c688a524e389a6f8ac4095bfb0febc3362f7f4b043a0843b96bfb9d0002db` |
| Emitted driver C | `e06f0ff9df19d796c24a06496ee1a953c6e2464d3448526f6b53962cec242001` |

## Direct action execution

The admitted Intent plan supplies the executable `on` occurrence and its
outcome binding. The general MIR step materializes the participant, executes
the call, and writes back the changed state. The following CFG edge consumes
`expect` and attributes the verdict before exiting the Intent. C and LLVM
consume that order. A replacement copies into its new field region before
retiring the previous one. The participant and slot retain independent
backing, and a field observation is copied into the reader's routine region.

The [writeback fixture](../../../tests/self_hosted/fixtures/direct_mir_intent_state_writeback.pgy)
produced matching native and general MIR output on both backends. After the
false `expect`, `IntentLastFailed()` was true and `IntentLastFailure()` was
`expect:Execute`. Both participant places held the changed result. The first
observation survived replacement, and a later caller mutation left the slot
unchanged. C and LLVM ran under AddressSanitizer with leak detection. Their
artifacts were byte-identical across the reuse verification setting.

## Fixed DRV-2

Both runs read the same 376,606,235-byte input with SHA-256
`c5cfa16b7bf9b8185b49bc464aaf4aa9b9c7ea37389ff9f3bf863ddd351f29a6`.
The address-space limit was 14 GiB and the deadline was 1,800 s per target.

| Target | Wall time | User time | Peak RSS (KiB) | Result |
|---|---:|---:|---:|---|
| C | 34.27 s | 31.33 s | 2,991,640 | Exit 1 without artifact |
| LLVM | 36.09 s | 32.73 s | 2,990,960 | Exit 1 without artifact |

The previous `local_refs` refusal at `CompilePergyraCArtifact` (8890) is
passed. Both targets stop at `intent_child_clause`, `FrontendPipeline`
(8891, instruction row 143506). The fixed input carries `on` and result
`action_succeeded` for the former. It carries phase `intent` for all three
placed calls in the latter, whose checked-in clauses spell `on:`.

The same-path [child control](../../../tests/self_hosted/fixtures/direct_mir_ambiguous_intent_child_clause.pgy)
was run twice, substituting only the outer clause token. Native C and native
LLVM agree on each input. The placed `on:` prints `true` and then `1`, and
the placed `intent:` prints `false` and then `1`. Both inputs produced the
same complete self-host MIR, SHA-256
`ab9795c5acb760a389a4c0721ed003bf17aaccdc3851bb82f1126371e4be83c1`.
The phase producer groups calls by target kind after the source owner has
selected the clause. The existing wire has lost the information needed to
select the branch. The focused negative requires both general targets to
refuse the ambiguous phase without an artifact.

An earlier diagnostic run reached expression readiness before the child
clause refusal was added. It detected 109 `ArrayPushOwnedString` and 9
`MapSet` expressions using record-field receivers. None of those rows
carried a collection ownership receipt or mutation target graph. The first
was `ledger.action_callees` in `SemanticAstCollectionCallHandoffLedgerAppendAction`.
That census covers one later validation boundary. A separate exact-build
control that returns the cell payload from its reader still refuses both
targets with `direct MIR cell Clone backing has an unproved use outside its frame`.
These remain executable obligations after the child clause distinction.

## Bootstrap and regression gates

- The release installer, driver CLI on the Linux filesystem, component
  contract (2,716 cap requests), zone sync, and sealed member-read
  verification passed. The transfer kernel passed all 46 checks across two
  producers. Existing nested and composite Intent gates passed.
- The CLI run under `/mnt/d` reached the formatter's atomic-replace error.
  The same driver bytes and CLI script passed from the Linux checkout.
- The exact candidate produced full driver-source MIR in 132.44 s with
  5,522,580 KiB peak RSS. It emitted ordinary gen2 C in 91.55 s with
  6,494,168 KiB, compiled gen2 in 171.51 s, and emitted gen3 in 90.62 s with
  6,479,268 KiB. Each phase kept the existing bounds. `gen2 == gen3` passed
  at 236,294 lines and SHA-256
  `46d9ecce35d3838a6e66cd24057614629f31ae1e67f885cc6a75a66121d70374`.
  The generated bootstrap MIR SHA-256 is
  `6f3abd143ff3d056bec2959600d049a4618f89d91901bd35220014c49a0ff308`.
- The full integrated bootstrap with a native oracle also passed on an
  earlier patch, at 236,158 lines. The exact candidate receipt above covers
  the installed Pergyra seed and ordinary consumer fixed point.

Logs are under `.tmp/topology/intent-general/candidate` in the WSL checkout
`/root/pgy-intent-core-20261211.DSvqMK/topology-check`. The working patch
has no commit or push. The verified published CI is listed in [main](../state/main.md).
