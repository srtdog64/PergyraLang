# Record-array replacement cleanup

Observed 2026-11-30 KST on the installed driver built from the main
`d9d6685fba4edbfdcc7f63a4d6476e45b6a9da6a` source and the record-array
changes. This run follows the
[fixed MIR record-array phi](2026-11-30_general_mir_record_array_phi.md).

The exact same `Score` MIR printed `7` and `9`. With both emitters
instrumented at `-O0`, the previous driver `666bbf18` retained 32 bytes
in two allocations on each backend. Driver `4ed1889c` retained zero bytes
on C and LLVM. The expanded fixture evaluates both allocating branches,
zero trips through a replacement loop, and three consecutive replacements.
Its independent native output matches both targets under ASan and LSan.
The previous driver's C run retained 112 bytes in seven allocations on
that expanded fixture.

[The owned-local lifetime producer](../../../src/self_hosted/compiler/owned_local_lifetime_owner.pgy)
checks the actual writes of the binding. A phi forwards the same local.
When every write introduces an independent literal buffer for storage-free
records and the uses cannot retain an earlier generation, the producer
issues the existing storage-only release recipe. Both targets evaluate
the replacement before releasing the old descriptor and retire the final
descriptor on exit. One [literal recipe classifier](../../../src/self_hosted/compiler/owned_storage_result_recipe_owner.pgy)
serves the single-definition and multi-definition cases.

The shared-input control replaces an alias, then reads the source's array
again. The C and LLVM executions match native under ASan. The forged
record declaration and duplicate phi predecessor are refused before either
target publishes an artifact. Recursive element cleanup and automatic
retirement of storage with unproved alias lifetimes remain open.

The diagnostic-position and parser coverage gates pass with the installed
pair. The diagnostics reflect the parser's current `role include` admission
and the stages that report the other source errors. The previous published
[CI run](https://github.com/srtdog64/PergyraLang/actions/runs/46309085422)
stopped at the old diagnostic expectation.
