# Collection field cleanup · 2026-12-27 KST

The [collection lane](../lanes/collection_field_cleanup.md) has applied the
[earlier compiler work](../evidence/2026-12-27_driver_ownership_and_declarations.md),
the [cell and alias follow-up](../evidence/2026-12-27_cell_and_alias_cleanup.md),
the [buffer changes](../evidence/2026-12-27_main_cell_buffers_and_option.md),
[selected String cleanup](../evidence/2026-12-27_option_text_observers.md)
and [call storage and MIR output](../evidence/2026-12-27_call_regions_and_mir_output.md)
to local main at `b0282a5ff895f20bd041d788198b69adb12d00fb`.
The 226 paths include the previous 189 changes. All are uncommitted,
with 185 tracked modifications and 41 new files. The installed binaries
are unchanged. The last published lane checkpoint remains
`bf74153a71e4f379f5e730938cba6c80eb8a1e24` on
`codex/c-parity-record-cleanup-1226`.

## Verified on 2026-12-27

- The [working-tree replay](../evidence/2026-12-27_main_cell_buffers_and_option.md#results)
  retires both buffers of the cloned subject and the two selected
  String lifetimes. C and LLVM agree across the two entrypoints.
- The [tests and limits](../evidence/2026-12-27_main_cell_buffers_and_option.md#checks-and-limits)
  cover the prior alias cases, slot replacement, negative projections
  and stress baseline. A separate merge preview preserved the remote
  parallel join tests and local main preserved the zone factory results.
- The [observer replay](../evidence/2026-12-27_option_text_observers.md#reproduction-and-results)
  passed both concatenations, ordered effects, a named loan and a loop.
  The [plan](../../agent_work_directives/driver_ownership_closure_2026-12-26.md#observing-a-selected-string-on-local-main)
  links source C demand, GraphPlan and the final String reader.
  The [default C comparison](../evidence/2026-12-27_option_text_observers.md#default-c-and-remaining-limits)
  records the residual leaks and the 30-second node projection timeout.
- The [additional inout gate](../evidence/2026-12-27_main_cell_buffers_and_option.md#extra-semantic-check)
  is blocked on the native LLVM build of the shared semantic probe.
  Repeat it with a valid shared receipt. The driver-level diagnostic
  checks passed separately.
- The [call storage tests](../evidence/2026-12-27_call_regions_and_mir_output.md#reproduction)
  passed long loops, retained values and early exits. The final test
  driver passed all four stress routes. The [full source requests](../evidence/2026-12-27_call_regions_and_mir_output.md#final-source-and-writer-control-flow)
  on the intermediate general driver passed C syntax and LLVM verification.
  The native writer probe build timed out. Nine fixtures passed on the
  separate builds. Recheck the native build and the final tree at integration.

## Next boundary

[Integration](main.md) still owns the full bootstrap, installed-driver
replay and CI on one published revision. Preserve the terminal refusal
of `cell_buffer_borrowed.pgy` and the selected-only effect in
`fallback_cell_effects.pgy` on that build. The older release fixed point
does not certify these sources.

The next falsifiers are `fallback_let_then_none.pgy` and
`fallback_let_then_some.pgy`. They still leak four and three bytes
per general backend. A binding retains the selected value across reads.
Prove the loan or transfer through the last use before assigning an exit
recipe. Keep the borrowed and returned controls. V1 stays open.
